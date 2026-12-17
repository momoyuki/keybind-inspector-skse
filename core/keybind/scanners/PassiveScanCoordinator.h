#pragma once

#include "keybind/scanners/McmHelperScanner.h"
#include "keybind/scanners/ScannerCommon.h"

#include <string>
#include <unordered_set>

namespace keybind::scanners {

struct PassiveScanOptions {
    bool scanMcmHelper{true};
    bool scanSkseMenuFramework{true};
    bool scanKnownModProfiles{true};
    bool scanGenericConfigs{true};
    bool deduplicate{true};
    McmHelperGlobalResolver mcmGlobalResolver;
    std::unordered_set<std::string> extraClaimedPaths;
};

[[nodiscard]] PassiveScanResult runPassiveScan(
    const PassiveScanEnvironment& env,
    const PassiveScanOptions& options = {});

}  // namespace keybind::scanners
