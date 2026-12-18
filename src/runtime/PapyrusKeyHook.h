#pragma once

#include "keybind/runtime/KeybindRegistry.h"

namespace kbi::runtime {

class PapyrusKeyHook {
public:
    static std::size_t install(keybind::runtime::KeybindRegistry& registry);
};

}  // namespace kbi::runtime
