#pragma once

#include "KeybindInspectorAPI.h"
#include "keybind/KeybindModels.h"

#include <atomic>
#include <cstdint>
#include <map>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace keybind::runtime {

[[nodiscard]] KeyCombo toKeyCombo(api::KeySpec spec) noexcept;
[[nodiscard]] api::KeySpec toApiKeySpec(KeyCombo combo) noexcept;
[[nodiscard]] InputContextScope toContextScope(std::uint8_t rawScope) noexcept;

class KeybindRegistry {
public:
    KeybindRegistry() = default;

    void setPassiveBindings(std::vector<KeyBindingEntry> entries);
    void setControlMapBindings(std::vector<KeyBindingEntry> entries);
    void setClassicMcmBindings(std::vector<KeyBindingEntry> entries);

    void recordPapyrusRegisterKey(
        std::uint64_t ownerHandle,
        std::string modName,
        std::string scriptName,
        std::string configPath,
        std::uint32_t dxScanCode);
    void recordPapyrusUnregisterKey(std::uint64_t ownerHandle, std::uint32_t dxScanCode);
    void recordPapyrusUnregisterAllKeys(std::uint64_t ownerHandle);
    void clearPapyrusBindings();

    bool registerDirectBinding(const api::RegisterBindingRequest& request);
    bool unregisterDirectBinding(std::string_view bindingId);
    void clearDirectBindings();

    [[nodiscard]] std::vector<KeyBindingEntry> snapshot() const;
    [[nodiscard]] std::uint64_t snapshotGeneration() const noexcept;

    // When outBuffer is nullptr or capacity == 0, returns the total number of conflicts.
    // Otherwise writes up to capacity records and returns the number of records written.
    [[nodiscard]] std::uint32_t queryConflicts(
        api::KeySpec key,
        std::uint8_t scope,
        const char* excludeModName,
        api::ConflictRecord* outBuffer,
        std::uint32_t capacity,
        const AnalyzerOptions& options = {}) const;

    [[nodiscard]] std::uint8_t getHighestSeverity(
        api::KeySpec key,
        std::uint8_t scope,
        const char* excludeModName,
        const AnalyzerOptions& options = {}) const;

    // When outDxScanCodes is nullptr or capacity == 0, returns available recommended count (up to 64).
    // Otherwise writes up to capacity scan codes and returns the number written.
    [[nodiscard]] std::uint32_t getFreeKeys(
        std::uint8_t device,
        std::uint8_t scope,
        std::uint32_t* outDxScanCodes,
        std::uint32_t capacity,
        const AnalyzerOptions& options = {}) const;

private:
    void rebuildMergedLocked();

    mutable std::shared_mutex mutex_;
    std::atomic<std::uint64_t> generation_{1};

    std::vector<KeyBindingEntry> passiveEntries_;
    std::vector<KeyBindingEntry> controlMapEntries_;
    std::vector<KeyBindingEntry> classicMcmEntries_;
    std::map<std::pair<std::uint64_t, std::uint32_t>, KeyBindingEntry> papyrusEntries_;
    std::map<std::string, KeyBindingEntry, std::less<>> directApiEntries_;

    std::vector<KeyBindingEntry> mergedEntries_;
};

}  // namespace keybind::runtime
