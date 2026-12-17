#pragma once

#include "keybind/scanners/ScannerCommon.h"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace keybind::scanners {

struct ModProfileBindingSpec {
    std::string actionName;
    std::string section;
    std::string keyPath;
    std::string modifierSection;
    std::string modifierKeyPath;
    KeyEncoding encoding{KeyEncoding::Auto};
    InputContextScope scope{InputContextScope::Gameplay};
};

struct ModProfile {
    std::string id;
    std::string modName;
    std::string root{"data"};      // "data" or "game"
    std::string format{"ini"};     // "ini" or "json"
    std::vector<std::string> configPaths;
    std::vector<std::string> activeMarkers;
    std::vector<ModProfileBindingSpec> bindings;
};

[[nodiscard]] bool loadKnownModProfilesFromJson(
    std::string_view jsonText,
    std::vector<ModProfile>& outProfiles,
    std::string* outError = nullptr);

[[nodiscard]] bool loadKnownModProfilesFromFile(
    const std::filesystem::path& path,
    std::vector<ModProfile>& outProfiles,
    std::string* outError = nullptr);

[[nodiscard]] PassiveScanResult scanKnownModProfiles(
    const PassiveScanEnvironment& env,
    std::span<const ModProfile> profiles,
    std::unordered_set<std::string>* outClaimedPaths = nullptr);

[[nodiscard]] PassiveScanResult scanKnownModProfiles(
    const PassiveScanEnvironment& env,
    std::unordered_set<std::string>* outClaimedPaths = nullptr);

}  // namespace keybind::scanners
