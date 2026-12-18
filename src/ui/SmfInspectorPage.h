#pragma once

#include "keybind/runtime/KeybindRegistry.h"
#include "runtime/ClassicMcmScanner.h"

#include <filesystem>
#include <functional>

namespace kbi::ui {

struct InspectorUiCallbacks {
    std::function<void()> rescanPassiveAndControls;
    std::function<kbi::runtime::ClassicMcmScanReport()> scanClassicMcm;
    std::filesystem::path exportDirectory;
    std::string pluginVersion{"0.1.0"};
};

class SmfInspectorPage {
public:
    static bool registerUi(
        keybind::runtime::KeybindRegistry& registry,
        InspectorUiCallbacks callbacks);
};

}  // namespace kbi::ui
