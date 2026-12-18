#include "keybind/ui/InspectorViewModel.h"

#include "keybind/KeyCode.h"
#include "keybind/scanners/ScannerCommon.h"

#include <algorithm>
#include <tuple>

namespace keybind::ui {
namespace {

[[nodiscard]] bool containsCaseInsensitive(
    std::string_view haystack,
    std::string_view lowerNeedle) {
    if (lowerNeedle.empty()) {
        return true;
    }
    const auto lowerHaystack = scanners::toLowerAscii(haystack);
    return lowerHaystack.find(lowerNeedle) != std::string::npos;
}

[[nodiscard]] bool entryMatchesSearch(
    const KeyBindingEntry& entry,
    std::string_view lowerNeedle) {
    if (lowerNeedle.empty()) {
        return true;
    }
    return containsCaseInsensitive(entry.modName, lowerNeedle) ||
           containsCaseInsensitive(entry.actionName, lowerNeedle) ||
           containsCaseInsensitive(formatKeyCombo(entry.key), lowerNeedle) ||
           containsCaseInsensitive(entry.configPath, lowerNeedle) ||
           containsCaseInsensitive(sourceTypeLabel(entry.source), lowerNeedle);
}

[[nodiscard]] bool groupMatchesSearch(
    const ConflictGroup& group,
    std::string_view lowerNeedle) {
    if (lowerNeedle.empty()) {
        return true;
    }
    if (containsCaseInsensitive(formatKeyCombo(group.key), lowerNeedle)) {
        return true;
    }
    for (const auto& reason : group.reasons) {
        if (containsCaseInsensitive(reason, lowerNeedle)) {
            return true;
        }
    }
    for (const auto& entry : group.entries) {
        if (entryMatchesSearch(entry, lowerNeedle)) {
            return true;
        }
    }
    return false;
}

}  // namespace

AnalyzerOptions InspectorFilterState::toAnalyzerOptions() const {
    return AnalyzerOptions{
        .includeVanilla = includeVanilla,
        .includeHeuristic = includeHeuristic,
        .includeMenuOnly = includeMenuOnly,
        .treatPlainVsComboAsConflict = true,
        .ignoredBindingIds = {},
        .ignoredMods = ignoredMods,
        .ignoredScanCodes = ignoredScanCodes,
    };
}

std::string_view sourceTypeLabel(KeySourceType source) noexcept {
    switch (source) {
    case KeySourceType::VanillaControl:
        return "Vanilla Control";
    case KeySourceType::McmHelper:
        return "MCM Helper";
    case KeySourceType::SkyUiMcm:
        return "Classic SkyUI MCM";
    case KeySourceType::PapyrusRegisterKey:
        return "Papyrus RegisterForKey";
    case KeySourceType::SkseMenuFramework:
        return "SKSE Menu Framework";
    case KeySourceType::SksePluginKnown:
        return "Known SKSE Plugin";
    case KeySourceType::SksePluginHeuristic:
        return "Heuristic Config";
    case KeySourceType::DirectApi:
        return "Direct API";
    }
    return "Unknown";
}

std::string_view confidenceLabel(ConfidenceLevel confidence) noexcept {
    switch (confidence) {
    case ConfidenceLevel::Exact:
        return "Exact";
    case ConfidenceLevel::High:
        return "High";
    case ConfidenceLevel::Heuristic:
        return "Heuristic (?)";
    }
    return "Unknown";
}

std::string_view scopeLabel(InputContextScope scope) noexcept {
    switch (scope) {
    case InputContextScope::Gameplay:
        return "Gameplay";
    case InputContextScope::MenuOnly:
        return "Menu Only";
    case InputContextScope::Global:
        return "Global";
    }
    return "Unknown";
}

std::string_view severityLabel(ConflictSeverity severity) noexcept {
    switch (severity) {
    case ConflictSeverity::None:
        return "None";
    case ConflictSeverity::SameModOrIgnored:
        return "Same Mod / Ignored";
    case ConflictSeverity::Possible:
        return "Possible";
    case ConflictSeverity::VanillaOverlap:
        return "Vanilla Overlap";
    case ConflictSeverity::Critical:
        return "Critical";
    }
    return "Unknown";
}

std::string_view deviceLabel(InputDevice device) noexcept {
    switch (device) {
    case InputDevice::Keyboard:
        return "Keyboard";
    case InputDevice::Mouse:
        return "Mouse";
    case InputDevice::Gamepad:
        return "Gamepad";
    }
    return "Unknown";
}

std::string_view occupancyStatusLabel(KeyOccupancyStatus status) noexcept {
    switch (status) {
    case KeyOccupancyStatus::Free:
        return "Free";
    case KeyOccupancyStatus::ReservedSystem:
        return "Reserved System";
    case KeyOccupancyStatus::MenuOnlyUsed:
        return "Menu-Only Used";
    case KeyOccupancyStatus::PossibleConflict:
        return "Possible / Heuristic";
    case KeyOccupancyStatus::VanillaUsed:
        return "Skyrim Control";
    case KeyOccupancyStatus::ModUsed:
        return "Mod Used";
    case KeyOccupancyStatus::Conflicted:
        return "Conflicted";
    }
    return "Unknown";
}

InspectorSnapshotView InspectorViewModel::buildView(
    std::span<const KeyBindingEntry> rawEntries,
    std::uint64_t generation,
    const InspectorFilterState& filter) {
    InspectorSnapshotView view;
    view.generation = generation;
    view.totalBindings = rawEntries.size();

    const AnalyzerOptions analyzerOptions = filter.toAnalyzerOptions();
    const std::string lowerSearch =
        scanners::toLowerAscii(scanners::trimAscii(filter.searchQuery));

    auto allGroups = analyzeAllConflicts(rawEntries, analyzerOptions);
    for (auto& group : allGroups) {
        if (!groupMatchesSearch(group, lowerSearch)) {
            continue;
        }
        if (filter.deviceFilter && group.key.device != *filter.deviceFilter) {
            continue;
        }
        switch (group.highestSeverity) {
        case ConflictSeverity::Critical:
            ++view.criticalConflictGroups;
            break;
        case ConflictSeverity::VanillaOverlap:
            ++view.vanillaOverlapGroups;
            break;
        case ConflictSeverity::Possible:
            ++view.possibleConflictGroups;
            break;
        default:
            break;
        }
        view.conflictGroups.push_back(std::move(group));
    }

    for (const auto& entry : rawEntries) {
        if (entry.disabled || !entry.key.isBound()) {
            continue;
        }
        if (!filter.includeVanilla && entry.source == KeySourceType::VanillaControl) {
            continue;
        }
        if (!filter.includeHeuristic && entry.confidence == ConfidenceLevel::Heuristic) {
            continue;
        }
        if (!filter.includeMenuOnly && entry.scope == InputContextScope::MenuOnly) {
            continue;
        }
        if (filter.deviceFilter && entry.key.device != *filter.deviceFilter) {
            continue;
        }
        if (!entryMatchesSearch(entry, lowerSearch)) {
            continue;
        }
        view.allBindings.push_back(entry);
    }

    std::sort(
        view.allBindings.begin(),
        view.allBindings.end(),
        [](const KeyBindingEntry& a, const KeyBindingEntry& b) {
            const auto modCmp =
                scanners::toLowerAscii(a.modName).compare(scanners::toLowerAscii(b.modName));
            if (modCmp != 0) {
                return modCmp < 0;
            }
            const auto actCmp =
                scanners::toLowerAscii(a.actionName).compare(scanners::toLowerAscii(b.actionName));
            if (actCmp != 0) {
                return actCmp < 0;
            }
            return std::tie(a.key.device, a.key.dxScanCode, a.key.modifiers) <
                   std::tie(b.key.device, b.key.dxScanCode, b.key.modifiers);
        });

    view.keyboardMap = evaluateKeyboardMap(
        rawEntries, filter.freeKeyScope, {}, analyzerOptions);
    view.recommendedFreeKeys = findRecommendedFreeKeys(
        rawEntries,
        filter.deviceFilter.value_or(InputDevice::Keyboard),
        filter.freeKeyScope,
        {},
        analyzerOptions,
        16);

    return view;
}

}  // namespace keybind::ui
