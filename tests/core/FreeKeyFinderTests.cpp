#include "keybind/FreeKeyFinder.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <optional>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK_TRUE(expr)                                                               \
    do {                                                                               \
        if (!(expr)) {                                                                 \
            std::cerr << __FILE__ << ":" << __LINE__ << " CHECK_TRUE failed: " #expr \
                      << "\n";                                                         \
            ++g_failures;                                                              \
        }                                                                              \
    } while (false)

#define CHECK_EQ(lhs, rhs)                                                           \
    do {                                                                             \
        const auto& lval = (lhs);                                                    \
        const auto& rval = (rhs);                                                    \
        if (!(lval == rval)) {                                                       \
            std::cerr << __FILE__ << ":" << __LINE__ << " CHECK_EQ failed: " #lhs    \
                      << " != " #rhs << "\n";                                        \
            ++g_failures;                                                            \
        }                                                                            \
    } while (false)

std::optional<keybind::KeyStatusSummary> findSummary(
    const std::vector<keybind::KeyStatusSummary>& map,
    std::uint32_t dxScanCode) {
    for (const auto& cell : map) {
        if (cell.dxScanCode == dxScanCode) {
            return cell;
        }
    }
    return std::nullopt;
}

keybind::KeyBindingEntry makeEntry(
    std::string id,
    std::string modName,
    std::string actionName,
    std::uint32_t dxScanCode,
    keybind::KeySourceType source,
    keybind::ConfidenceLevel confidence,
    keybind::InputContextScope scope = keybind::InputContextScope::Gameplay) {
    keybind::KeyBindingEntry entry{};
    entry.id = std::move(id);
    entry.modName = std::move(modName);
    entry.actionName = std::move(actionName);
    entry.key = {keybind::InputDevice::Keyboard, dxScanCode, keybind::ModifierFlags::None};
    entry.source = source;
    entry.confidence = confidence;
    entry.scope = scope;
    return entry;
}

void testVanillaF5AndReservedKeysExcluded() {
    const std::vector<keybind::KeyBindingEntry> entries{
        makeEntry("vanilla.quicksave", "Skyrim (Vanilla)", "QuickSave", 0x3F,
            keybind::KeySourceType::VanillaControl, keybind::ConfidenceLevel::Exact),
        makeEntry("vanilla.quickload", "Skyrim (Vanilla)", "QuickLoad", 0x43,
            keybind::KeySourceType::VanillaControl, keybind::ConfidenceLevel::Exact),
    };

    const auto map = keybind::evaluateKeyboardMap(
        entries, keybind::InputContextScope::Gameplay, "SlaveTats UI");

    const auto f5 = findSummary(map, 0x3F);
    CHECK_TRUE(f5.has_value());
    if (f5) {
        CHECK_TRUE(f5->status == keybind::KeyOccupancyStatus::VanillaUsed);
    }

    const auto esc = findSummary(map, 0x01);
    const auto tilde = findSummary(map, 0x29);
    CHECK_TRUE(esc.has_value() && esc->status == keybind::KeyOccupancyStatus::ReservedSystem);
    CHECK_TRUE(tilde.has_value() && tilde->status == keybind::KeyOccupancyStatus::ReservedSystem);

    const auto freeKeys = keybind::findRecommendedFreeKeys(
        entries, keybind::InputDevice::Keyboard, keybind::InputContextScope::Gameplay,
        "SlaveTats UI", {}, 64);

    CHECK_TRUE(std::find(freeKeys.begin(), freeKeys.end(), 0x3Fu) == freeKeys.end());  // F5
    CHECK_TRUE(std::find(freeKeys.begin(), freeKeys.end(), 0x43u) == freeKeys.end());  // F9
    CHECK_TRUE(std::find(freeKeys.begin(), freeKeys.end(), 0x01u) == freeKeys.end());  // Escape
    CHECK_TRUE(std::find(freeKeys.begin(), freeKeys.end(), 0x29u) == freeKeys.end());  // Tilde
    CHECK_EQ(freeKeys.front(), 0x40u);                                                 // F6 first safe key
}

void testConflictedAndSelfExclusionInMap() {
    const std::vector<keybind::KeyBindingEntry> entries{
        makeEntry("wheeler.open", "Wheeler", "Open Wheel", 0x41,
            keybind::KeySourceType::SksePluginKnown, keybind::ConfidenceLevel::Exact),
        makeEntry("smoothcam.toggle", "SmoothCam", "Toggle", 0x41,
            keybind::KeySourceType::SksePluginKnown, keybind::ConfidenceLevel::Exact),
        makeEntry("slavetatsui.open", "SlaveTats UI", "Open Tattoo Menu", 0x42,
            keybind::KeySourceType::DirectApi, keybind::ConfidenceLevel::Exact),
        makeEntry("menu.helper", "MenuHelperMod", "Menu Filter", 0x44,
            keybind::KeySourceType::McmHelper, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::MenuOnly),
    };

    // With self-exclusion = "SlaveTats UI":
    // - F7 (0x41) has 2 colliding mods -> Conflicted
    // - F8 (0x42) is only used by SlaveTats UI itself -> Free for SlaveTats UI!
    // - F10 (0x44) is only used in MenuOnly -> MenuOnlyUsed
    const auto mapForSlaveTats = keybind::evaluateKeyboardMap(
        entries, keybind::InputContextScope::Gameplay, "SlaveTats UI");

    const auto f7 = findSummary(mapForSlaveTats, 0x41);
    const auto f8 = findSummary(mapForSlaveTats, 0x42);
    const auto f10 = findSummary(mapForSlaveTats, 0x44);

    CHECK_TRUE(f7.has_value() && f7->status == keybind::KeyOccupancyStatus::Conflicted);
    CHECK_TRUE(f8.has_value() && f8->status == keybind::KeyOccupancyStatus::Free);
    CHECK_TRUE(f10.has_value() && f10->status == keybind::KeyOccupancyStatus::MenuOnlyUsed);

    // Without self-exclusion, F8 shows as ModUsed
    const auto mapGlobal = keybind::evaluateKeyboardMap(
        entries, keybind::InputContextScope::Gameplay);
    const auto f8Global = findSummary(mapGlobal, 0x42);
    CHECK_TRUE(f8Global.has_value() && f8Global->status == keybind::KeyOccupancyStatus::ModUsed);

    // F8 is free for SlaveTats UI in recommended keys, while F7 is excluded
    const auto freeKeys = keybind::findRecommendedFreeKeys(
        entries, keybind::InputDevice::Keyboard, keybind::InputContextScope::Gameplay,
        "SlaveTats UI", {}, 10);
    CHECK_TRUE(std::find(freeKeys.begin(), freeKeys.end(), 0x42u) != freeKeys.end());
    CHECK_TRUE(std::find(freeKeys.begin(), freeKeys.end(), 0x41u) == freeKeys.end());
}

}  // namespace

int main() {
    testVanillaF5AndReservedKeysExcluded();
    testConflictedAndSelfExclusionInMap();

    if (g_failures != 0) {
        std::cerr << "FreeKeyFinderTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
