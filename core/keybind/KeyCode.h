#pragma once

#include "keybind/KeybindModels.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace keybind {

struct KeyDescriptor {
    std::uint32_t dxScanCode{0};
    std::uint32_t win32Vk{0};
    InputDevice device{InputDevice::Keyboard};
    std::string_view canonicalName;
    std::string_view shortLabel;
    bool isModifier{false};
    bool isReservedSystem{false};
};

struct KeyboardKeyLayout {
    std::uint8_t row{0};
    float col{0.0F};
    float widthUnits{1.0F};
    std::uint32_t dxScanCode{0};
    std::string_view label;
};

[[nodiscard]] std::span<const KeyDescriptor> allKeyDescriptors() noexcept;
[[nodiscard]] std::span<const KeyboardKeyLayout> keyboardLayoutRows() noexcept;

[[nodiscard]] std::optional<KeyDescriptor> findByDxScanCode(std::uint32_t dxScanCode) noexcept;
[[nodiscard]] std::optional<std::uint32_t> dxScanCodeFromWin32Vk(std::uint32_t win32Vk) noexcept;
[[nodiscard]] std::optional<std::uint32_t> win32VkFromDxScanCode(std::uint32_t dxScanCode) noexcept;

[[nodiscard]] InputDevice deviceFromDxScanCode(std::uint32_t dxScanCode) noexcept;
[[nodiscard]] bool isModifierScanCode(std::uint32_t dxScanCode) noexcept;
[[nodiscard]] bool isReservedSystemKey(std::uint32_t dxScanCode) noexcept;

[[nodiscard]] std::optional<std::uint32_t> parseKeyName(std::string_view text) noexcept;
[[nodiscard]] std::string formatKeyCombo(KeyCombo combo);
[[nodiscard]] std::optional<KeyCombo> parseKeyCombo(std::string_view text) noexcept;

}  // namespace keybind
