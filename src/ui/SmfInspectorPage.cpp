#include "pch.h"

#include "ui/SmfInspectorPage.h"

#include "SKSEMenuFramework.h"
#include "keybind/KeyCode.h"
#include "keybind/export/ReportExporter.h"
#include "keybind/scanners/ScannerCommon.h"
#include "keybind/ui/InspectorViewModel.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace kbi::ui {
namespace {

struct UiState {
    std::mutex mutex;
    keybind::runtime::KeybindRegistry* registry{nullptr};
    InspectorUiCallbacks callbacks;
    bool registered{false};

    keybind::ui::InspectorFilterState filter;
    std::array<char, 256> searchBuffer{};
    int deviceFilterIndex{0};  // 0=All, 1=Keyboard, 2=Mouse, 3=Gamepad
    int freeScopeIndex{0};     // 0=Gameplay, 1=Global, 2=MenuOnly

    std::uint64_t cachedGeneration{0};
    bool filterDirty{true};
    keybind::ui::InspectorSnapshotView cachedView;

    std::optional<kbi::runtime::ClassicMcmScanReport> lastClassicMcmReport;
    std::string statusBanner;
    bool statusIsError{false};
};

UiState g_ui;

[[nodiscard]] std::string currentIsoTimestampUtc() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t rawTime = std::chrono::system_clock::to_time_t(now);
    std::tm utcTm{};
#ifdef _WIN32
    gmtime_s(&utcTm, &rawTime);
#else
    gmtime_r(&rawTime, &utcTm);
#endif
    char buf[32];
    std::snprintf(
        buf,
        sizeof(buf),
        "%04d-%02d-%02dT%02d:%02d:%02dZ",
        utcTm.tm_year + 1900,
        utcTm.tm_mon + 1,
        utcTm.tm_mday,
        utcTm.tm_hour,
        utcTm.tm_min,
        utcTm.tm_sec);
    return std::string(buf);
}

[[nodiscard]] ImGuiMCP::ImVec4 colorForSeverity(keybind::ConflictSeverity severity) noexcept {
    switch (severity) {
    case keybind::ConflictSeverity::Critical:
        return ImGuiMCP::ImVec4(0.95F, 0.30F, 0.30F, 1.0F);
    case keybind::ConflictSeverity::VanillaOverlap:
        return ImGuiMCP::ImVec4(0.96F, 0.58F, 0.18F, 1.0F);
    case keybind::ConflictSeverity::Possible:
        return ImGuiMCP::ImVec4(0.93F, 0.80F, 0.24F, 1.0F);
    case keybind::ConflictSeverity::SameModOrIgnored:
        return ImGuiMCP::ImVec4(0.60F, 0.66F, 0.72F, 1.0F);
    case keybind::ConflictSeverity::None:
    default:
        return ImGuiMCP::ImVec4(0.30F, 0.82F, 0.45F, 1.0F);
    }
}

[[nodiscard]] ImGuiMCP::ImVec4 colorForOccupancy(
    keybind::KeyOccupancyStatus status,
    bool highlightFreeOnly) noexcept {
    if (highlightFreeOnly && status != keybind::KeyOccupancyStatus::Free) {
        return ImGuiMCP::ImVec4(0.18F, 0.20F, 0.23F, 0.70F);
    }
    switch (status) {
    case keybind::KeyOccupancyStatus::Free:
        return ImGuiMCP::ImVec4(0.18F, 0.62F, 0.30F, 1.0F);
    case keybind::KeyOccupancyStatus::ReservedSystem:
        return ImGuiMCP::ImVec4(0.30F, 0.33F, 0.38F, 1.0F);
    case keybind::KeyOccupancyStatus::MenuOnlyUsed:
        return ImGuiMCP::ImVec4(0.22F, 0.48F, 0.78F, 1.0F);
    case keybind::KeyOccupancyStatus::PossibleConflict:
        return ImGuiMCP::ImVec4(0.80F, 0.62F, 0.14F, 1.0F);
    case keybind::KeyOccupancyStatus::VanillaUsed:
        return ImGuiMCP::ImVec4(0.85F, 0.45F, 0.14F, 1.0F);
    case keybind::KeyOccupancyStatus::ModUsed:
    case keybind::KeyOccupancyStatus::Conflicted:
        return ImGuiMCP::ImVec4(0.80F, 0.22F, 0.22F, 1.0F);
    }
    return ImGuiMCP::ImVec4(0.30F, 0.33F, 0.38F, 1.0F);
}

