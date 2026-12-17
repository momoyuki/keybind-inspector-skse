#include "keybind/ConflictAnalyzer.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <tuple>
#include <unordered_set>

namespace keybind {
namespace {

[[nodiscard]] std::string toLowerAscii(std::string_view value) {
    std::string lowered;
    lowered.reserve(value.size());
    for (const char ch : value) {
        lowered.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return lowered;
}

[[nodiscard]] bool ciEquals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool isHigherDetailThanPapyrus(KeySourceType source) noexcept {
    return source == KeySourceType::McmHelper ||
           source == KeySourceType::SkyUiMcm ||
           source == KeySourceType::DirectApi ||
           source == KeySourceType::SksePluginKnown ||
           source == KeySourceType::SkseMenuFramework;
}

[[nodiscard]] int sourcePriority(KeySourceType source) noexcept {
    switch (source) {
    case KeySourceType::DirectApi:
        return 7;
    case KeySourceType::McmHelper:
        return 6;
    case KeySourceType::SkyUiMcm:
        return 5;
    case KeySourceType::SkseMenuFramework:
        return 4;
    case KeySourceType::SksePluginKnown:
        return 3;
    case KeySourceType::VanillaControl:
        return 2;
    case KeySourceType::PapyrusRegisterKey:
        return 1;
    case KeySourceType::SksePluginHeuristic:
        return 0;
    }
    return 0;
}

[[nodiscard]] bool containsIgnoreCase(
    const std::unordered_set<std::string>& set,
    std::string_view value) noexcept {
    if (set.empty() || value.empty()) {
        return false;
    }
    for (const auto& item : set) {
        if (ciEquals(item, value)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool isFilteredOut(
    const KeyBindingEntry& entry,
    const AnalyzerOptions& options) noexcept {
    if (entry.disabled || !entry.key.isBound()) {
        return true;
    }
    if (!options.includeVanilla && entry.source == KeySourceType::VanillaControl) {
        return true;
    }
    if (!options.includeHeuristic && entry.confidence == ConfidenceLevel::Heuristic) {
        return true;
    }
    if (options.ignoredScanCodes.contains(entry.key.dxScanCode)) {
        return true;
    }
    if (!entry.id.empty() && options.ignoredBindingIds.contains(entry.id)) {
        return true;
    }
    if (containsIgnoreCase(options.ignoredMods, entry.modName)) {
        return true;
    }
    return false;
}

[[nodiscard]] std::uint8_t severityRank(ConflictSeverity severity) noexcept {
    return static_cast<std::uint8_t>(severity);
}

[[nodiscard]] ConflictSeverity classifyExactMatchSeverity(
    const KeyBindingEntry& entry,
    InputContextScope candidateScope) noexcept {
    if (entry.source == KeySourceType::VanillaControl) {
        return ConflictSeverity::VanillaOverlap;
    }
    if (entry.confidence == ConfidenceLevel::Heuristic) {
        return ConflictSeverity::Possible;
    }
    if (entry.scope == InputContextScope::MenuOnly &&
        candidateScope == InputContextScope::MenuOnly) {
        return ConflictSeverity::Possible;
    }
    return ConflictSeverity::Critical;
}

[[nodiscard]] std::string describeExactMatchReason(
    const KeyBindingEntry& entry,
    ConflictSeverity severity) {
    if (severity == ConflictSeverity::VanillaOverlap) {
        return "Overlaps Skyrim control: " + entry.actionName;
    }
    if (entry.confidence == ConfidenceLevel::Heuristic) {
        return "Heuristic config match from " + entry.modName;
    }
    if (severity == ConflictSeverity::Possible) {
        return "Menu-only binding overlap with " + entry.modName;
    }
    return "Keybind already used by " + entry.modName + " (" + entry.actionName + ")";
}

void addUniqueReason(std::vector<std::string>& reasons, const std::string& reason) {
    if (std::find(reasons.begin(), reasons.end(), reason) == reasons.end()) {
        reasons.push_back(reason);
    }
}

[[nodiscard]] bool hasDistinctNonVanillaMods(std::span<const KeyBindingEntry> entries) noexcept {
    std::string firstMod;
    for (const auto& entry : entries) {
        if (entry.source == KeySourceType::VanillaControl) {
            continue;
        }
        if (firstMod.empty()) {
            firstMod = toLowerAscii(entry.modName);
        } else if (toLowerAscii(entry.modName) != firstMod) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::size_t countNonVanillaEntries(std::span<const KeyBindingEntry> entries) noexcept {
    std::size_t count = 0;
    for (const auto& entry : entries) {
        if (entry.source != KeySourceType::VanillaControl) {
            ++count;
        }
    }
    return count;
}

[[nodiscard]] std::size_t countVanillaEntries(std::span<const KeyBindingEntry> entries) noexcept {
    std::size_t count = 0;
    for (const auto& entry : entries) {
        if (entry.source == KeySourceType::VanillaControl) {
            ++count;
        }
    }
    return count;
}

}  // namespace

bool scopesCanCollide(InputContextScope a, InputContextScope b) noexcept {
    if (a == InputContextScope::Global || b == InputContextScope::Global) {
        return true;
    }
    return a == b;
}

std::vector<KeyBindingEntry> deduplicateBindings(std::span<const KeyBindingEntry> entries) {
    struct ModKeyBucket {
        KeyCombo key;
        std::string modLower;
    };

    std::vector<KeyBindingEntry> boundEntries;
    boundEntries.reserve(entries.size());
    for (const auto& entry : entries) {
        if (!entry.key.isBound()) {
            continue;
        }
        auto copy = entry;
        copy.key = copy.key.normalized();
        boundEntries.push_back(std::move(copy));
    }

    // Identify (modName, key) pairs that have a detailed MCM/API/Known source
    // so redundant Papyrus RegisterForKey listeners for the same mod+key collapse cleanly.
    std::set<std::tuple<std::string, InputDevice, std::uint32_t, std::uint8_t>> detailedModKeys;
    for (const auto& entry : boundEntries) {
        if (isHigherDetailThanPapyrus(entry.source)) {
            detailedModKeys.emplace(
                toLowerAscii(entry.modName),
                entry.key.device,
                entry.key.dxScanCode,
                entry.key.modifiers);
        }
    }

    using ExactKey = std::tuple<std::string, std::string, InputDevice, std::uint32_t, std::uint8_t>;
    std::map<ExactKey, KeyBindingEntry> dedupedByAction;

    for (const auto& entry : boundEntries) {
        const auto modLower = toLowerAscii(entry.modName);
        const auto modKeyTuple = std::make_tuple(
            modLower, entry.key.device, entry.key.dxScanCode, entry.key.modifiers);

        if (entry.source == KeySourceType::PapyrusRegisterKey &&
            detailedModKeys.contains(modKeyTuple)) {
            continue;
        }

        const ExactKey exactKey{
            modLower,
            toLowerAscii(entry.actionName),
            entry.key.device,
            entry.key.dxScanCode,
            entry.key.modifiers,
        };

        const auto it = dedupedByAction.find(exactKey);
        if (it == dedupedByAction.end()) {
            dedupedByAction.emplace(exactKey, entry);
            continue;
        }

        const auto existingConfidence = static_cast<std::uint8_t>(it->second.confidence);
        const auto candidateConfidence = static_cast<std::uint8_t>(entry.confidence);
        if (candidateConfidence < existingConfidence ||
            (candidateConfidence == existingConfidence &&
             sourcePriority(entry.source) > sourcePriority(it->second.source))) {
            it->second = entry;
        }
    }

    std::vector<KeyBindingEntry> result;
    result.reserve(dedupedByAction.size());
    for (auto& [ignored, entry] : dedupedByAction) {
        (void)ignored;
        result.push_back(std::move(entry));
    }
    return result;
}

std::vector<ConflictFinding> queryConflictsForKey(
    std::span<const KeyBindingEntry> entries,
    KeyCombo candidate,
    InputContextScope candidateScope,
    std::string_view excludeModName,
    const AnalyzerOptions& options) {
    const KeyCombo normalizedCandidate = candidate.normalized();
    if (!normalizedCandidate.isBound() ||
        options.ignoredScanCodes.contains(normalizedCandidate.dxScanCode)) {
        return {};
    }

    const auto deduped = deduplicateBindings(entries);
    std::vector<ConflictFinding> findings;

    for (const auto& entry : deduped) {
        if (isFilteredOut(entry, options)) {
            continue;
        }
        if (!excludeModName.empty() && ciEquals(entry.modName, excludeModName)) {
            continue;
        }
        if (!options.includeMenuOnly &&
            entry.scope == InputContextScope::MenuOnly &&
            candidateScope == InputContextScope::Gameplay) {
            continue;
        }
        if (!scopesCanCollide(candidateScope, entry.scope)) {
            continue;
        }
        if (entry.key.device != normalizedCandidate.device ||
            entry.key.dxScanCode != normalizedCandidate.dxScanCode) {
            continue;
        }

        if (entry.key.modifiers == normalizedCandidate.modifiers) {
            const auto severity = classifyExactMatchSeverity(entry, candidateScope);
            findings.push_back(ConflictFinding{
                .severity = severity,
                .reason = describeExactMatchReason(entry, severity),
                .entry = entry,
            });
            continue;
        }

        const bool onePlainOneCombo =
            (entry.key.modifiers == ModifierFlags::None) !=
            (normalizedCandidate.modifiers == ModifierFlags::None);
        if (onePlainOneCombo && options.treatPlainVsComboAsConflict) {
            findings.push_back(ConflictFinding{
                .severity = ConflictSeverity::Possible,
                .reason = "Plain key overlaps modifier combo (" + entry.modName + ")",
                .entry = entry,
            });
        }
    }

    std::sort(
        findings.begin(),
        findings.end(),
        [](const ConflictFinding& a, const ConflictFinding& b) {
            if (a.severity != b.severity) {
                return severityRank(a.severity) > severityRank(b.severity);
            }
            const auto modCmp = toLowerAscii(a.entry.modName).compare(toLowerAscii(b.entry.modName));
            if (modCmp != 0) {
                return modCmp < 0;
            }
            return toLowerAscii(a.entry.actionName) < toLowerAscii(b.entry.actionName);
        });

    return findings;
}

std::vector<ConflictGroup> analyzeAllConflicts(
    std::span<const KeyBindingEntry> entries,
    const AnalyzerOptions& options) {
    const auto deduped = deduplicateBindings(entries);
    std::vector<KeyBindingEntry> active;
    active.reserve(deduped.size());
    for (const auto& entry : deduped) {
        if (!isFilteredOut(entry, options)) {
            active.push_back(entry);
        }
    }

    std::set<KeyCombo> distinctKeys;
    for (const auto& entry : active) {
        distinctKeys.insert(entry.key);
    }

    std::vector<ConflictGroup> groups;

    for (const auto& key : distinctKeys) {
        std::vector<KeyBindingEntry> exactEntries;
        for (const auto& entry : active) {
            if (entry.key == key) {
                exactEntries.push_back(entry);
            }
        }

        std::vector<KeyBindingEntry> plainOverlapEntries;
        if (key.modifiers != ModifierFlags::None && options.treatPlainVsComboAsConflict) {
            const KeyCombo plainKey{key.device, key.dxScanCode, ModifierFlags::None};
            for (const auto& entry : active) {
                if (entry.key == plainKey) {
                    plainOverlapEntries.push_back(entry);
                }
            }
        }

        std::vector<KeyBindingEntry> groupEntries;
        std::vector<std::string> reasons;
        bool hasAnyCollision = false;
        bool hasExactModVsModCollision = false;
        bool hasVanillaOverlap = false;
        bool hasPossibleOnlyCollision = false;

        // Check exact matches among entries sharing the identical KeyCombo
        for (std::size_t i = 0; i < exactEntries.size(); ++i) {
            for (std::size_t j = i + 1; j < exactEntries.size(); ++j) {
                const auto& a = exactEntries[i];
                const auto& b = exactEntries[j];
                if (a.source == KeySourceType::VanillaControl &&
                    b.source == KeySourceType::VanillaControl) {
                    continue;
                }
                if (!options.includeMenuOnly &&
                    a.scope == InputContextScope::MenuOnly &&
                    b.scope == InputContextScope::MenuOnly) {
                    continue;
                }
                if (!scopesCanCollide(a.scope, b.scope)) {
                    continue;
                }

                hasAnyCollision = true;
                groupEntries.push_back(a);
                groupEntries.push_back(b);

                const bool involvesVanilla =
                    a.source == KeySourceType::VanillaControl ||
                    b.source == KeySourceType::VanillaControl;
                const bool involvesHeuristic =
                    a.confidence == ConfidenceLevel::Heuristic ||
                    b.confidence == ConfidenceLevel::Heuristic;
                const bool bothMenuOnly =
                    a.scope == InputContextScope::MenuOnly &&
                    b.scope == InputContextScope::MenuOnly;

                if (involvesVanilla) {
                    hasVanillaOverlap = true;
                    addUniqueReason(reasons, "Overlaps Skyrim vanilla control");
                } else if (involvesHeuristic || bothMenuOnly) {
                    hasPossibleOnlyCollision = true;
                    addUniqueReason(
                        reasons,
                        involvesHeuristic ? "Possible conflict (heuristic config entry)"
                                          : "Menu-only keybind overlap");
                } else {
                    hasExactModVsModCollision = true;
                    addUniqueReason(reasons, "Multiple mods share the same key");
                }
            }
        }

        // Check modifier combo vs plain key on the same scan code
        for (const auto& comboEntry : exactEntries) {
            for (const auto& plainEntry : plainOverlapEntries) {
                if (comboEntry.source == KeySourceType::VanillaControl &&
                    plainEntry.source == KeySourceType::VanillaControl) {
                    continue;
                }
                if (!options.includeMenuOnly &&
                    comboEntry.scope == InputContextScope::MenuOnly &&
                    plainEntry.scope == InputContextScope::MenuOnly) {
                    continue;
                }
                if (!scopesCanCollide(comboEntry.scope, plainEntry.scope)) {
                    continue;
                }

                hasAnyCollision = true;
                hasPossibleOnlyCollision = true;
                groupEntries.push_back(comboEntry);
                groupEntries.push_back(plainEntry);
                addUniqueReason(reasons, "Plain key overlaps modifier combo");
            }
        }

        if (!hasAnyCollision) {
            continue;
        }

        // Deduplicate entries inside the group while preserving deterministic order
        std::vector<KeyBindingEntry> uniqueGroupEntries;
        for (const auto& candidate : groupEntries) {
            const bool alreadyAdded = std::any_of(
                uniqueGroupEntries.begin(),
                uniqueGroupEntries.end(),
                [&](const KeyBindingEntry& existing) {
                    return existing.id == candidate.id &&
                           ciEquals(existing.modName, candidate.modName) &&
                           ciEquals(existing.actionName, candidate.actionName) &&
                           existing.key == candidate.key &&
                           existing.source == candidate.source;
                });
            if (!alreadyAdded) {
                uniqueGroupEntries.push_back(candidate);
            }
        }

        std::sort(
            uniqueGroupEntries.begin(),
            uniqueGroupEntries.end(),
            [](const KeyBindingEntry& a, const KeyBindingEntry& b) {
                const auto modCmp = toLowerAscii(a.modName).compare(toLowerAscii(b.modName));
                if (modCmp != 0) {
                    return modCmp < 0;
                }
                return toLowerAscii(a.actionName) < toLowerAscii(b.actionName);
            });

        const std::size_t modCount = countNonVanillaEntries(uniqueGroupEntries);
        const std::size_t vanillaCount = countVanillaEntries(uniqueGroupEntries);
        const bool multipleDistinctMods = hasDistinctNonVanillaMods(uniqueGroupEntries);

        ConflictSeverity severity = ConflictSeverity::Possible;
        if (vanillaCount == 0 && modCount >= 2 && !multipleDistinctMods) {
            severity = ConflictSeverity::SameModOrIgnored;
            reasons.clear();
            reasons.push_back("Duplicate key within the same mod");
        } else if (hasExactModVsModCollision && multipleDistinctMods) {
            severity = ConflictSeverity::Critical;
        } else if (hasVanillaOverlap && !plainOverlapEntries.empty() && modCount == 0) {
            severity = ConflictSeverity::Possible;
        } else if (hasVanillaOverlap && multipleDistinctMods) {
            severity = ConflictSeverity::Critical;
        } else if (hasVanillaOverlap && !hasExactModVsModCollision &&
                   std::any_of(
                       exactEntries.begin(),
                       exactEntries.end(),
                       [](const KeyBindingEntry& e) {
                           return e.source != KeySourceType::VanillaControl;
                       })) {
            severity = ConflictSeverity::VanillaOverlap;
        } else if (hasPossibleOnlyCollision) {
            severity = ConflictSeverity::Possible;
        }

        groups.push_back(ConflictGroup{
            .key = key,
            .highestSeverity = severity,
            .entries = std::move(uniqueGroupEntries),
            .reasons = std::move(reasons),
        });
    }

    std::sort(
        groups.begin(),
        groups.end(),
        [](const ConflictGroup& a, const ConflictGroup& b) {
            if (a.highestSeverity != b.highestSeverity) {
                return severityRank(a.highestSeverity) > severityRank(b.highestSeverity);
            }
            if (a.key.device != b.key.device) {
                return static_cast<std::uint8_t>(a.key.device) <
                       static_cast<std::uint8_t>(b.key.device);
            }
            if (a.key.dxScanCode != b.key.dxScanCode) {
                return a.key.dxScanCode < b.key.dxScanCode;
            }
            return a.key.modifiers < b.key.modifiers;
        });

    return groups;
}

}  // namespace keybind
