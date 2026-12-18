#pragma once

#include "keybind/KeybindModels.h"

#include <vector>

namespace kbi::runtime {

[[nodiscard]] std::vector<keybind::KeyBindingEntry> scanControlMap();

}  // namespace kbi::runtime
