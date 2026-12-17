#include "keybind/scanners/GenericConfigScanner.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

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

#define CHECK_EQ(lhs, rhs)                                                           \
    do {                                                                             \
        const auto& lval = (lhs);                                                    \
        const auto& rval = (rhs);                                                    \
        if (!(lval == rval)) {                                                       \
            std::cerr << __FILE__ << ":" << __LINE__ << " CHECK_EQ failed: " #lhs    \
                      << " != " #rhs << "\n";                                        \
            ++g_failures;                                                            \
        }                                                                            \
    } while (false)

class TempFixtureDir {
public:
    explicit TempFixtureDir(std::string_view prefix) {
        const auto stamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        root_ = std::filesystem::temp_directory_path() /
                (std::string(prefix) + "_" + std::to_string(stamp));
        std::filesystem::create_directories(root_);
    }

    ~TempFixtureDir() {
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return root_;
    }

    void write(std::string_view relPath, std::string_view content) const {
        const auto full = root_ / relPath;
        std::filesystem::create_directories(full.parent_path());
        std::ofstream out(full, std::ios::binary);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    }

private:
    std::filesystem::path root_;
};

[[nodiscard]] bool hasModEntry(
    const std::vector<keybind::KeyBindingEntry>& entries,
    std::string_view modName,
    std::uint32_t scanCode) {
    for (const auto& entry : entries) {
        if (entry.modName == modName && entry.key.dxScanCode == scanCode) {
            return true;
        }
    }
    return false;
}

void testAllFourFormatsAndGuards() {
    TempFixtureDir fx("kbi_generic");
    const auto dataDir = fx.path() / "Data";

    // Active mod DLLs
    fx.write("Data/SKSE/Plugins/AlphaIni.dll", "stub");
    fx.write("Data/SKSE/Plugins/BetaJson.dll", "stub");
    fx.write("Data/SKSE/Plugins/GammaToml.dll", "stub");
    fx.write("Data/SKSE/Plugins/DeltaYaml.dll", "stub");

    // 1. INI with valid key + negative/boolean false-positive guards
    fx.write(
        "Data/SKSE/Plugins/AlphaIni.ini",
        "[Controls]\n"
        "OpenHotkey = 65\n"
        "bEnableHotkey = 1\n"
        "EnableHotkey = 1\n"
        "KeyRepeatDelay = 30\n"
        "ApiKey = 66\n"
        "FormIdKey = 0x00012345\n"
        "ScaleFactor = 1.5\n");

    // 2. JSON with JSONC comments and nested object
    fx.write(
        "Data/SKSE/Plugins/BetaJson/config.json",
        R"json({
  // Nested hotkey config
  "controls": {
    "toggleKey": "F8",
    "enableHotkey": true,
    "keyFontSize": 14
  }
})json");

    // 3. TOML with table + inline table + hex
    fx.write(
        "Data/SKSE/Plugins/GammaToml.toml",
        "[input]\n"
        "menuKey = 0x43\n"
        "bindings = { quickKey = \"F10\", bUseKey = true }\n");

    // 4. YAML with nested indentation
    fx.write(
        "Data/SKSE/Plugins/DeltaYaml.yaml",
        "controls:\n"
        "  activationKey: \"F11\"\n"
        "  keyColor: 64\n");

    // 5. Blocked files & directories + orphaned ghost config + claimed file
    fx.write("Data/SKSE/Plugins/EngineFixes.toml", "[Patches]\nToggleKey = 63\n");
    fx.write("Data/SKSE/Plugins/translations/AlphaIni_en.json", R"({"toggleKey": 63})");
    fx.write("Data/SKSE/Plugins/GhostOrphan.ini", "[Controls]\nToggleKey = 63\n");
    fx.write("Data/SKSE/Plugins/ClaimedByProfile.ini", "[Controls]\nToggleKey = 63\n");

    keybind::scanners::PassiveScanEnvironment env;
    env.dataDir = dataDir;

    keybind::scanners::GenericScannerOptions options;
    options.claimedPaths.insert("skse/plugins/claimedbyprofile.ini");

    const auto res = keybind::scanners::scanGenericConfigs(env, options);

    CHECK_EQ(res.entries.size(), std::size_t{5});
    CHECK_TRUE(hasModEntry(res.entries, "AlphaIni", 65u));     // F7
    CHECK_TRUE(hasModEntry(res.entries, "BetaJson", 0x42u));   // F8
    CHECK_TRUE(hasModEntry(res.entries, "GammaToml", 0x43u));  // F9
    CHECK_TRUE(hasModEntry(res.entries, "GammaToml", 0x44u));  // F10
    CHECK_TRUE(hasModEntry(res.entries, "DeltaYaml", 0x57u));  // F11

    // GhostOrphan, EngineFixes, translations, claimed file must not appear
    for (const auto& entry : res.entries) {
        CHECK_TRUE(entry.source == keybind::KeySourceType::SksePluginHeuristic);
        CHECK_TRUE(entry.confidence == keybind::ConfidenceLevel::Heuristic);
        CHECK_TRUE(entry.modName != "GhostOrphan");
        CHECK_TRUE(entry.modName != "EngineFixes");
        CHECK_TRUE(entry.modName != "ClaimedByProfile");
        CHECK_TRUE(entry.key.dxScanCode != 0x01u);  // EnableHotkey=1 must not become ESCAPE
    }

    // Disabling active mod filter allows GhostOrphan.ini to be scanned
    env.enforceActiveModFilter = false;
    const auto unfilteredRes = keybind::scanners::scanGenericConfigs(env, options);
    CHECK_TRUE(hasModEntry(unfilteredRes.entries, "GhostOrphan", 63u));
}

}  // namespace

int main() {
    testAllFourFormatsAndGuards();

    if (g_failures != 0) {
        std::cerr << "GenericConfigScannerTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
