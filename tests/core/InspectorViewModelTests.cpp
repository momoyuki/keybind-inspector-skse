#include "keybind/ui/InspectorViewModel.h"

#include <iostream>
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

std::vector<keybind::KeyBindingEntry> makeSampleBindings() {
    return {
        keybind::KeyBindingEntry{
            .id = "vanilla:quicksave",
            .modName = "Skyrim",
            .actionName = "Quicksave",
            .key = {keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::VanillaControl,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "ControlMap (Gameplay)",
        },
        keybind::KeyBindingEntry{
            .id = "wheeler:open",
            .modName = "Wheeler",
            .actionName = "Open Wheel",
            .key = {keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::SksePluginKnown,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "SKSE/Plugins/Wheeler.ini",
        },
        keybind::KeyBindingEntry{
            .id = "stui:open",
            .modName = "SlaveTats UI",
            .actionName = "Open SlaveTats UI",
            .key = {keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::SksePluginKnown,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "SKSE/Plugins/SlaveTatsUI.json",
        },
        keybind::KeyBindingEntry{
            .id = "heuristic:mod",
            .modName = "MysteryMod",
            .actionName = "ToggleMystery",
            .key = {keybind::InputDevice::Keyboard, 0x42u, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::SksePluginHeuristic,
            .confidence = keybind::ConfidenceLevel::Heuristic,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "SKSE/Plugins/MysteryMod.ini",
        },
        keybind::KeyBindingEntry{
            .id = "exact:f8",
            .modName = "SmoothCam",
            .actionName = "Toggle Cam",
            .key = {keybind::InputDevice::Keyboard, 0x42u, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::SksePluginKnown,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "SKSE/Plugins/SmoothCam.json",
        },
        keybind::KeyBindingEntry{
            .id = "menu:only",
            .modName = "InventorySearch",
            .actionName = "Focus Search",
            .key = {keybind::InputDevice::Keyboard, 0x43u, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::McmHelper,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::MenuOnly,
            .configPath = "MCM/Settings/InventorySearch.ini",
        },
        keybind::KeyBindingEntry{
            .id = "gp:dodge",
            .modName = "DodgeMod",
            .actionName = "Dodge",
            .key = {keybind::InputDevice::Gamepad, 277u, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::McmHelper,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "MCM/Settings/DodgeMod.ini",
        },
    };
}

void testViewModelBuildAndFiltering() {
    const auto raw = makeSampleBindings();

    keybind::ui::InspectorFilterState defaultFilter;
    const auto view = keybind::ui::InspectorViewModel::buildView(raw, 42u, defaultFilter);
    CHECK_EQ(view.generation, std::uint64_t{42});
    CHECK_EQ(view.totalBindings, std::size_t{7});
    // Default filter excludes MenuOnly from allBindings -> 6 entries
    CHECK_EQ(view.allBindings.size(), std::size_t{6});
    // F5 has Critical (Wheeler + SlaveTats UI + Skyrim), F8 has Possible (MysteryMod + InventorySearch)
    CHECK_EQ(view.criticalConflictGroups, std::size_t{1});
    CHECK_EQ(view.possibleConflictGroups, std::size_t{1});
    CHECK_TRUE(!view.keyboardMap.empty());
    CHECK_TRUE(!view.recommendedFreeKeys.empty());

    // Search filter narrows both conflict groups and allBindings
    auto searchFilter = defaultFilter;
    searchFilter.searchQuery = "wheeler";
    const auto wheelerView = keybind::ui::InspectorViewModel::buildView(raw, 42u, searchFilter);
    CHECK_EQ(wheelerView.conflictGroups.size(), std::size_t{1});
    CHECK_EQ(wheelerView.allBindings.size(), std::size_t{1});
    CHECK_EQ(wheelerView.allBindings.front().modName, std::string("Wheeler"));

    // Device filter Gamepad
    auto gpFilter = defaultFilter;
    gpFilter.deviceFilter = keybind::InputDevice::Gamepad;
    const auto gpView = keybind::ui::InspectorViewModel::buildView(raw, 42u, gpFilter);
    CHECK_EQ(gpView.allBindings.size(), std::size_t{1});
    CHECK_EQ(gpView.allBindings.front().modName, std::string("DodgeMod"));

    // Ignored mod resolves F5 conflict if Wheeler & SlaveTatsUI excluded
    auto ignoreFilter = defaultFilter;
    ignoreFilter.ignoredMods.insert("Wheeler");
    ignoreFilter.includeHeuristic = false;
    const auto ignoredView = keybind::ui::InspectorViewModel::buildView(raw, 42u, ignoreFilter);
    CHECK_EQ(ignoredView.criticalConflictGroups, std::size_t{0});
    CHECK_EQ(ignoredView.vanillaOverlapGroups, std::size_t{1});
    CHECK_EQ(ignoredView.possibleConflictGroups, std::size_t{0});
}

}  // namespace

int main() {
    testViewModelBuildAndFiltering();

    if (g_failures != 0) {
        std::cerr << "InspectorViewModelTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
