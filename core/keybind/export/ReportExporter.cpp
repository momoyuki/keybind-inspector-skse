#include "keybind/export/ReportExporter.h"

#include "keybind/KeyCode.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>

namespace keybind::exporting {
namespace {

void appendJsonEscaped(std::ostringstream& out, std::string_view text) {
    out << '"';
    for (const char ch : text) {
        const auto uch = static_cast<unsigned char>(ch);
        switch (ch) {
        case '"':
            out << "\\\"";
            break;
        case '\\':
            out << "\\\\";
            break;
        case '\b':
            out << "\\b";
            break;
        case '\f':
            out << "\\f";
            break;
        case '\n':
            out << "\\n";
            break;
        case '\r':
            out << "\\r";
            break;
        case '\t':
            out << "\\t";
            break;
        default:
            if (uch < 0x20u) {
                char buf[7];
                std::snprintf(buf, sizeof(buf), "\\u%04X", static_cast<unsigned int>(uch));
                out << buf;
            } else {
                out << ch;
            }
            break;
        }
    }
    out << '"';
}

bool writeStringToFile(
    const std::filesystem::path& outputPath,
    std::string_view contents,
    std::string* outError) {
    if (outputPath.empty()) {
        if (outError) {
            *outError = "Output path is empty";
        }
        return false;
    }

    std::error_code ec;
    if (outputPath.has_parent_path()) {
        std::filesystem::create_directories(outputPath.parent_path(), ec);
        if (ec) {
            if (outError) {
                *outError = ec.message();
            }
            return false;
        }
    }

    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (outError) {
            *outError = "Failed to open report file for writing";
        }
        return false;
    }
    out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (!out) {
        if (outError) {
            *outError = "Failed while writing report file";
        }
        return false;
    }
    return true;
}

}  // namespace

std::string formatTextReport(
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata) {
    std::ostringstream out;
    out << "====================================================================\n";
    out << " Keybind Inspector Report (v" << metadata.pluginVersion << ")\n";
    out << "====================================================================\n";
    if (!metadata.generatedAtIso.empty()) {
        out << "Generated At      : " << metadata.generatedAtIso << "\n";
    }
    out << "Snapshot Gen      : " << view.generation << "\n";
    out << "Total Bindings    : " << view.totalBindings << "\n";
    out << "Filtered Bindings : " << view.allBindings.size() << "\n";
    out << "Conflict Groups   : " << view.conflictGroups.size()
        << " (Critical=" << view.criticalConflictGroups
        << ", VanillaOverlap=" << view.vanillaOverlapGroups
        << ", Possible=" << view.possibleConflictGroups << ")\n\n";

    out << "--- Recommended Free Keys ---\n";
    if (view.recommendedFreeKeys.empty()) {
        out << "  (none)\n";
    } else {
        out << "  ";
        for (std::size_t i = 0; i < view.recommendedFreeKeys.size(); ++i) {
            if (i > 0) {
                out << ", ";
            }
            out << formatKeyCombo(
                KeyCombo{InputDevice::Keyboard, view.recommendedFreeKeys[i], ModifierFlags::None});
        }
        out << "\n";
    }
    out << "\n";

    out << "--- Conflicts (" << view.conflictGroups.size() << ") ---\n";
    if (view.conflictGroups.empty()) {
        out << "  No conflicts detected.\n";
    } else {
        for (const auto& group : view.conflictGroups) {
            out << "* [" << ui::severityLabel(group.highestSeverity) << "] "
                << formatKeyCombo(group.key) << " (0x" << std::uppercase << std::hex
                << group.key.dxScanCode << std::dec << ")\n";
            for (const auto& reason : group.reasons) {
                out << "    Reason: " << reason << "\n";
            }
            for (const auto& entry : group.entries) {
                out << "    - " << entry.modName << " :: " << entry.actionName
                    << " [" << ui::sourceTypeLabel(entry.source) << ", "
                    << ui::confidenceLabel(entry.confidence) << ", "
                    << ui::scopeLabel(entry.scope) << "]";
                if (!entry.configPath.empty()) {
                    out << " (" << entry.configPath << ")";
                }
                out << "\n";
            }
        }
    }
    out << "\n";

    out << "--- All Filtered Keybinds (" << view.allBindings.size() << ") ---\n";
    for (const auto& entry : view.allBindings) {
        out << "  " << formatKeyCombo(entry.key) << " | " << entry.modName << " | "
            << entry.actionName << " | " << ui::sourceTypeLabel(entry.source) << " | "
            << ui::confidenceLabel(entry.confidence) << " | " << ui::scopeLabel(entry.scope);
        if (!entry.configPath.empty()) {
            out << " | " << entry.configPath;
        }
        out << "\n";
    }

    return out.str();
}