void ensureViewFreshLocked() {
    if (!g_ui.registry) {
        return;
    }
    const std::uint64_t liveGen = g_ui.registry->snapshotGeneration();
    if (!g_ui.filterDirty && liveGen == g_ui.cachedGeneration) {
        return;
    }
    const auto raw = g_ui.registry->snapshot();
    g_ui.cachedView = keybind::ui::InspectorViewModel::buildView(raw, liveGen, g_ui.filter);
    g_ui.cachedGeneration = liveGen;
    g_ui.filterDirty = false;
}

void renderFilterBarLocked() {
    if (ImGuiMCP::InputTextWithHint(
            "##SearchFilter",
            "Search mod, action, key, or file...",
            g_ui.searchBuffer.data(),
            g_ui.searchBuffer.size())) {
        g_ui.filter.searchQuery = g_ui.searchBuffer.data();
        g_ui.filterDirty = true;
    }
    ImGuiMCP::SameLine();
    if (ImGuiMCP::Button("Rescan")) {
        if (g_ui.callbacks.rescanPassiveAndControls) {
            g_ui.callbacks.rescanPassiveAndControls();
            g_ui.statusBanner = "Rescanned ControlMap and passive config files.";
            g_ui.statusIsError = false;
            g_ui.filterDirty = true;
        }
    }

    if (ImGuiMCP::Checkbox("Include Vanilla", &g_ui.filter.includeVanilla)) {
        g_ui.filterDirty = true;
    }
    ImGuiMCP::SameLine();
    if (ImGuiMCP::Checkbox("Include Heuristic (?)", &g_ui.filter.includeHeuristic)) {
        g_ui.filterDirty = true;
    }
    ImGuiMCP::SameLine();
    if (ImGuiMCP::Checkbox("Include Menu-Only", &g_ui.filter.includeMenuOnly)) {
        g_ui.filterDirty = true;
    }
}

