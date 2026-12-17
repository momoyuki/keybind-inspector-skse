#include "keybind/scanners/PassiveScanCoordinator.h"

#include "keybind/ConflictAnalyzer.h"
#include "keybind/scanners/GenericConfigScanner.h"
#include "keybind/scanners/KnownModProfileScanner.h"
#include "keybind/scanners/SmfConfigScanner.h"

#include <algorithm>
#include <tuple>
#include <unordered_set>

namespace keybind::scanners {

PassiveScanResult runPassiveScan(
    const PassiveScanEnvironment& env,
    const PassiveScanOptions& options) {
    PassiveScanResult combined;
    std::unordered_set<std::string> claimedPaths = options.extraClaimedPaths;

    if (options.scanMcmHelper) {
        appendScanResult(combined, scanMcmHelper(env, options.mcmGlobalResolver));
    }
    if (options.scanSkseMenuFramework) {
        appendScanResult(combined, scanSmfConfig(env, &claimedPaths));
    }
    if (options.scanKnownModProfiles) {
        appendScanResult(combined, scanKnownModProfiles(env, &claimedPaths));
    }
    if (options.scanGenericConfigs) {
        GenericScannerOptions genericOptions;
        genericOptions.claimedPaths = std::move(claimedPaths);
        appendScanResult(combined, scanGenericConfigs(env, genericOptions));
    }

    if (options.deduplicate) {
        combined.entries = deduplicateBindings(combined.entries);
    }

    std::sort(
        combined.entries.begin(),
        combined.entries.end(),
        [](const KeyBindingEntry& a, const KeyBindingEntry& b) {
            return std::tie(a.modName, a.actionName, a.key.dxScanCode, a.id) <
                   std::tie(b.modName, b.actionName, b.key.dxScanCode, b.id);
        });

    return combined;
}

}  // namespace keybind::scanners
