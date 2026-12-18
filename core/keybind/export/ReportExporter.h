#pragma once

#include "keybind/ui/InspectorViewModel.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace keybind::exporting {

struct ReportExportMetadata {
    std::string pluginVersion{"0.1.0"};
    std::string generatedAtIso;
    std::uint64_t snapshotGeneration{0};
};

[[nodiscard]] std::string formatTextReport(
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata = {});

[[nodiscard]] std::string formatJsonReport(
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata = {});

bool writeTextReport(
    const std::filesystem::path& outputPath,
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata = {},
    std::string* outError = nullptr);

bool writeJsonReport(
    const std::filesystem::path& outputPath,
    const ui::InspectorSnapshotView& view,
    const ReportExportMetadata& metadata = {},
    std::string* outError = nullptr);

}  // namespace keybind::exporting
