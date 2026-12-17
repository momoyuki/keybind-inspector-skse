#include "keybind/KeyCode.h"
#include "keybind/scanners/KnownModProfileScanner.h"
#include "keybind/scanners/SmfConfigScanner.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <unordered_set>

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

[[nodiscard]] const keybind::KeyBindingEntry* findBinding(
    const std::vector<keybind::KeyBindingEntry>& entries,
    std::string_view modName,
    std::string_view actionName) {
    for (const auto& entry : entries) {
        if (entry.modName == modName && entry.actionName == actionName) {
            return &entry;
        }
    }
    return nullptr;
}

void testSmfScanner() {
    TempFixtureDir fx("kbi_smf");
    fx.write(
        "Data/SKSE/Plugins/SKSEMenuFramework.ini",
        "[General]\n"
        "ToggleKey = 0x3E ; F4\n"
        "ToggleModifier = Shift\n"
        "GamepadToggleKey = 274\n"
        "bEnableGamepad = true\n"
        "FontSize = 18\n"
        "KeyRepeatDelay = 250\n");

    keybind::scanners::PassiveScanEnvironment env;
    env.dataDir = fx.path() / "Data";

    std::unordered_set<std::string> claimed;
    const auto res = keybind::scanners::scanSmfConfig(env, &claimed);

    CHECK_EQ(res.entries.size(), std::size_t{2});
    CHECK_TRUE(claimed.contains("skse/plugins/sksemenuframework.ini"));

    const auto* kb = findBinding(res.entries, "SKSE Menu Framework", "Toggle Menu (ToggleKey)");
    CHECK_TRUE(kb != nullptr);
    if (kb) {
        CHECK_EQ(kb->key.dxScanCode, 0x3Eu);
        CHECK_EQ(kb->key.modifiers, keybind::ModifierFlags::Shift);
        CHECK_TRUE(kb->scope == keybind::InputContextScope::Global);
        CHECK_TRUE(kb->source == keybind::KeySourceType::SkseMenuFramework);
    }

    const auto* gp = findBinding(res.entries, "SKSE Menu Framework", "Toggle Menu (Gamepad)");
    CHECK_TRUE(gp != nullptr);
    if (gp) {
        CHECK_EQ(gp->key.dxScanCode, 274u);
        CHECK_TRUE(gp->key.device == keybind::InputDevice::Gamepad);
    }
}