void renderConflictsTabLocked() {
    const auto& view = g_ui.cachedView;

    ImGuiMCP::TextColored(
        colorForSeverity(keybind::ConflictSeverity::Critical),
        "Critical: %zu",
        view.criticalConflictGroups);
    ImGuiMCP::SameLine();
    ImGuiMCP::TextColored(
        colorForSeverity(keybind::ConflictSeverity::VanillaOverlap),
        "  Vanilla Overlap: %zu",
        view.vanillaOverlapGroups);
    ImGuiMCP::SameLine();
    ImGuiMCP::TextColored(
        colorForSeverity(keybind::ConflictSeverity::Possible),
        "  Possible: %zu",
        view.possibleConflictGroups);

    ImGuiMCP::Separator();

    if (view.conflictGroups.empty()) {
        ImGuiMCP::TextUnformatted("No keybind conflicts detected under current filters.");
        return;
    }

    if (ImGuiMCP::BeginChild("##ConflictsScroll", ImGuiMCP::ImVec2(0.0F, 420.0F), true)) {
        int groupIdx = 0;
        for (const auto& group : view.conflictGroups) {
            ImGuiMCP::PushID(groupIdx++);
            const std::string keyText = keybind::formatKeyCombo(group.key);
            const auto sevColor = colorForSeverity(group.highestSeverity);

            ImGuiMCP::TextColored(
                sevColor,
                "[%s] %s (0x%X)",
                keybind::ui::severityLabel(group.highestSeverity).data(),
                keyText.c_str(),
                group.key.dxScanCode);

            ImGuiMCP::SameLine();
            if (ImGuiMCP::SmallButton("Ignore Key")) {
                g_ui.filter.ignoredScanCodes.insert(group.key.dxScanCode);
                g_ui.filterDirty = true;
            }

            for (const auto& reason : group.reasons) {
                ImGuiMCP::TextUnformatted(("  Reason: " + reason).c_str());
            }

            int entryIdx = 0;
            for (const auto& entry : group.entries) {
                ImGuiMCP::PushID(entryIdx++);
                const std::string line =
                    "  - " + entry.modName + " :: " + entry.actionName + " [" +
                    std::string(keybind::ui::sourceTypeLabel(entry.source)) + ", " +
                    std::string(keybind::ui::scopeLabel(entry.scope)) + "]";
                ImGuiMCP::TextUnformatted(line.c_str());
                if (!entry.configPath.empty()) {
                    ImGuiMCP::SameLine();
                    ImGuiMCP::TextColored(
                        ImGuiMCP::ImVec4(0.65F, 0.70F, 0.76F, 1.0F),
                        "(%s)",
                        entry.configPath.c_str());
                }
                if (entry.source != keybind::KeySourceType::VanillaControl) {
                    ImGuiMCP::SameLine();
                    if (ImGuiMCP::SmallButton("Ignore Mod")) {
                        g_ui.filter.ignoredMods.insert(entry.modName);
                        g_ui.filterDirty = true;
                    }
                }
                ImGuiMCP::PopID();
            }

            ImGuiMCP::Separator();
            ImGuiMCP::PopID();
        }
    }
    ImGuiMCP::EndChild();
}

void renderAllKeybindsTabLocked() {
    static constexpr std::array<const char*, 4> kDeviceLabels{
        "All Devices", "Keyboard", "Mouse", "Gamepad"};
    if (ImGuiMCP::BeginCombo("Device", kDeviceLabels[static_cast<std::size_t>(g_ui.deviceFilterIndex)])) {
        for (int i = 0; i < 4; ++i) {
            const bool selected = (g_ui.deviceFilterIndex == i);
            if (ImGuiMCP::Selectable(kDeviceLabels[static_cast<std::size_t>(i)], selected)) {
                g_ui.deviceFilterIndex = i;
                switch (i) {
                case 1:
                    g_ui.filter.deviceFilter = keybind::InputDevice::Keyboard;
                    break;
                case 2:
                    g_ui.filter.deviceFilter = keybind::InputDevice::Mouse;
                    break;
                case 3:
                    g_ui.filter.deviceFilter = keybind::InputDevice::Gamepad;
                    break;
                default:
                    g_ui.filter.deviceFilter = std::nullopt;
                    break;
                }
                g_ui.filterDirty = true;
            }
        }
        ImGuiMCP::EndCombo();
    }

    const auto& bindings = g_ui.cachedView.allBindings;
    constexpr ImGuiMCP::ImGuiTableFlags kTableFlags =
        ImGuiMCP::ImGuiTableFlags_Borders | ImGuiMCP::ImGuiTableFlags_RowBg |
        ImGuiMCP::ImGuiTableFlags_ScrollY | ImGuiMCP::ImGuiTableFlags_Resizable;

    if (ImGuiMCP::BeginTable(
            "##AllBindingsTable", 6, kTableFlags, ImGuiMCP::ImVec2(0.0F, 410.0F))) {
        ImGuiMCP::TableSetupColumn("Key", ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, 115.0F);
        ImGuiMCP::TableSetupColumn("Mod", ImGuiMCP::ImGuiTableColumnFlags_WidthStretch, 1.0F);
        ImGuiMCP::TableSetupColumn("Action", ImGuiMCP::ImGuiTableColumnFlags_WidthStretch, 1.1F);
        ImGuiMCP::TableSetupColumn("Source", ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, 130.0F);
        ImGuiMCP::TableSetupColumn("Scope", ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, 85.0F);
        ImGuiMCP::TableSetupColumn("Config", ImGuiMCP::ImGuiTableColumnFlags_WidthStretch, 1.2F);
        ImGuiMCP::TableHeadersRow();

        for (const auto& entry : bindings) {
            ImGuiMCP::TableNextRow();
            ImGuiMCP::TableSetColumnIndex(0);
            ImGuiMCP::TextUnformatted(keybind::formatKeyCombo(entry.key).c_str());

            ImGuiMCP::TableSetColumnIndex(1);
            ImGuiMCP::TextUnformatted(entry.modName.c_str());

            ImGuiMCP::TableSetColumnIndex(2);
            ImGuiMCP::TextUnformatted(entry.actionName.c_str());

            ImGuiMCP::TableSetColumnIndex(3);
            ImGuiMCP::TextUnformatted(keybind::ui::sourceTypeLabel(entry.source).data());

            ImGuiMCP::TableSetColumnIndex(4);
            ImGuiMCP::TextUnformatted(keybind::ui::scopeLabel(entry.scope).data());

            ImGuiMCP::TableSetColumnIndex(5);
            ImGuiMCP::TextUnformatted(entry.configPath.c_str());
        }
        ImGuiMCP::EndTable();
    }
}

