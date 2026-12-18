#include "keybind/runtime/KeybindRegistry.h"

#include "keybind/ConflictAnalyzer.h"
#include "keybind/FreeKeyFinder.h"
#include "keybind/KeyCode.h"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <sstream>

namespace keybind::runtime {
namespace {

template <std::size_t N>
void copyCStringTruncated(char (&dest)[N], std::string_view src) noexcept {
    static_assert(N > 0);
    const std::size_t count = std::min(src.size(), N - 1);
    if (count > 0) {
        std::memcpy(dest, src.data(), count);
    }
    dest[count] = '\0';
}

[[nodiscard]] InputDevice toInputDevice(std::uint8_t rawDevice, std::uint32_t dxScanCode) noexcept {
    switch (rawDevice) {
    case static_cast<std::uint8_t>(api::Device::Keyboard):
        return InputDevice::Keyboard;
    case static_cast<std::uint8_t>(api::Device::Mouse):
        return InputDevice::Mouse;
    case static_cast<std::uint8_t>(api::Device::Gamepad):
        return InputDevice::Gamepad;
    default:
        return deviceFromDxScanCode(dxScanCode);
    }
}

[[nodiscard]] std::string formatOwnerHex(std::uint64_t ownerHandle) {
    std::ostringstream oss;
    oss << std::uppercase << std::hex << ownerHandle;
    return oss.str();
}

}  // namespace

KeyCombo toKeyCombo(api::KeySpec spec) noexcept {
    return KeyCombo{
        .device = toInputDevice(spec.device, spec.dxScanCode),
        .dxScanCode = spec.dxScanCode,
        .modifiers = static_cast<std::uint8_t>(spec.modifiers & ModifierFlags::Mask),
    };
}

api::KeySpec toApiKeySpec(KeyCombo combo) noexcept {
    const auto norm = combo.normalized();
    return api::KeySpec{
        .device = static_cast<std::uint8_t>(norm.device),
        .modifiers = norm.modifiers,
        .reserved = 0,
        .dxScanCode = norm.dxScanCode,
    };
}

InputContextScope toContextScope(std::uint8_t rawScope) noexcept {
    switch (rawScope) {
    case static_cast<std::uint8_t>(api::ContextScope::MenuOnly):
        return InputContextScope::MenuOnly;
    case static_cast<std::uint8_t>(api::ContextScope::Global):
        return InputContextScope::Global;
    case static_cast<std::uint8_t>(api::ContextScope::Gameplay):
    default:
        return InputContextScope::Gameplay;
    }
}

void KeybindRegistry::setPassiveBindings(std::vector<KeyBindingEntry> entries) {
    std::unique_lock lock(mutex_);
    passiveEntries_ = std::move(entries);
    rebuildMergedLocked();
}

void KeybindRegistry::setControlMapBindings(std::vector<KeyBindingEntry> entries) {
    std::unique_lock lock(mutex_);
    controlMapEntries_ = std::move(entries);
    rebuildMergedLocked();
}

void KeybindRegistry::setClassicMcmBindings(std::vector<KeyBindingEntry> entries) {
    std::unique_lock lock(mutex_);
    classicMcmEntries_ = std::move(entries);
    rebuildMergedLocked();
}

void KeybindRegistry::recordPapyrusRegisterKey(
    std::uint64_t ownerHandle,
    std::string modName,
    std::string scriptName,
    std::string configPath,
    std::uint32_t dxScanCode) {
    if (dxScanCode == 0 || dxScanCode > 281u) {
        return;
    }

    if (modName.empty()) {
        modName = scriptName.empty() ? ("Papyrus (" + formatOwnerHex(ownerHandle) + ")")
                                     : scriptName;
    }
    const std::string action =
        scriptName.empty() ? "RegisterForKey" : ("RegisterForKey (" + scriptName + ")");

    KeyBindingEntry entry{
        .id = "papyrus:" + formatOwnerHex(ownerHandle) + ":" + std::to_string(dxScanCode),
        .modName = std::move(modName),
        .actionName = action,
        .key =
            KeyCombo{
                .device = deviceFromDxScanCode(dxScanCode),
                .dxScanCode = dxScanCode,
                .modifiers = ModifierFlags::None,
            },
        .source = KeySourceType::PapyrusRegisterKey,
        .confidence = ConfidenceLevel::High,
        .scope = InputContextScope::Gameplay,
        .configPath = std::move(configPath),
        .configKey = std::to_string(dxScanCode),
        .disabled = false,
    };

    std::unique_lock lock(mutex_);
    papyrusEntries_.insert_or_assign({ownerHandle, dxScanCode}, std::move(entry));
    rebuildMergedLocked();
}

void KeybindRegistry::recordPapyrusUnregisterKey(
    std::uint64_t ownerHandle,
    std::uint32_t dxScanCode) {
    std::unique_lock lock(mutex_);
    if (papyrusEntries_.erase({ownerHandle, dxScanCode}) > 0) {
        rebuildMergedLocked();
    }
}

void KeybindRegistry::recordPapyrusUnregisterAllKeys(std::uint64_t ownerHandle) {
    std::unique_lock lock(mutex_);
    bool erasedAny = false;
    for (auto it = papyrusEntries_.lower_bound({ownerHandle, 0u});
         it != papyrusEntries_.end() && it->first.first == ownerHandle;) {
        it = papyrusEntries_.erase(it);
        erasedAny = true;
    }
    if (erasedAny) {
        rebuildMergedLocked();
    }
}

void KeybindRegistry::clearPapyrusBindings() {
    std::unique_lock lock(mutex_);
    if (!papyrusEntries_.empty()) {
        papyrusEntries_.clear();
        rebuildMergedLocked();
    }
}

bool KeybindRegistry::registerDirectBinding(const api::RegisterBindingRequest& request) {
    if (!request.bindingId || request.bindingId[0] == '\0' || !request.modName ||
        request.modName[0] == '\0' || request.key.dxScanCode == 0) {
        return false;
    }

    const std::string bindingId(request.bindingId);
    const std::string action = (request.actionName && request.actionName[0] != '\0')
                                   ? std::string(request.actionName)
                                   : bindingId;

    KeyBindingEntry entry{
        .id = "api:" + bindingId,
        .modName = std::string(request.modName),
        .actionName = action,
        .key = toKeyCombo(request.key),
        .source = KeySourceType::DirectApi,
        .confidence = ConfidenceLevel::Exact,
        .scope = toContextScope(request.scope),
        .configPath = "DirectAPI",
        .configKey = bindingId,
        .disabled = false,
    };

    std::unique_lock lock(mutex_);
    directApiEntries_.insert_or_assign(bindingId, std::move(entry));
    rebuildMergedLocked();
    return true;
}

bool KeybindRegistry::unregisterDirectBinding(std::string_view bindingId) {
    if (bindingId.empty()) {
        return false;
    }
    std::unique_lock lock(mutex_);
    const auto it = directApiEntries_.find(bindingId);
    if (it == directApiEntries_.end()) {
        return false;
    }
    directApiEntries_.erase(it);
    rebuildMergedLocked();
    return true;
}

void KeybindRegistry::clearDirectBindings() {
    std::unique_lock lock(mutex_);
    if (!directApiEntries_.empty()) {
        directApiEntries_.clear();
        rebuildMergedLocked();
    }
}

std::vector<KeyBindingEntry> KeybindRegistry::snapshot() const {
    std::shared_lock lock(mutex_);
    return mergedEntries_;
}

std::uint64_t KeybindRegistry::snapshotGeneration() const noexcept {
    return generation_.load(std::memory_order_acquire);
}

std::uint32_t KeybindRegistry::queryConflicts(
    api::KeySpec key,
    std::uint8_t scope,
    const char* excludeModName,
    api::ConflictRecord* outBuffer,
    std::uint32_t capacity,
    const AnalyzerOptions& options) const {
    const KeyCombo candidate = toKeyCombo(key);
    if (!candidate.isBound()) {
        return 0;
    }

    const std::string_view exclude = excludeModName ? std::string_view(excludeModName) : "";
    const auto findings = [&]() {
        std::shared_lock lock(mutex_);
        return queryConflictsForKey(
            mergedEntries_, candidate, toContextScope(scope), exclude, options);
    }();

    if (!outBuffer || capacity == 0) {
        return static_cast<std::uint32_t>(findings.size());
    }

    const std::uint32_t count =
        static_cast<std::uint32_t>(std::min<std::size_t>(findings.size(), capacity));
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto& finding = findings[i];
        api::ConflictRecord record{};
        record.key = toApiKeySpec(finding.entry.key);
        record.source = static_cast<std::uint8_t>(finding.entry.source);
        record.confidence = static_cast<std::uint8_t>(finding.entry.confidence);
        record.scope = static_cast<std::uint8_t>(finding.entry.scope);
        record.severity = static_cast<std::uint8_t>(finding.severity);
        copyCStringTruncated(record.modName, finding.entry.modName);
        copyCStringTruncated(record.actionName, finding.entry.actionName);
        copyCStringTruncated(record.configPath, finding.entry.configPath);
        outBuffer[i] = record;
    }
    return count;
}

