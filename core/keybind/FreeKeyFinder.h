#pragma once

#include "keybind/KeybindModels.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace keybind {

enum class KeyOccupancyStatus : std::uint8_t {
    Free = 0,
    ReservedSystem = 1,
    MenuOnlyUsed = 2,
    PossibleConflict = 3,
    VanillaUsed = 4,
    ModUsed = 5,
    Conflicted = 6,
};

struct KeyStatusSummary {
    std::uint32_t dxScanCode{0};
    KeyOccupancyStatus status{KeyOccupancyStatus::Free};
    std::vector<KeyBindingEntry> bindings;
};

[[nodiscard]] std::vector<KeyStatusSummary> evaluateKeyboardMap(
    std::span<const KeyBindingEntry> entries,
    InputContextScope scope = InputContextScope::Gameplay,
    std::string_view excludeModName = {},
    const AnalyzerOptions& options = {});

[[nodiscard]] std::vector<std::uint32_t> findRecommendedFreeKeys(
    std::span<const KeyBindingEntry> entries,
    InputDevice device = InputDevice::Keyboard,
    InputContextScope scope = InputContextScope::Gameplay,
    std::string_view excludeModName = {},
    const AnalyzerOptions& options = {},
    std::size_t maxCount = 12);

}  // namespace keybind