void renderFreeKeysTabLocked() {
    static constexpr std::array<const char*, 3> kScopeLabels{
        "Gameplay", "Global", "Menu-Only"};
    if (ImGuiMCP::BeginCombo("Scope", kScopeLabels[static_cast<std::size_t>(g_ui.freeScopeIndex)])) {
        for (int i = 0; i < 3; ++i) {
            const bool selected = (g_ui.freeScopeIndex == i);
            if (ImGuiMCP::Selectable(kScopeLabels[static_cast<std::size_t>(i)], selected)) {
                g_ui.freeScopeIndex = i;
                switch (i) {
                case 1:
                    g_ui.filter.freeKeyScope = keybind::InputContextScope::Global;
                    break;
                case 2:
                    g_ui.filter.freeKeyScope = keybind::InputContextScope::MenuOnly;
                    break;
                default:
                    g_ui.filter.freeKeyScope = keybind::InputContextScope::Gameplay;
                    break;
                }
                g_ui.filterDirty = true;
            }
        }
        ImGuiMCP::EndCombo();
    }
    ImGuiMCP::SameLine();
    ImGuiMCP::Checkbox("Highlight Free Only", &g_ui.filter.highlightFreeOnly);

    const auto& view = g_ui.cachedView;
    std::string recLine = "Recommended Free Keys: ";
    if (view.recommendedFreeKeys.empty()) {
        recLine += "(none)";
    } else {
        const std::size_t limit = std::min<std::size_t>(view.recommendedFreeKeys.size(), 10);
        for (std::size_t i = 0; i < limit; ++i) {
            if (i > 0) {
                recLine += ", ";
            }
            recLine += keybind::formatKeyCombo(keybind::KeyCombo{
                keybind::InputDevice::Keyboard,
                view.recommendedFreeKeys[i],
                keybind::ModifierFlags::None});
        }
    }
    ImGuiMCP::TextWrapped("%s", recLine.c_str());

    // Legend
    ImGuiMCP::TextColored(
        colorForOccupancy(keybind::KeyOccupancyStatus::Free, false), "[Free]");
    ImGuiMCP::SameLine();
    ImGuiMCP::TextColored(
        colorForOccupancy(keybind::KeyOccupancyStatus::VanillaUsed, false), "[Skyrim]");
    ImGuiMCP::SameLine();
    ImGuiMCP::TextColored(
        colorForOccupancy(keybind::KeyOccupancyStatus::ModUsed, false), "[Mod]");
    ImGuiMCP::SameLine();
    ImGuiMCP::TextColored(
        colorForOccupancy(keybind::KeyOccupancyStatus::PossibleConflict, false), "[Heuristic]");
    ImGuiMCP::SameLine();
    ImGuiMCP::TextColored(
        colorForOccupancy(keybind::KeyOccupancyStatus::MenuOnlyUsed, false), "[Menu-Only]");
    ImGuiMCP::SameLine();
    ImGuiMCP::TextColored(
        colorForOccupancy(keybind::KeyOccupancyStatus::ReservedSystem, false), "[System]");

    std::unordered_map<std::uint32_t, const keybind::KeyStatusSummary*> statusByScan;
    statusByScan.reserve(view.keyboardMap.size());
    for (const auto& summary : view.keyboardMap) {
        statusByScan.emplace(summary.dxScanCode, &summary);
    }

    const float availWidth = std::max(600.0F, ImGuiMCP::GetContentRegionAvail().x);
    constexpr float kTotalUnits = 23.0F;
    const float keyGap = 3.0F;
    const float unitWidth = std::max(22.0F, (availWidth - (kTotalUnits * keyGap)) / kTotalUnits);
    const float rowHeight = 32.0F;

    if (ImGuiMCP::BeginChild("##VisualKeyboard", ImGuiMCP::ImVec2(0.0F, 260.0F), true)) {
        const auto origin = ImGuiMCP::GetCursorPos();
        int btnId = 0;
        for (const auto& cell : keybind::keyboardLayoutRows()) {
            const float x = origin.x + cell.col * (unitWidth + keyGap);
            const float y = origin.y + static_cast<float>(cell.row) * (rowHeight + keyGap);
            const float w = std::max(20.0F, cell.widthUnits * unitWidth + (cell.widthUnits - 1.0F) * keyGap);

            ImGuiMCP::SetCursorPos(ImGuiMCP::ImVec2(x, y));

            auto status = keybind::KeyOccupancyStatus::Free;
            const keybind::KeyStatusSummary* summary = nullptr;
            if (const auto it = statusByScan.find(cell.dxScanCode); it != statusByScan.end()) {
                summary = it->second;
                status = summary->status;
            }

            const ImGuiMCP::ImVec4 baseCol =
                colorForOccupancy(status, g_ui.filter.highlightFreeOnly);
            const ImGuiMCP::ImVec4 hoverCol(
                std::min(1.0F, baseCol.x + 0.12F),
                std::min(1.0F, baseCol.y + 0.12F),
                std::min(1.0F, baseCol.z + 0.12F),
                1.0F);

            ImGuiMCP::PushID(btnId++);
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, baseCol);
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, hoverCol);
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonActive, hoverCol);
            ImGuiMCP::Button(cell.label.data(), ImGuiMCP::ImVec2(w, rowHeight));
            ImGuiMCP::PopStyleColor(3);

            if (ImGuiMCP::BeginItemTooltip()) {
                const std::string keyTitle = keybind::formatKeyCombo(keybind::KeyCombo{
                    keybind::InputDevice::Keyboard,
                    cell.dxScanCode,
                    keybind::ModifierFlags::None});
                ImGuiMCP::TextUnformatted(
                    (keyTitle + " (0x" +
                     [&] {
                         char hexBuf[16];
                         std::snprintf(hexBuf, sizeof(hexBuf), "%X", cell.dxScanCode);
                         return std::string(hexBuf);
                     }() +
                     ") - " + std::string(keybind::ui::occupancyStatusLabel(status)))
                        .c_str());

                if (summary && !summary->bindings.empty()) {
                    ImGuiMCP::Separator();
                    for (const auto& binding : summary->bindings) {
                        const std::string rowText =
                            binding.modName + " :: " + binding.actionName + " [" +
                            std::string(keybind::ui::sourceTypeLabel(binding.source)) + "]";
                        ImGuiMCP::TextUnformatted(rowText.c_str());
                    }
                }
                ImGuiMCP::EndTooltip();
            }
            ImGuiMCP::PopID();
        }
    }
    ImGuiMCP::EndChild();
}

