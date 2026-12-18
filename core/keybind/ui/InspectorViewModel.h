#pragma once

#include "keybind/ConflictAnalyzer.h"
#include "keybind/FreeKeyFinder.h"
#include "keybind/KeybindModels.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace keybind::ui {

enum class InspectorTab : std::uint8_t {
    Conflicts = 0,
    AllKeybinds = 1,
    FreeKeys = 2,
    SettingsAndScan = 3,
};

struct InspectorFilterState {
    std::string searchQuery;
    bool includeVanilla{true};
    bool includeHeuristic{true};
    bool includeMenuOnly{false};
    bool highlightFreeOnly{false};
    std::optional<InputDevice> deviceFilter;
    InputContextScope freeKeyScope{InputContextScope::Gameplay};
    std::unordered_set<std::uint32_t> ignoredScanCodes;
    std::unordered_set<std::string> ignoredMods;

    [[nodiscard]] AnalyzerOptions toAnalyzerOptions() const;
};

struct InspectorSnapshotView {
    std::uint64_t generation{0};
    std::size_t totalBindings{0};
    std::size_t criticalConflictGroups{0};
    std::size_t vanillaOverlapGroups{0};
    std::size_t possibleConflictGroups{0};
    std::vector<ConflictGroup> conflictGroups;
    std::vector<KeyBindingEntry> allBindings;
    std::vector<KeyStatusSummary> keyboardMap;
    std::vector<std::uint32_t> recommendedFreeKeys;
};

[[nodiscard]] std::string_view sourceTypeLabel(KeySourceType source) noexcept;
[[nodiscard]] std::string_view confidenceLabel(ConfidenceLevel confidence) noexcept;
[[nodiscard]] std::string_view scopeLabel(InputContextScope scope) noexcept;
[[nodiscard]] std::string_view severityLabel(ConflictSeverity severity) noexcept;
[[nodiscard]] std::string_view deviceLabel(InputDevice device) noexcept;
[[nodiscard]] std::string_view occupancyStatusLabel(KeyOccupancyStatus status) noexcept;

class InspectorViewModel {
public:
    [[nodiscard]] static InspectorSnapshotView buildView(
        std::span<const KeyBindingEntry> rawEntries,
        std::uint64_t generation,
        const InspectorFilterState& filter);
};

}  // namespace keybind::ui
