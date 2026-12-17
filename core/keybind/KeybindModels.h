#pragma once

#include "KeybindInspectorAPI.h"

#include <compare>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace keybind {

enum class InputDevice : std::uint8_t {
    Keyboard = static_cast<std::uint8_t>(api::Device::Keyboard),
    Mouse = static_cast<std::uint8_t>(api::Device::Mouse),
    Gamepad = static_cast<std::uint8_t>(api::Device::Gamepad),
};

namespace ModifierFlags {
inline constexpr std::uint8_t None = api::ModifierBits::None;
inline constexpr std::uint8_t Shift = api::ModifierBits::Shift;
inline constexpr std::uint8_t Ctrl = api::ModifierBits::Ctrl;
inline constexpr std::uint8_t Alt = api::ModifierBits::Alt;
inline constexpr std::uint8_t Mask = Shift | Ctrl | Alt;
}  // namespace ModifierFlags

enum class KeySourceType : std::uint8_t {
    VanillaControl = static_cast<std::uint8_t>(api::SourceType::VanillaControl),
    McmHelper = static_cast<std::uint8_t>(api::SourceType::McmHelper),
    SkyUiMcm = static_cast<std::uint8_t>(api::SourceType::SkyUiMcm),
    PapyrusRegisterKey = static_cast<std::uint8_t>(api::SourceType::PapyrusRegisterKey),
    SkseMenuFramework = static_cast<std::uint8_t>(api::SourceType::SkseMenuFramework),
    SksePluginKnown = static_cast<std::uint8_t>(api::SourceType::SksePluginKnown),
    SksePluginHeuristic = static_cast<std::uint8_t>(api::SourceType::SksePluginHeuristic),
    DirectApi = static_cast<std::uint8_t>(api::SourceType::DirectApi),
};

enum class ConfidenceLevel : std::uint8_t {
    Exact = static_cast<std::uint8_t>(api::Confidence::Exact),
    High = static_cast<std::uint8_t>(api::Confidence::High),
    Heuristic = static_cast<std::uint8_t>(api::Confidence::Heuristic),
};

enum class InputContextScope : std::uint8_t {
    Gameplay = static_cast<std::uint8_t>(api::ContextScope::Gameplay),
    MenuOnly = static_cast<std::uint8_t>(api::ContextScope::MenuOnly),
    Global = static_cast<std::uint8_t>(api::ContextScope::Global),
};

enum class ConflictSeverity : std::uint8_t {
    None = static_cast<std::uint8_t>(api::ConflictSeverity::None),
    SameModOrIgnored = static_cast<std::uint8_t>(api::ConflictSeverity::SameModOrIgnored),
    Possible = static_cast<std::uint8_t>(api::ConflictSeverity::Possible),
    VanillaOverlap = static_cast<std::uint8_t>(api::ConflictSeverity::VanillaOverlap),
    Critical = static_cast<std::uint8_t>(api::ConflictSeverity::Critical),
};

struct KeyCombo {
    InputDevice device{InputDevice::Keyboard};
    std::uint32_t dxScanCode{0};
    std::uint8_t modifiers{ModifierFlags::None};

    [[nodiscard]] constexpr bool isBound() const noexcept {
        return dxScanCode != 0;
    }

    [[nodiscard]] constexpr KeyCombo normalized() const noexcept {
        return KeyCombo{
            .device = device,
            .dxScanCode = dxScanCode,
            .modifiers = static_cast<std::uint8_t>(modifiers & ModifierFlags::Mask),
        };
    }

    auto operator<=>(const KeyCombo&) const = default;
};

struct KeyBindingEntry {
    std::string id;
    std::string modName;
    std::string actionName;
    KeyCombo key{};
    KeySourceType source{KeySourceType::SksePluginHeuristic};
    ConfidenceLevel confidence{ConfidenceLevel::Heuristic};
    InputContextScope scope{InputContextScope::Gameplay};
    std::string configPath;
    std::string configKey;
    bool disabled{false};
};

struct ConflictFinding {
    ConflictSeverity severity{ConflictSeverity::None};
    std::string reason;
    KeyBindingEntry entry;
};

struct ConflictGroup {
    KeyCombo key{};
    ConflictSeverity highestSeverity{ConflictSeverity::None};
    std::vector<KeyBindingEntry> entries;
    std::vector<std::string> reasons;
};

struct AnalyzerOptions {
    bool includeVanilla{true};
    bool includeHeuristic{true};
    bool includeMenuOnly{false};
    bool treatPlainVsComboAsConflict{true};
    std::unordered_set<std::string> ignoredBindingIds;
    std::unordered_set<std::string> ignoredMods;
    std::unordered_set<std::uint32_t> ignoredScanCodes;
};

}  // namespace keybind