void renderSettingsAndScanTabLocked() {
    ImGuiMCP::SeparatorText("Scanner Actions");

    if (ImGuiMCP::Button("Rescan Controls & Configs")) {
        if (g_ui.callbacks.rescanPassiveAndControls) {
            g_ui.callbacks.rescanPassiveAndControls();
            g_ui.statusBanner = "Rescanned ControlMap and passive config files.";
            g_ui.statusIsError = false;
            g_ui.filterDirty = true;
        }
    }
    ImGuiMCP::SameLine();
    if (ImGuiMCP::Button("Scan Classic SkyUI MCM")) {
        if (g_ui.callbacks.scanClassicMcm) {
            const auto report = g_ui.callbacks.scanClassicMcm();
            g_ui.lastClassicMcmReport = report;
            g_ui.filterDirty = true;
            switch (report.status) {
            case kbi::runtime::ClassicMcmScanStatus::Completed:
                g_ui.statusBanner =
                    "Classic MCM scan complete: " + std::to_string(report.mcmScriptsFound) +
                    " scripts, " + std::to_string(report.bindingsFound) + " bindings (" +
                    std::to_string(report.elapsed.count()) + " ms).";
                g_ui.statusIsError = false;
                break;
            case kbi::runtime::ClassicMcmScanStatus::AbortedMenuOpen:
                g_ui.statusBanner = "Classic MCM scan aborted because Journal/modal menu is open.";
                g_ui.statusIsError = true;
                break;
            case kbi::runtime::ClassicMcmScanStatus::TimedOut:
                g_ui.statusBanner = "Classic MCM scan hit watchdog timeout.";
                g_ui.statusIsError = true;
                break;
            case kbi::runtime::ClassicMcmScanStatus::SkyUiNotFound:
                g_ui.statusBanner = "SkyUI SKI_ConfigBase not found in current Papyrus VM.";
                g_ui.statusIsError = true;
                break;
            case kbi::runtime::ClassicMcmScanStatus::AlreadyRunning:
                g_ui.statusBanner = "Classic MCM scan is already running.";
                g_ui.statusIsError = false;
                break;
            }
        }
    }

    ImGuiMCP::SeparatorText("Export Report");
    if (ImGuiMCP::Button("Export .txt Report")) {
        const auto outPath = g_ui.callbacks.exportDirectory / "KeybindInspector_Report.txt";
        keybind::exporting::ReportExportMetadata meta{
            .pluginVersion = g_ui.callbacks.pluginVersion,
            .generatedAtIso = currentIsoTimestampUtc(),
            .snapshotGeneration = g_ui.cachedView.generation,
        };
        std::string err;
        if (keybind::exporting::writeTextReport(outPath, g_ui.cachedView, meta, &err)) {
            g_ui.statusBanner = "Saved text report to: " + keybind::scanners::pathToUtf8Generic(outPath);
            g_ui.statusIsError = false;
        } else {
            g_ui.statusBanner = "Failed to export .txt report: " + err;
            g_ui.statusIsError = true;
        }
    }
    ImGuiMCP::SameLine();
    if (ImGuiMCP::Button("Export .json Report")) {
        const auto outPath = g_ui.callbacks.exportDirectory / "KeybindInspector_Report.json";
        keybind::exporting::ReportExportMetadata meta{
            .pluginVersion = g_ui.callbacks.pluginVersion,
            .generatedAtIso = currentIsoTimestampUtc(),
            .snapshotGeneration = g_ui.cachedView.generation,
        };
        std::string err;
        if (keybind::exporting::writeJsonReport(outPath, g_ui.cachedView, meta, &err)) {
            g_ui.statusBanner = "Saved JSON report to: " + keybind::scanners::pathToUtf8Generic(outPath);
            g_ui.statusIsError = false;
        } else {
            g_ui.statusBanner = "Failed to export .json report: " + err;
            g_ui.statusIsError = true;
        }
    }

    if (!g_ui.filter.ignoredMods.empty() || !g_ui.filter.ignoredScanCodes.empty()) {
        ImGuiMCP::SeparatorText("Session Ignore Filters");
        ImGuiMCP::TextUnformatted(
            ("Ignored mods: " + std::to_string(g_ui.filter.ignoredMods.size()) +
             ", Ignored keys: " + std::to_string(g_ui.filter.ignoredScanCodes.size()))
                .c_str());
        if (ImGuiMCP::Button("Clear Ignore Filters")) {
            g_ui.filter.ignoredMods.clear();
            g_ui.filter.ignoredScanCodes.clear();
            g_ui.filterDirty = true;
        }
    }

    ImGuiMCP::SeparatorText("Runtime Notes & Limitations");
    ImGuiMCP::TextUnformatted(
        ("Keybind Inspector v" + g_ui.callbacks.pluginVersion +
         " | Public API: 'KBI1' v1 | Snapshot Gen: " +
         std::to_string(g_ui.cachedView.generation))
            .c_str());
    ImGuiMCP::TextWrapped(
        "Known Skyrim blind spots: C++ SKSE plugins that hardcode keys in DLL without config files, "
        "and Papyrus scripts polling Input.IsKeyPressed() without RegisterForKey().");
}

