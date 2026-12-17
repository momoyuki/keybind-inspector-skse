#include "keybind/scanners/McmHelperScanner.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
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

[[nodiscard]] const keybind::KeyBindingEntry* findByAction(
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

void testConfigJsonPrecedenceAndUnbind() {
    TempFixtureDir fx("kbi_mcm_cfg");
    const auto dataDir = fx.path() / "Data";

    fx.write(
        "Data/MCM/Config/TestMod/config.json",
        R"json({
  // JSONC comment supported
  "modName": "TestMod",
  "displayName": "Test Mod Display",
  "content": [
    {
      "id": "iOpenKey:Hotkeys",
      "text": "Open Menu",
      "type": "keymap",
      "valueOptions": {
        "defaultValue": 65,
        "sourceType": "ModSettingInt"
      }
    },
    {
      "id": "iUnboundKey:Hotkeys",
      "text": "Unbound By User",
      "type": "keymap",
      "valueOptions": {
        "defaultValue": 66,
        "sourceType": "ModSettingInt"
      }
    },
    {
      "id": "iGlobalKey",
      "text": "Global Key",
      "type": "keymap",
      "valueOptions": {
        "defaultValue": 68,
        "sourceType": "GlobalValue",
        "sourceForm": "TestMod.esp|800"
      }
    }
  ],
  "pages": [
    {
      "pageDisplayName": "Page 2",
      "content": [
        {
          "id": "iConfigIniKey:Controls",
          "text": "Config INI Key",
          "type": "keymap",
          "valueOptions": {
            "defaultValue": 67,
            "sourceType": "ModSettingInt"
          }
        },
        {
          "id": "iDefaultOnlyKey:Controls",
          "text": "Default Only Key",
          "type": "keymap",
          "valueOptions": {
            "defaultValue": 71,
            "sourceType": "ModSettingInt"
          }
        }
      ]
    }
  ]
})json");

    // Config/TestMod/settings.ini overrides defaultValue for iOpenKey & iConfigIniKey
    fx.write(
        "Data/MCM/Config/TestMod/settings.ini",
        "[Hotkeys]\niOpenKey=63\n[Controls]\niConfigIniKey=64\n");

    // Settings/TestMod.ini overrides Config/TestMod/settings.ini and explicitly unbinds iUnboundKey
    fx.write(
        "Data/MCM/Settings/TestMod.ini",
        "[Hotkeys]\niOpenKey=87\niUnboundKey=0\n");

    keybind::scanners::PassiveScanEnvironment env;
    env.dataDir = dataDir;

    auto resolver = [](std::string_view sourceForm) -> std::optional<std::uint32_t> {
        if (sourceForm == "TestMod.esp|800") {
            return 0x58u;  // F12
        }
        return std::nullopt;
    };

    const auto res = keybind::scanners::scanMcmHelper(env, resolver);
    CHECK_TRUE(res.diagnostics.warnings.empty());

    const auto* openEntry = findByAction(res.entries, "Test Mod Display", "Open Menu");
    CHECK_TRUE(openEntry != nullptr);
    if (openEntry) {
        CHECK_EQ(openEntry->key.dxScanCode, 87u);  // F11 from Settings/TestMod.ini
        CHECK_TRUE(openEntry->confidence == keybind::ConfidenceLevel::Exact);
        CHECK_TRUE(openEntry->source == keybind::KeySourceType::McmHelper);
    }

    const auto* unboundEntry = findByAction(res.entries, "Test Mod Display", "Unbound By User");
    CHECK_TRUE(unboundEntry == nullptr);

    const auto* cfgIniEntry = findByAction(res.entries, "Test Mod Display", "Config INI Key");
    CHECK_TRUE(cfgIniEntry != nullptr);
    if (cfgIniEntry) {
        CHECK_EQ(cfgIniEntry->key.dxScanCode, 64u);  // F6 from Config/TestMod/settings.ini
        CHECK_TRUE(cfgIniEntry->confidence == keybind::ConfidenceLevel::Exact);
    }

    const auto* defaultOnlyEntry =
        findByAction(res.entries, "Test Mod Display", "Default Only Key");
    CHECK_TRUE(defaultOnlyEntry != nullptr);
    if (defaultOnlyEntry) {
        CHECK_EQ(defaultOnlyEntry->key.dxScanCode, 71u);  // NUMPAD7 from defaultValue
        CHECK_TRUE(defaultOnlyEntry->confidence == keybind::ConfidenceLevel::High);
    }

    const auto* globalEntry = findByAction(res.entries, "Test Mod Display", "Global Key");
    CHECK_TRUE(globalEntry != nullptr);
    if (globalEntry) {
        CHECK_EQ(globalEntry->key.dxScanCode, 0x58u);  // F12 resolved via callback
        CHECK_TRUE(globalEntry->confidence == keybind::ConfidenceLevel::Exact);
    }

    // Without runtime resolver, GlobalValue falls back to defaultValue (High confidence).
    const auto fallbackRes = keybind::scanners::scanMcmHelper(env);
    const auto* globalFallback =
        findByAction(fallbackRes.entries, "Test Mod Display", "Global Key");
    CHECK_TRUE(globalFallback != nullptr);
    if (globalFallback) {
        CHECK_EQ(globalFallback->key.dxScanCode, 68u);
        CHECK_TRUE(globalFallback->confidence == keybind::ConfidenceLevel::High);
    }
}

