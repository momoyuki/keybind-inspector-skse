#include "KeybindInspectorAPI.h"
#include "keybind/KeybindModels.h"

#include <cstring>
#include <iostream>
#include <type_traits>

namespace {

int g_failures = 0;

#define CHECK_TRUE(expr)                                                               \
    do {                                                                               \
        if (!(expr)) {                                                                 \
            std::cerr << __FILE__ << ":" << __LINE__ << " CHECK_TRUE failed: " #expr \
                      << "\n";                                                         \
            ++g_failures;                                                              \
        }                                                                              \
    } while (false)

static_assert(sizeof(keybind::api::KeySpec) == 8);
static_assert(sizeof(keybind::api::ConflictRecord) == 496);
static_assert(std::is_trivially_copyable_v<keybind::api::KeySpec>);
static_assert(std::is_trivially_copyable_v<keybind::api::ConflictRecord>);
static_assert(std::is_trivially_copyable_v<keybind::api::RegisterBindingRequest>);
static_assert(std::is_trivially_copyable_v<keybind::api::InterfaceV1>);
static_assert(std::is_trivially_copyable_v<keybind::api::InterfaceExchange>);

// Ensure C++ domain enums remain 1:1 with the C ABI enums in KeybindInspectorAPI.h
static_assert(static_cast<std::uint8_t>(keybind::InputDevice::Keyboard) ==
              static_cast<std::uint8_t>(keybind::api::Device::Keyboard));
static_assert(static_cast<std::uint8_t>(keybind::InputDevice::Mouse) ==
              static_cast<std::uint8_t>(keybind::api::Device::Mouse));
static_assert(static_cast<std::uint8_t>(keybind::InputDevice::Gamepad) ==
              static_cast<std::uint8_t>(keybind::api::Device::Gamepad));

static_assert(static_cast<std::uint8_t>(keybind::ConflictSeverity::None) ==
              static_cast<std::uint8_t>(keybind::api::ConflictSeverity::None));
static_assert(static_cast<std::uint8_t>(keybind::ConflictSeverity::SameModOrIgnored) ==
              static_cast<std::uint8_t>(keybind::api::ConflictSeverity::SameModOrIgnored));
static_assert(static_cast<std::uint8_t>(keybind::ConflictSeverity::Possible) ==
              static_cast<std::uint8_t>(keybind::api::ConflictSeverity::Possible));
static_assert(static_cast<std::uint8_t>(keybind::ConflictSeverity::VanillaOverlap) ==
              static_cast<std::uint8_t>(keybind::api::ConflictSeverity::VanillaOverlap));
static_assert(static_cast<std::uint8_t>(keybind::ConflictSeverity::Critical) ==
              static_cast<std::uint8_t>(keybind::api::ConflictSeverity::Critical));

}  // namespace

int main() {
    CHECK_TRUE(std::strcmp(keybind::api::kPluginName, "KeybindInspector") == 0);
    CHECK_TRUE(keybind::api::kInterfaceVersion1 == 1u);
    CHECK_TRUE(keybind::api::kMessageRequestInterface == 0x4B424931u);

    keybind::api::InterfaceV1 iface{};
    CHECK_TRUE(iface.version == keybind::api::kInterfaceVersion1);
    CHECK_TRUE(iface.structSize == sizeof(keybind::api::InterfaceV1));

    keybind::api::InterfaceExchange exchange{};
    CHECK_TRUE(exchange.requestedVersion == keybind::api::kInterfaceVersion1);
    CHECK_TRUE(exchange.interfaceV1 == nullptr);

    if (g_failures != 0) {
        std::cerr << "ApiContractTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
