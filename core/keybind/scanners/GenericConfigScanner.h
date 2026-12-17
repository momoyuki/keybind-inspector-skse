#pragma once

#include "keybind/scanners/ScannerCommon.h"

#include <cstddef>
#include <string>
#include <unordered_set>

namespace keybind::scanners {

struct GenericScannerOptions {
    std::unordered_set<std::string> claimedPaths;
    std::unordered_set<std::string> extraBlockedFiles;
    std::unordered_set<std::string> extraBlockedDirs;
    std::size_t maxDepth{6};
};

[[nodiscard]] PassiveScanResult scanGenericConfigs(
    const PassiveScanEnvironment& env,
    const GenericScannerOptions& options = {});

}  // namespace keybind::scanners