void __stdcall renderInspectorPage() {
    std::lock_guard lock(g_ui.mutex);
    ensureViewFreshLocked();

    renderFilterBarLocked();
    if (!g_ui.statusBanner.empty()) {
        const auto col = g_ui.statusIsError
                             ? ImGuiMCP::ImVec4(0.95F, 0.35F, 0.35F, 1.0F)
                             : ImGuiMCP::ImVec4(0.35F, 0.85F, 0.45F, 1.0F);
        ImGuiMCP::TextColored(col, "%s", g_ui.statusBanner.c_str());
    }

    if (ImGuiMCP::BeginTabBar("KeybindInspectorTabs")) {
        const std::string conflictsLabel =
            "Conflicts (" + std::to_string(g_ui.cachedView.conflictGroups.size()) + ")###ConflictsTab";
        if (ImGuiMCP::BeginTabItem(conflictsLabel.c_str())) {
            renderConflictsTabLocked();
            ImGuiMCP::EndTabItem();
        }

        const std::string allLabel =
            "All Keybinds (" + std::to_string(g_ui.cachedView.allBindings.size()) + ")###AllKeybindsTab";
        if (ImGuiMCP::BeginTabItem(allLabel.c_str())) {
            renderAllKeybindsTabLocked();
            ImGuiMCP::EndTabItem();
        }

        if (ImGuiMCP::BeginTabItem("Free Keys###FreeKeysTab")) {
            renderFreeKeysTabLocked();
            ImGuiMCP::EndTabItem();
        }

        if (ImGuiMCP::BeginTabItem("Settings & Scan###SettingsTab")) {
            renderSettingsAndScanTabLocked();
            ImGuiMCP::EndTabItem();
        }

        ImGuiMCP::EndTabBar();
    }
}

}  // namespace

bool SmfInspectorPage::registerUi(
    keybind::runtime::KeybindRegistry& registry,
    InspectorUiCallbacks callbacks) {
    std::lock_guard lock(g_ui.mutex);
    g_ui.registry = &registry;
    g_ui.callbacks = std::move(callbacks);
    g_ui.filterDirty = true;

    if (g_ui.registered) {
        return true;
    }

    if (!SKSEMenuFramework::IsInstalled()) {
        logger::info("KeybindInspector: SKSE Menu Framework not installed; running headless API mode");
        return false;
    }

    SKSEMenuFramework::SetSection("Keybind Inspector");
    SKSEMenuFramework::AddSectionItem("Inspector", &renderInspectorPage);
    g_ui.registered = true;
    logger::info("KeybindInspector: registered SKSE Menu Framework Inspector UI");
    return true;
}

}  // namespace kbi::ui