std::uint8_t KeybindRegistry::getHighestSeverity(
    api::KeySpec key,
    std::uint8_t scope,
    const char* excludeModName,
    const AnalyzerOptions& options) const {
    const KeyCombo candidate = toKeyCombo(key);
    if (!candidate.isBound()) {
        return static_cast<std::uint8_t>(api::ConflictSeverity::None);
    }

    const std::string_view exclude = excludeModName ? std::string_view(excludeModName) : "";
    const auto findings = [&]() {
        std::shared_lock lock(mutex_);
        return queryConflictsForKey(
            mergedEntries_, candidate, toContextScope(scope), exclude, options);
    }();

    std::uint8_t highest = static_cast<std::uint8_t>(api::ConflictSeverity::None);
    for (const auto& finding : findings) {
        highest = std::max(highest, static_cast<std::uint8_t>(finding.severity));
    }
    return highest;
}

std::uint32_t KeybindRegistry::getFreeKeys(
    std::uint8_t device,
    std::uint8_t scope,
    std::uint32_t* outDxScanCodes,
    std::uint32_t capacity,
    const AnalyzerOptions& options) const {
    const InputDevice dev = toInputDevice(device, 0);
    const std::size_t maxCount = (outDxScanCodes && capacity > 0) ? capacity : 64u;
    const auto keys = [&]() {
        std::shared_lock lock(mutex_);
        return findRecommendedFreeKeys(
            mergedEntries_, dev, toContextScope(scope), {}, options, maxCount);
    }();

    if (!outDxScanCodes || capacity == 0) {
        return static_cast<std::uint32_t>(keys.size());
    }

    const std::uint32_t count =
        static_cast<std::uint32_t>(std::min<std::size_t>(keys.size(), capacity));
    for (std::uint32_t i = 0; i < count; ++i) {
        outDxScanCodes[i] = keys[i];
    }
    return count;
}

void KeybindRegistry::rebuildMergedLocked() {
    std::vector<KeyBindingEntry> combined;
    combined.reserve(
        passiveEntries_.size() + controlMapEntries_.size() + classicMcmEntries_.size() +
        papyrusEntries_.size() + directApiEntries_.size());

    combined.insert(combined.end(), controlMapEntries_.begin(), controlMapEntries_.end());
    combined.insert(combined.end(), passiveEntries_.begin(), passiveEntries_.end());
    combined.insert(combined.end(), classicMcmEntries_.begin(), classicMcmEntries_.end());
    for (const auto& [k, entry] : papyrusEntries_) {
        (void)k;
        combined.push_back(entry);
    }
    for (const auto& [k, entry] : directApiEntries_) {
        (void)k;
        combined.push_back(entry);
    }

    mergedEntries_ = deduplicateBindings(combined);
    generation_.fetch_add(1, std::memory_order_release);
}

}  // namespace keybind::runtime
