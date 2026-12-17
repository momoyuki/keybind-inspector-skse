#pragma once

#include "keybind/scanners/ScannerCommon.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace keybind::scanners {

using McmHelperGlobalResolver =
    std::function<std::optional<std::uint32_t>(std::string_view sourceForm)>;

[[nodiscard]] PassiveScanResult scanMcmHelper(
    const PassiveScanEnvironment& env,
    const McmHelperGlobalResolver& globalResolver = {});

}  // namespace keybind::scanners
