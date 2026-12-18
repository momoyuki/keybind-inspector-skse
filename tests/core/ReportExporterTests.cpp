#include "keybind/export/ReportExporter.h"
#include "keybind/scanners/SimpleJson.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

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

void testTextAndJsonExportRoundTrip() {
    const std::vector<keybind::KeyBindingEntry> raw{
        keybind::KeyBindingEntry{
            .id = "vanilla:quicksave",
            .modName = "Skyrim",
            .actionName = "Quicksave",
            .key = {keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::VanillaControl,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "ControlMap (Gameplay)",
        },
        keybind::KeyBindingEntry{
            .id = "mod:quoted",
            .modName = "Quoted \"Mod\"",
            .actionName = "Line1\\Sub",
            .key = {keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::McmHelper,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "MCM\\Settings\\Quoted.ini",
        },
    };

    const auto view =
        keybind::ui::InspectorViewModel::buildView(raw, 7u, keybind::ui::InspectorFilterState{});
    const keybind::exporting::ReportExportMetadata meta{
        .pluginVersion = "0.1.0",
        .generatedAtIso = "2026-12-18T01:00:00Z",
        .snapshotGeneration = 7u,
    };

    const auto txt = keybind::exporting::formatTextReport(view, meta);
    CHECK_TRUE(txt.find("Keybind Inspector Report (v0.1.0)") != std::string::npos);
    CHECK_TRUE(txt.find("Vanilla Overlap") != std::string::npos);
    CHECK_TRUE(txt.find("Quoted \"Mod\"") != std::string::npos);

    const auto jsonText = keybind::exporting::formatJsonReport(view, meta);
    std::string parseErr;
    const auto parsed = keybind::scanners::parseJson(jsonText, &parseErr);
    CHECK_TRUE(parsed.has_value());
    if (parsed) {
        const auto* summary = parsed->find("summary");
        CHECK_TRUE(summary != nullptr);
        if (summary) {
            CHECK_EQ(summary->find("totalBindings")->asInt().value_or(-1), std::int64_t{2});
            CHECK_EQ(summary->find("conflictGroups")->asInt().value_or(-1), std::int64_t{1});
        }
        const auto* conflicts = parsed->find("conflicts");
        CHECK_TRUE(conflicts != nullptr && conflicts->asArray() &&
                   conflicts->asArray()->size() == 1);
    }

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto tempDir =
        std::filesystem::temp_directory_path() / ("kbi_export_" + std::to_string(stamp));
    const auto txtPath = tempDir / "report.txt";
    const auto jsonPath = tempDir / "report.json";

    std::string err;
    CHECK_TRUE(keybind::exporting::writeTextReport(txtPath, view, meta, &err));
    CHECK_TRUE(keybind::exporting::writeJsonReport(jsonPath, view, meta, &err));
    CHECK_TRUE(std::filesystem::exists(txtPath));
    CHECK_TRUE(std::filesystem::exists(jsonPath));

    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
}

}  // namespace

int main() {
    testTextAndJsonExportRoundTrip();

    if (g_failures != 0) {
        std::cerr << "ReportExporterTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
