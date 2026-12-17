#pragma once

#include "keybind/KeybindModels.h"

#include <span>
#include <string_view>
#include <vector>

namespace keybind {

[[nodiscard]] bool scopesCanCollide(InputContextScope a, InputContextScope b) noexcept;

[[nodiscard]] std::vector<KeyBindingEntry> deduplicateBindings(
    std::span<const KeyBindingEntry> entries);

[[nodiscard]] std::vector<ConflictFinding> queryConflictsForKey(
    std::span<const KeyBindingEntry> entries,
    KeyCombo candidate,
    InputContextScope candidateScope,
    std::string_view excludeModName = {},
    const AnalyzerOptions& options = {});

[[nodiscard]] std::vector<ConflictGroup> analyzeAllConflicts(
    std::span<const KeyBindingEntry> entries,
    const AnalyzerOptions& options = {});

}  // namespace keybind