void testKeybindsJsonJoinOverrideAndMalformedWarning() {
    TempFixtureDir fx("kbi_mcm_kb");
    const auto dataDir = fx.path() / "Data";

    fx.write(
        "Data/MCM/Config/ActionMod/config.json",
        R"({"modName":"ActionMod","displayName":"Action Mod"})");
    fx.write(
        "Data/MCM/Config/ActionMod/keybinds.json",
        R"json({
  "modName": "ActionMod",
  "keybinds": [
    { "id": "toggleAction", "desc": "Toggle Action", "keycode": 65 },
    { "id": "removedAction", "desc": "Removed Action", "keycode": 66 },
    { "id": "defaultAction", "desc": "Default Action", "keycode": 67 }
  ]
})json");

    fx.write(
        "Data/MCM/Settings/keybinds.json",
        R"json({
  "keybinds": [
    { "modName": "ActionMod", "id": "toggleAction", "keycode": 68, "modifiers": ["Shift"] },
    { "modName": "ActionMod", "id": "removedAction", "keycode": -1 }
  ]
})json");

    fx.write("Data/MCM/Config/BrokenMod/config.json", "{ not valid json");

    keybind::scanners::PassiveScanEnvironment env;
    env.dataDir = dataDir;

    const auto res = keybind::scanners::scanMcmHelper(env);
    CHECK_TRUE(!res.diagnostics.warnings.empty());

    const auto* toggled = findByAction(res.entries, "Action Mod", "Toggle Action");
    CHECK_TRUE(toggled != nullptr);
    if (toggled) {
        CHECK_EQ(toggled->key.dxScanCode, 68u);
        CHECK_EQ(toggled->key.modifiers, keybind::ModifierFlags::Shift);
        CHECK_TRUE(toggled->confidence == keybind::ConfidenceLevel::Exact);
    }

    CHECK_TRUE(findByAction(res.entries, "Action Mod", "Removed Action") == nullptr);

    const auto* defAction = findByAction(res.entries, "Action Mod", "Default Action");
    CHECK_TRUE(defAction != nullptr);
    if (defAction) {
        CHECK_EQ(defAction->key.dxScanCode, 67u);
        CHECK_TRUE(defAction->confidence == keybind::ConfidenceLevel::High);
    }
}

}  // namespace

int main() {
    testConfigJsonPrecedenceAndUnbind();
    testKeybindsJsonJoinOverrideAndMalformedWarning();

    if (g_failures != 0) {
        std::cerr << "McmHelperScannerTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
