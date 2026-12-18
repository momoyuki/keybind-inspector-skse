#pragma once

#include "keybind/runtime/KeybindRegistry.h"

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace kbi::runtime {

enum class ClassicMcmScanStatus : std::uint8_t {
    Completed = 0,
    AbortedMenuOpen = 1,
    TimedOut = 2,
    SkyUiNotFound = 3,
    AlreadyRunning = 4,
};

struct ClassicMcmScanOptions {
    std::chrono::milliseconds timeout{1500};
    bool abortIfJournalOpen{true};
};

struct ClassicMcmScanReport {
    ClassicMcmScanStatus status{ClassicMcmScanStatus::Completed};
    std::size_t questsVisited{0};
    std::size_t mcmScriptsFound{0};
    std::size_t bindingsFound{0};
    std::chrono::milliseconds elapsed{0};
};

[[nodiscard]] ClassicMcmScanReport scanClassicMcmNow(
    keybind::runtime::KeybindRegistry& registry,
    const ClassicMcmScanOptions& options = {});

}  // namespace kbi::runtime
