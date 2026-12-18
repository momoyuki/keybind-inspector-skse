#pragma once

#include "KeybindInspectorAPI.h"
#include "keybind/runtime/KeybindRegistry.h"

namespace SKSE {
class MessagingInterface;
}

namespace kbi::api {

class MessagingApiServer {
public:
    static void bindRegistry(keybind::runtime::KeybindRegistry* registry) noexcept;
    [[nodiscard]] static keybind::api::InterfaceV1* interfaceV1() noexcept;
    static bool handleMessage(const char* sender, std::uint32_t type, void* data, std::uint32_t dataLen);
};

}  // namespace kbi::api
