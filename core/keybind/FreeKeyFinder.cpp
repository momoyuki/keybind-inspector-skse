#include "keybind/FreeKeyFinder.h"

#include "keybind/ConflictAnalyzer.h"
#include "keybind/KeyCode.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <unordered_set>

namespace keybind {
namespace {

[[nodiscard]] std::string toLowerAscii(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (const char ch : value) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

// Ergonomic priority order for Skyrim modding:
// 1. Safe Function keys (F6, F7, F8, F10, F11, F12, F1-F4; F5/F9 last in F-row)
// 2. Numpad keys
// 3. Navigation keys (Home, End, Insert, Delete, PageUp, PageDown)
// 4. Punctuation keys
// 5. Remaining alpha/number keys
constexpr auto kKeyboardRecommendationPriority = std::to_array<std::uint32_t>({
    // Safe F-keys first (skipping F5 QuickSave & F9 QuickLoad by priority)
    0x40, 0x41, 0x42, 0x44, 0x57, 0x58,  // F6, F7, F8, F10, F11, F12
    0x3B, 0x3C, 0x3D, 0x3E,              // F1, F2, F3, F4
    0x3F, 0x43,                          // F5, F9 (never returned if bound by Vanilla)

    // Numpad
    0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49,  // NUMPAD0-9
    0x4E, 0x4A, 0x37, 0xB5, 0x53,                                // +, -, *, /, .

    // Navigation
    0xC7, 0xCF, 0xD2, 0xD3, 0xC9, 0xD1,  // Home, End, Ins, Del, PgUp, PgDn

    // Punctuation
    0x1A, 0x1B, 0x27, 0x28, 0x33, 0x34, 0x35, 0x2B, 0x0C, 0x0D,  // [ ] ; ' , . / \ - =

    // Letters (less commonly bound by vanilla first)
    0x23, 0x24, 0x25, 0x26, 0x22, 0x16, 0x18, 0x19, 0x15, 0x30, 0x31, 0x32,  // H J K L G U O P Y B N M
    0x2D, 0x2E, 0x2F, 0x2C, 0x14, 0x17, 0x21,                                // X C V Z T I F

    // Digits
    0x09, 0x0A, 0x0B, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02,  // 8 9 0 7 6 5 4 3 2 1
});

constexpr std::array<std::uint32_t, 5> kMouseRecommendationPriority{
    259, 260, 261, 262, 263,  // MOUSE4..MOUSE8
};

constexpr std::array<std::uint32_t, 4> kGamepadRecommendationPriority{
    268, 269, 272, 273,  // DLeft, DRight, LThumb, RThumb
};

}  // namespace

std::vector<KeyStatusSummary> evaluateKeyboardMap(
    std::span<const KeyBindingEntry> entries,
    InputContextScope scope,
    std::string_view excludeModName,
    const AnalyzerOptions& options) {
    const auto deduped = deduplicateBindings(entries);
    const auto layout = keyboardLayoutRows();

    std::vector<KeyStatusSummary> summaries;
    summaries.reserve(layout.size());

    for (const auto& layoutKey : layout) {
        const KeyCombo key{InputDevice::Keyboard, layoutKey.dxScanCode, ModifierFlags::None};

        // Check active findings matching the target scope
        const auto findings = queryConflictsForKey(
            deduped, key, scope, excludeModName, options);

        // Also detect MenuOnly bindings when evaluating Gameplay so UI can show MenuOnlyUsed
        std::vector<KeyBindingEntry> menuOnlyBindings;
        if (findings.empty() && scope == InputContextScope::Gameplay) {
            AnalyzerOptions menuProbeOptions = options;
            menuProbeOptions.includeMenuOnly = true;
            const auto menuFindings = queryConflictsForKey(
                deduped, key, InputContextScope::MenuOnly, excludeModName, menuProbeOptions);
            for (const auto& mf : menuFindings) {
                if (mf.entry.scope == InputContextScope::MenuOnly) {
                    menuOnlyBindings.push_back(mf.entry);
                }
            }
        }

        KeyStatusSummary summary{};
        summary.dxScanCode = layoutKey.dxScanCode;

        if (!findings.empty()) {
            summary.bindings.reserve(findings.size());
            std::unordered_set<std::string> distinctMods;
            bool hasVanilla = false;
            bool hasNonVanilla = false;
            bool hasExactOrHighMod = false;
            bool hasPossible = false;

            for (const auto& f : findings) {
                summary.bindings.push_back(f.entry);
                if (f.entry.source == KeySourceType::VanillaControl) {
                    hasVanilla = true;
                } else {
                    hasNonVanilla = true;
                    distinctMods.insert(toLowerAscii(f.entry.modName));
                    if (f.severity == ConflictSeverity::Critical) {
                        hasExactOrHighMod = true;
                    }
                }
                if (f.severity == ConflictSeverity::Possible) {
                    hasPossible = true;
                }
            }

            if (distinctMods.size() >= 2 || (hasVanilla && hasNonVanilla)) {
                summary.status = KeyOccupancyStatus::Conflicted;
            } else if (hasVanilla) {
                summary.status = KeyOccupancyStatus::VanillaUsed;
            } else if (hasExactOrHighMod) {
                summary.status = KeyOccupancyStatus::ModUsed;
            } else if (hasPossible) {
                summary.status = KeyOccupancyStatus::PossibleConflict;
            } else {
                summary.status = KeyOccupancyStatus::ModUsed;
            }
        } else if (isReservedSystemKey(layoutKey.dxScanCode) ||
                   isModifierScanCode(layoutKey.dxScanCode)) {
            summary.status = KeyOccupancyStatus::ReservedSystem;
        } else if (!menuOnlyBindings.empty()) {
            summary.status = KeyOccupancyStatus::MenuOnlyUsed;
            summary.bindings = std::move(menuOnlyBindings);
        } else {
            summary.status = KeyOccupancyStatus::Free;
        }

        summaries.push_back(std::move(summary));
    }

    return summaries;
}

std::vector<std::uint32_t> findRecommendedFreeKeys(
    std::span<const KeyBindingEntry> entries,
    InputDevice device,
    InputContextScope scope,
    std::string_view excludeModName,
    const AnalyzerOptions& options,
    std::size_t maxCount) {
    if (maxCount == 0) {
        return {};
    }

    const auto deduped = deduplicateBindings(entries);
    std::span<const std::uint32_t> candidates;
    switch (device) {
    case InputDevice::Keyboard:
        candidates = kKeyboardRecommendationPriority;
        break;
    case InputDevice::Mouse:
        candidates = kMouseRecommendationPriority;
        break;
    case InputDevice::Gamepad:
        candidates = kGamepadRecommendationPriority;
        break;
    }

    std::vector<std::uint32_t> freeKeys;
    freeKeys.reserve(std::min(maxCount, candidates.size()));

    for (const std::uint32_t dxScanCode : candidates) {
        if (options.ignoredScanCodes.contains(dxScanCode)) {
            continue;
        }
        if (isReservedSystemKey(dxScanCode) || isModifierScanCode(dxScanCode)) {
            continue;
        }

        const KeyCombo candidate{device, dxScanCode, ModifierFlags::None};
        const auto conflicts = queryConflictsForKey(
            deduped, candidate, scope, excludeModName, options);
        if (!conflicts.empty()) {
            continue;
        }

        freeKeys.push_back(dxScanCode);
        if (freeKeys.size() >= maxCount) {
            break;
        }
    }

    return freeKeys;
}

}  // namespace keybind