void testKnownProfilesResourceAndScans() {
    const std::filesystem::path repoProfilesPath =
        std::filesystem::path(KEYBIND_INSPECTOR_SOURCE_DIR) / "resources" /
        "known_mod_profiles.json";
    std::vector<keybind::scanners::ModProfile> profiles;
    std::string err;
    CHECK_TRUE(keybind::scanners::loadKnownModProfilesFromFile(repoProfilesPath, profiles, &err));
    CHECK_EQ(profiles.size(), std::size_t{9});

    TempFixtureDir fx("kbi_profiles");
    // Game-root ENB & ReShade
    fx.write(
        "enblocal.ini",
        "[INPUT]\n"
        "KeyCombination=16\n"
        "KeyEditor=13\n"
        "KeyShowFPS=106\n");
    fx.write(
        "ReShade.ini",
        "[INPUT]\n"
        "KeyOverlay=36,0,0,0\n"
        "KeyEffects=120,1,1,0\n");

    // Data-root configs for all 7 plugin profiles + active markers
    fx.write("Data/SKSE/Plugins/SlaveTatsUI.dll", "stub");
    fx.write("Data/SKSE/Plugins/SlaveTatsUI.json", R"({"hotkey": 65})");

    fx.write("Data/SKSE/Plugins/Wheeler.dll", "stub");
    fx.write("Data/SKSE/Plugins/Wheeler.ini", "[Controls]\nOpenKey = 66\n");

    fx.write("Data/SKSE/Plugins/ImmersiveEquipmentDisplays.dll", "stub");
    fx.write(
        "Data/SKSE/Plugins/ImmersiveEquipmentDisplays.ini",
        "[UI]\nOpenKey=23\nOpenModifierKey=42\n");

    fx.write("Data/SKSE/Plugins/SmoothCam.dll", "stub");
    fx.write("Data/SKSE/Plugins/SmoothCam.json", R"({"modToggleKey": 64})");

    fx.write("Data/SKSE/Plugins/QuickLootIE.dll", "stub");
    fx.write(
        "Data/SKSE/Plugins/QuickLootIE.json",
        R"({"controls": {"takeAllKey": 20}})");

    fx.write("Data/SKSE/Plugins/dMenu.dll", "stub");
    fx.write("Data/SKSE/Plugins/dMenu.ini", "[Controls]\nToggleKey = 207\n");

    // OutfitGallery config exists, but DLL is NOT active -> filtered out when active filter is on!
    fx.write("Data/SKSE/Plugins/OutfitGallery.json", R"({"hotkey": "F10"})");

    keybind::scanners::PassiveScanEnvironment env;
    env.dataDir = fx.path() / "Data";
    env.gameRootDir = fx.path();
    env.profilesJsonPath = repoProfilesPath;

    std::unordered_set<std::string> claimed;
    const auto res = keybind::scanners::scanKnownModProfiles(env, &claimed);
    CHECK_TRUE(res.diagnostics.warnings.empty());

    // ENB: KeyCombination=16 (VK_SHIFT) + KeyEditor=13 (VK_RETURN -> ENTER 0x1C)
    const auto* enbEditor = findBinding(res.entries, "ENB", "Toggle ENB GUI");
    CHECK_TRUE(enbEditor != nullptr);
    if (enbEditor) {
        CHECK_EQ(enbEditor->key.dxScanCode, 0x1Cu);
        CHECK_EQ(enbEditor->key.modifiers, keybind::ModifierFlags::Shift);
        CHECK_TRUE(enbEditor->scope == keybind::InputContextScope::Global);
    }

    // ENB: KeyShowFPS=106 (VK_MULTIPLY -> NUMPAD* 0x37) without KeyCombination
    const auto* enbFps = findBinding(res.entries, "ENB", "Toggle FPS Counter");
    CHECK_TRUE(enbFps != nullptr);
    if (enbFps) {
        CHECK_EQ(enbFps->key.dxScanCode, 0x37u);
        CHECK_EQ(enbFps->key.modifiers, keybind::ModifierFlags::None);
    }

    // ReShade: 36,0,0,0 -> HOME (0xC7), 120,1,1,0 -> Ctrl+Shift+F9 (0x43)
    const auto* rsOverlay = findBinding(res.entries, "ReShade", "Toggle ReShade Overlay");
    CHECK_TRUE(rsOverlay != nullptr);
    if (rsOverlay) {
        CHECK_EQ(rsOverlay->key.dxScanCode, 0xC7u);
        CHECK_EQ(rsOverlay->key.modifiers, keybind::ModifierFlags::None);
    }

    const auto* rsEffects = findBinding(res.entries, "ReShade", "Toggle Effects");
    CHECK_TRUE(rsEffects != nullptr);
    if (rsEffects) {
        CHECK_EQ(rsEffects->key.dxScanCode, 0x43u);
        CHECK_EQ(
            rsEffects->key.modifiers,
            static_cast<std::uint8_t>(keybind::ModifierFlags::Ctrl | keybind::ModifierFlags::Shift));
    }

    // SlaveTats UI
    const auto* stui = findBinding(res.entries, "SlaveTats UI", "Open SlaveTats UI");
    CHECK_TRUE(stui != nullptr);
    if (stui) {
        CHECK_EQ(stui->key.dxScanCode, 65u);  // F7
        CHECK_TRUE(claimed.contains("skse/plugins/slavetatsui.json"));
    }

    // IED: 23 (I) + 42 (LSHIFT)
    const auto* ied = findBinding(res.entries, "Immersive Equipment Displays", "Open IED Menu");
    CHECK_TRUE(ied != nullptr);
    if (ied) {
        CHECK_EQ(ied->key.dxScanCode, 23u);
        CHECK_EQ(ied->key.modifiers, keybind::ModifierFlags::Shift);
    }

    // Wheeler, SmoothCam, QuickLoot IE, dMenu
    CHECK_TRUE(findBinding(res.entries, "Wheeler", "Open Wheel") != nullptr);
    CHECK_TRUE(findBinding(res.entries, "SmoothCam", "Toggle Mod") != nullptr);
    CHECK_TRUE(findBinding(res.entries, "QuickLoot IE", "Toggle / Take All") != nullptr);
    CHECK_TRUE(findBinding(res.entries, "dMenu", "Open dMenu") != nullptr);

    // OutfitGallery has no DLL so it was skipped by activeMarkers filter
    CHECK_TRUE(findBinding(res.entries, "OutfitGallery", "Open Outfit Gallery") == nullptr);

    // Disabling enforceActiveModFilter reveals OutfitGallery
    env.enforceActiveModFilter = false;
    const auto unfilteredRes = keybind::scanners::scanKnownModProfiles(env);
    const auto* og = findBinding(unfilteredRes.entries, "OutfitGallery", "Open Outfit Gallery");
    CHECK_TRUE(og != nullptr);
    if (og) {
        CHECK_EQ(og->key.dxScanCode, 0x44u);  // F10
    }
}

}  // namespace

int main() {
    testSmfScanner();
    testKnownProfilesResourceAndScans();

    if (g_failures != 0) {
        std::cerr << "SmfAndProfileScannerTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
