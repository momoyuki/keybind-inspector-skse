#include "pch.h"

#include "runtime/ControlMapScanner.h"

#include "keybind/KeyCode.h"
#include "keybind/scanners/ScannerCommon.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kbi::runtime {
namespace {

struct ContextDescriptor {
    std::uint32_t index{0};
    const char* name{""};
    keybind::InputContextScope scope{keybind::InputContextScope::Gameplay};
};

[[nodiscard]] std::vector<ContextDescriptor> buildContextList() {
    const auto runtimeVer = REL::Module::get().version();
    const bool hasMarketplace =
        !REL::Module::IsVR() && runtimeVer >= SKSE::RUNTIME_SSE_1_6_1130;

    std::vector<ContextDescriptor> list{
        {0, "Gameplay", keybind::InputContextScope::Gameplay},
        {1, "Menu Mode", keybind::InputContextScope::MenuOnly},
        {2, "Console", keybind::InputContextScope::MenuOnly},
        {3, "Item Menu", keybind::InputContextScope::MenuOnly},
        {4, "Inventory", keybind::InputContextScope::MenuOnly},
        {6, "Favorites", keybind::InputContextScope::MenuOnly},
        {7, "Map", keybind::InputContextScope::MenuOnly},
        {8, "Stats", keybind::InputContextScope::MenuOnly},
        {9, "Cursor", keybind::InputContextScope::MenuOnly},
        {10, "Book", keybind::InputContextScope::MenuOnly},
        {12, "Journal", keybind::InputContextScope::MenuOnly},
        {13, "TFC Mode", keybind::InputContextScope::Gameplay},
        {15, "Lockpicking", keybind::InputContextScope::MenuOnly},
    };

    if (hasMarketplace) {
        list.push_back({16, "Marketplace", keybind::InputContextScope::MenuOnly});
        list.push_back({17, "Favor", keybind::InputContextScope::Gameplay});
    } else {
        list.push_back({16, "Favor", keybind::InputContextScope::Gameplay});
    }
    return list;
}

[[nodiscard]] std::optional<std::uint32_t> mapGamepadButtonToScanCode(
    std::uint16_t rawInputKey) noexcept {
    // Skyrim ControlMap stores XInput button masks or trigger pseudo-codes (9/10).
    switch (rawInputKey) {
    case 0x0001:
        return 266u;  // GP_DPAD_UP
    case 0x0002:
        return 267u;  // GP_DPAD_DOWN
    case 0x0004:
        return 268u;  // GP_DPAD_LEFT
    case 0x0008:
        return 269u;  // GP_DPAD_RIGHT
    case 0x0010:
        return 270u;  // GP_START
    case 0x0020:
        return 271u;  // GP_BACK
    case 0x0040:
        return 272u;  // GP_LTHUMB
    case 0x0080:
        return 273u;  // GP_RTHUMB
    case 0x0100:
        return 274u;  // GP_LB
    case 0x0200:
        return 275u;  // GP_RB
    case 0x1000:
        return 276u;  // GP_A
    case 0x2000:
        return 277u;  // GP_B
    case 0x4000:
        return 278u;  // GP_X
    case 0x8000:
        return 279u;  // GP_Y
    case 0x0009:
        return 280u;  // GP_LT
    case 0x000A:
        return 281u;  // GP_RT
    default:
        if (rawInputKey >= 266u && rawInputKey <= 281u) {
            return static_cast<std::uint32_t>(rawInputKey);
        }
        return std::nullopt;
    }
}

[[nodiscard]] std::optional<keybind::KeyCombo> translateControlMapping(
    std::size_t deviceIndex,
    const RE::ControlMap::UserEventMapping& mapping) noexcept {
    if (mapping.inputKey == RE::ControlMap::kInvalid || mapping.inputKey == 0xFFFFu) {
        return std::nullopt;
    }

    std::uint8_t modifiers = keybind::ModifierFlags::None;
    if (mapping.modifier != RE::ControlMap::kInvalid && mapping.modifier != 0xFFFFu) {
        modifiers = keybind::scanners::modifierFlagFromScanCode(mapping.modifier);
    }

    if (deviceIndex == static_cast<std::size_t>(RE::INPUT_DEVICES::kKeyboard)) {
        if (mapping.inputKey == 0 || mapping.inputKey >= 256u) {
            return std::nullopt;
        }
        return keybind::KeyCombo{
            .device = keybind::InputDevice::Keyboard,
            .dxScanCode = mapping.inputKey,
            .modifiers = modifiers,
        };
    }

    if (deviceIndex == static_cast<std::size_t>(RE::INPUT_DEVICES::kMouse)) {
        const std::uint32_t scanCode = 256u + mapping.inputKey;
        if (scanCode > 265u) {
            return std::nullopt;
        }
        return keybind::KeyCombo{
            .device = keybind::InputDevice::Mouse,
            .dxScanCode = scanCode,
            .modifiers = modifiers,
        };
    }

    if (deviceIndex == static_cast<std::size_t>(RE::INPUT_DEVICES::kGamepad)) {
        const auto scanCode = mapGamepadButtonToScanCode(mapping.inputKey);
        if (!scanCode) {
            return std::nullopt;
        }
        return keybind::KeyCombo{
            .device = keybind::InputDevice::Gamepad,
            .dxScanCode = *scanCode,
            .modifiers = keybind::ModifierFlags::None,
        };
    }

    return std::nullopt;
}

}  // namespace

std::vector<keybind::KeyBindingEntry> scanControlMap() {
    std::vector<keybind::KeyBindingEntry> entries;
    auto* controlMap = RE::ControlMap::GetSingleton();
    if (!controlMap) {
        return entries;
    }

    const auto contexts = buildContextList();
    for (const auto& ctx : contexts) {
        const auto* inputCtx = controlMap->controlMap[ctx.index];
        if (!inputCtx) {
            continue;
        }

        const auto deviceMappings = inputCtx->GetDeviceMappings();
        for (std::size_t devIdx = 0; devIdx < deviceMappings.size() && devIdx < 3; ++devIdx) {
            const auto& mappings = deviceMappings[devIdx];
            for (const auto& mapping : mappings) {
                if (mapping.eventID.empty()) {
                    continue;
                }
                const auto combo = translateControlMapping(devIdx, mapping);
                if (!combo || !combo->isBound()) {
                    continue;
                }

                const std::string eventName(mapping.eventID.c_str());
                entries.push_back(keybind::KeyBindingEntry{
                    .id = "vanilla:" + std::to_string(ctx.index) + ":" + std::to_string(devIdx) +
                          ":" + eventName,
                    .modName = "Skyrim",
                    .actionName = eventName,
                    .key = *combo,
                    .source = keybind::KeySourceType::VanillaControl,
                    .confidence = keybind::ConfidenceLevel::Exact,
                    .scope = ctx.scope,
                    .configPath = std::string("ControlMap (") + ctx.name + ")",
                    .configKey = eventName,
                    .disabled = false,
                });
            }
        }
    }

    return entries;
}

}  // namespace kbi::runtime
