#include "keybind/scanners/GenericConfigScanner.h"
#include "keybind/scanners/ScannerCommon.h"

#include <chrono>
#include <cstdlib>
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
        const auto full = root_ / keybind::scanners::pathFromUtf8(relPath);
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

void testUnicodePathsAndDisplayNormalization() {
    TempFixtureDir fx("kbi_unicode");
    const std::string dataPrefix = "[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Root/Data";
    const auto dataDir = fx.path() / keybind::scanners::pathFromUtf8(dataPrefix);

    fx.write(dataPrefix + "/SKSE/Plugins/[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Lotus/LotusPoser.json",
             R"({"controls": {"poseKey": "F7"}})");
    fx.write(dataPrefix + "/SKSE/Plugins/\xEB\xA7\x90\xED\x92\x8D\xEC\x84\xA0\xEB\xAA\xA8\xEB\x93\x9C" "2/EquipBubbles.json",
             R"({"openKey": 66})");
    fx.write(dataPrefix + "/SKSE/Plugins/\xE0\xB8\x97\xE0\xB8\x94\xE0\xB8\xAA\xE0\xB8\xAD\xE0\xB8\x9A/config.ini",
             "[Controls]\nToggleKey = 67\n");

    keybind::scanners::PassiveScanEnvironment env;
    env.dataDir = dataDir;
    env.enforceActiveModFilter = false;

    const auto res = keybind::scanners::scanGenericConfigs(env);
    CHECK_EQ(res.entries.size(), std::size_t{3});
    CHECK_TRUE(hasModEntry(res.entries, "[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Lotus", 65u));
    CHECK_TRUE(hasModEntry(res.entries, "\xEB\xA7\x90\xED\x92\x8D\xEC\x84\xA0\xEB\xAA\xA8\xEB\x93\x9C" "2", 66u));
    CHECK_TRUE(hasModEntry(res.entries, "\xE0\xB8\x97\xE0\xB8\x94\xE0\xB8\xAA\xE0\xB8\xAD\xE0\xB8\x9A", 67u));

    const auto display = keybind::scanners::normalizePathForDisplay(
        dataDir / keybind::scanners::pathFromUtf8(
                      "SKSE/Plugins/[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Lotus/LotusPoser.json"),
        dataDir);
    CHECK_EQ(
        display,
        std::string("SKSE/Plugins/[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Lotus/LotusPoser.json"));

#ifdef _WIN32
    const auto upperPath = keybind::scanners::pathFromUtf8(
        "C:/Games/Skyrim/Data/SKSE/Plugins/[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Lotus/LotusPoser.json");
    const auto lowerBase = std::filesystem::path("c:/games/skyrim/data");
    CHECK_EQ(
        keybind::scanners::normalizePathForDisplay(upperPath, lowerBase),
        std::string("SKSE/Plugins/[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Lotus/LotusPoser.json"));
#endif
}

void testLexicalRelativeDoesNotEscapeJunction() {
    TempFixtureDir fx("kbi_junction");
    const auto dataDir = fx.path() / "Data";
    const auto pluginsDir = dataDir / "SKSE" / "Plugins";
    std::filesystem::create_directories(pluginsDir);

    fx.write("Data/SKSE/Plugins/LotusMod.dll", "stub");
    const std::string targetRel =
        "Mods/[\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA] Lotus Poser SE";
    fx.write(targetRel + "/LotusPoser.json", R"({"toggleKey": "F8"})");

    const auto linkPath = pluginsDir / "LotusMod";
    const auto targetPath = fx.path() / keybind::scanners::pathFromUtf8(targetRel);

#ifdef _WIN32
    const std::wstring cmd =
        L"cmd /c mklink /J \"" + linkPath.wstring() + L"\" \"" + targetPath.wstring() + L"\" >nul 2>nul";
    const int mkRes = _wsystem(cmd.c_str());
    CHECK_EQ(mkRes, 0);
    if (mkRes == 0) {
        keybind::scanners::PassiveScanEnvironment env;
        env.dataDir = dataDir;
        env.enforceActiveModFilter = true;

        const auto res = keybind::scanners::scanGenericConfigs(env);
        CHECK_EQ(res.entries.size(), std::size_t{1});
        CHECK_TRUE(hasModEntry(res.entries, "LotusMod", 0x42u));
        if (!res.entries.empty()) {
            CHECK_EQ(res.entries.front().configPath, std::string("SKSE/Plugins/LotusMod/LotusPoser.json"));
        }

        std::error_code rmEc;
        std::filesystem::remove(linkPath, rmEc);
    }
#else
    std::error_code symEc;
    std::filesystem::create_directory_symlink(targetPath, linkPath, symEc);
    if (!symEc) {
        keybind::scanners::PassiveScanEnvironment env;
        env.dataDir = dataDir;
        env.enforceActiveModFilter = true;

        const auto res = keybind::scanners::scanGenericConfigs(env);
        CHECK_EQ(res.entries.size(), std::size_t{1});
        CHECK_TRUE(hasModEntry(res.entries, "LotusMod", 0x42u));
        if (!res.entries.empty()) {
            CHECK_EQ(res.entries.front().configPath, std::string("SKSE/Plugins/LotusMod/LotusPoser.json"));
        }

        std::error_code rmEc;
        std::filesystem::remove(linkPath, rmEc);
    }
#endif
}

}  // namespace

int main() {
    testAllFourFormatsAndGuards();
    testUnicodePathsAndDisplayNormalization();
    testLexicalRelativeDoesNotEscapeJunction();

    if (g_failures != 0) {
        std::cerr << "GenericConfigScannerTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
