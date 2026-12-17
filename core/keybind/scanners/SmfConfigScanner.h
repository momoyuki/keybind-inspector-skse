#pragma once

#include "keybind/scanners/ScannerCommon.h"

#include <string>
#include <unordered_set>

namespace keybind::scanners {

[[nodiscard]] PassiveScanResult scanSmfConfig(
    const PassiveScanEnvironment& env,
    std::unordered_set<std::string>* outClaimedPaths = nullptr);

}  // namespace keybind::scanners