std::string formatJsonReport(
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata) {
    std::ostringstream out;
    out << "{\n";
    out << "  \"pluginVersion\": ";
    appendJsonEscaped(out, metadata.pluginVersion);
    out << ",\n";
    out << "  \"generatedAt\": ";
    appendJsonEscaped(out, metadata.generatedAtIso);
    out << ",\n";
    out << "  \"snapshotGeneration\": " << view.generation << ",\n";
    out << "  \"summary\": {\n";
    out << "    \"totalBindings\": " << view.totalBindings << ",\n";
    out << "    \"filteredBindings\": " << view.allBindings.size() << ",\n";
    out << "    \"conflictGroups\": " << view.conflictGroups.size() << ",\n";
    out << "    \"criticalConflictGroups\": " << view.criticalConflictGroups << ",\n";
    out << "    \"vanillaOverlapGroups\": " << view.vanillaOverlapGroups << ",\n";
    out << "    \"possibleConflictGroups\": " << view.possibleConflictGroups << "\n";
    out << "  },\n";

    out << "  \"recommendedFreeKeys\": [";
    for (std::size_t i = 0; i < view.recommendedFreeKeys.size(); ++i) {
        if (i > 0) {
            out << ", ";
        }
        const auto code = view.recommendedFreeKeys[i];
        out << "\n    {\"dxScanCode\": " << code << ", \"name\": ";
        appendJsonEscaped(
            out, formatKeyCombo(KeyCombo{InputDevice::Keyboard, code, ModifierFlags::None}));
        out << "}";
    }
    if (!view.recommendedFreeKeys.empty()) {
        out << "\n  ";
    }
    out << "],\n";

    out << "  \"conflicts\": [";
    for (std::size_t gi = 0; gi < view.conflictGroups.size(); ++gi) {
        const auto& group = view.conflictGroups[gi];
        if (gi > 0) {
            out << ",";
        }
        out << "\n    {\n";
        out << "      \"keyName\": ";
        appendJsonEscaped(out, formatKeyCombo(group.key));
        out << ",\n";
        out << "      \"dxScanCode\": " << group.key.dxScanCode << ",\n";
        out << "      \"modifiers\": " << static_cast<unsigned int>(group.key.modifiers) << ",\n";
        out << "      \"device\": ";
        appendJsonEscaped(out, ui::deviceLabel(group.key.device));
        out << ",\n";
        out << "      \"highestSeverity\": ";
        appendJsonEscaped(out, ui::severityLabel(group.highestSeverity));
        out << ",\n";
        out << "      \"reasons\": [";
        for (std::size_t ri = 0; ri < group.reasons.size(); ++ri) {
            if (ri > 0) {
                out << ", ";
            }
            appendJsonEscaped(out, group.reasons[ri]);
        }
        out << "],\n";
        out << "      \"entries\": [";
        for (std::size_t ei = 0; ei < group.entries.size(); ++ei) {
            const auto& entry = group.entries[ei];
            if (ei > 0) {
                out << ",";
            }
            out << "\n        {\"modName\": ";
            appendJsonEscaped(out, entry.modName);
            out << ", \"actionName\": ";
            appendJsonEscaped(out, entry.actionName);
            out << ", \"source\": ";
            appendJsonEscaped(out, ui::sourceTypeLabel(entry.source));
            out << ", \"confidence\": ";
            appendJsonEscaped(out, ui::confidenceLabel(entry.confidence));
            out << ", \"scope\": ";
            appendJsonEscaped(out, ui::scopeLabel(entry.scope));
            out << ", \"configPath\": ";
            appendJsonEscaped(out, entry.configPath);
            out << "}";
        }
        if (!group.entries.empty()) {
            out << "\n      ";
        }
        out << "]\n    }";
    }
    if (!view.conflictGroups.empty()) {
        out << "\n  ";
    }
    out << "],\n";

    out << "  \"bindings\": [";
    for (std::size_t bi = 0; bi < view.allBindings.size(); ++bi) {
        const auto& entry = view.allBindings[bi];
        if (bi > 0) {
            out << ",";
        }
        out << "\n    {\"keyName\": ";
        appendJsonEscaped(out, formatKeyCombo(entry.key));
        out << ", \"dxScanCode\": " << entry.key.dxScanCode;
        out << ", \"modifiers\": " << static_cast<unsigned int>(entry.key.modifiers);
        out << ", \"device\": ";
        appendJsonEscaped(out, ui::deviceLabel(entry.key.device));
        out << ", \"modName\": ";
        appendJsonEscaped(out, entry.modName);
        out << ", \"actionName\": ";
        appendJsonEscaped(out, entry.actionName);
        out << ", \"source\": ";
        appendJsonEscaped(out, ui::sourceTypeLabel(entry.source));
        out << ", \"confidence\": ";
        appendJsonEscaped(out, ui::confidenceLabel(entry.confidence));
        out << ", \"scope\": ";
        appendJsonEscaped(out, ui::scopeLabel(entry.scope));
        out << ", \"configPath\": ";
        appendJsonEscaped(out, entry.configPath);
        out << "}";
    }
    if (!view.allBindings.empty()) {
        out << "\n  ";
    }
    out << "]\n";
    out << "}\n";
    return out.str();
}

bool writeTextReport(
    const std::filesystem::path& outputPath,
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata,
    std::string* outError) {
    const auto text = formatTextReport(view, metadata);
    return writeStringToFile(outputPath, text, outError);
}

bool writeJsonReport(
    const std::filesystem::path& outputPath,
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata,
    std::string* outError) {
    const auto json = formatJsonReport(view, metadata);
    return writeStringToFile(outputPath, json, outError);
}

}  // namespace keybind::exporting
