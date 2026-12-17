#include "keybind/ConflictAnalyzer.h"
#include "keybind/scanners/PassiveScanCoordinator.h"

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

void testEndToEndScanAndConflictAnalysis() {
    TempFixtureDir fx("kbi_coord");
    const std::filesystem::path repoProfilesPath =
        std::filesystem::path(KEYBIND_INSPECTOR_SOURCE_DIR) / "resources" /
        "known_mod_profiles.json";

    // SMF on F4
    fx.write("Data/SKSE/Plugins/SKSEMenuFramework.ini", "[General]\nToggleKey = 62\n");

    // Known profile: SlaveTats UI bound to F5 (0x3F / 63)
    fx.write("Data/SKSE/Plugins/SlaveTatsUI.dll", "stub");
    fx.write("Data/SKSE/Plugins/SlaveTatsUI.json", R"({"hotkey": 63})");

    // MCM Helper mod also bound to F5 (63)
    fx.write(
        "Data/MCM/Config/ConflictMcm/config.json",
        R"json({
  "modName": "ConflictMcm",
  "displayName": "Conflict MCM",
  "content": [
    {
      "id": "iMenuKey:Main",
      "text": "Open Conflict MCM",
      "type": "keymap",
      "valueOptions": { "defaultValue": 63, "sourceType": "ModSettingInt" }
    }
  ]
})json");

    // Generic heuristic mod on F7 (65)
    fx.write("Data/SKSE/Plugins/CustomPlugin.dll", "stub");
    fx.write("Data/SKSE/Plugins/CustomPlugin.ini", "[Hotkeys]\nToggleKey = 65\n");

    keybind::scanners::PassiveScanEnvironment env;
    env.dataDir = fx.path() / "Data";
    env.gameRootDir = fx.path();
    env.profilesJsonPath = repoProfilesPath;

    const auto scanResult = keybind::scanners::runPassiveScan(env);

    // Ensure SMF and SlaveTatsUI were NOT duplicated as heuristic entries
    std::size_t stuiCount = 0;
    std::size_t smfCount = 0;
    for (const auto& entry : scanResult.entries) {
        if (entry.modName == "SlaveTats UI") {
            ++stuiCount;
            CHECK_TRUE(entry.source == keybind::KeySourceType::SksePluginKnown);
        }
        if (entry.modName == "SKSE Menu Framework") {
            ++smfCount;
            CHECK_TRUE(entry.source == keybind::KeySourceType::SkseMenuFramework);
        }
    }
    CHECK_EQ(stuiCount, std::size_t{1});
    CHECK_EQ(smfCount, std::size_t{1});

    // Add Vanilla QuickSave on F5 (0x3F) and analyze conflicts
    auto allEntries = scanResult.entries;
    allEntries.push_back(keybind::KeyBindingEntry{
        .id = "vanilla:QuickSave",
        .modName = "Skyrim",
        .actionName = "QuickSave",
        .key = keybind::KeyCombo{keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
        .source = keybind::KeySourceType::VanillaControl,
        .confidence = keybind::ConfidenceLevel::Exact,
        .scope = keybind::InputContextScope::Gameplay,
    });

    const auto groups = keybind::analyzeAllConflicts(allEntries);
    CHECK_EQ(groups.size(), std::size_t{1});
    if (!groups.empty()) {
        CHECK_EQ(groups.front().key.dxScanCode, 0x3Fu);
        CHECK_TRUE(groups.front().highestSeverity == keybind::ConflictSeverity::Critical);
    }

    // Querying F5 while excluding SlaveTats UI finds Conflict MCM + Vanilla QuickSave, not itself
    const auto f5Findings = keybind::queryConflictsForKey(
        allEntries,
        keybind::KeyCombo{keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
        keybind::InputContextScope::Gameplay,
        "SlaveTats UI");
    CHECK_EQ(f5Findings.size(), std::size_t{2});
    for (const auto& finding : f5Findings) {
        CHECK_TRUE(finding.entry.modName != "SlaveTats UI");
    }

    // Querying F12 (unused) returns no conflicts
    const auto f12Findings = keybind::queryConflictsForKey(
        allEntries,
        keybind::KeyCombo{keybind::InputDevice::Keyboard, 0x58u, keybind::ModifierFlags::None},
        keybind::InputContextScope::Gameplay,
        "SlaveTats UI");
    CHECK_TRUE(f12Findings.empty());
}

}  // namespace

int main() {
    testEndToEndScanAndConflictAnalysis();

    if (g_failures != 0) {
        std::cerr << "PassiveScanCoordinatorTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
