#include "pch.h"

#include "KeybindInspectorAPI.h"
#include "keybind/KeyCode.h"

namespace {

void setupLogging() {
    std::filesystem::path logPath;
    if (auto logDir = SKSE::log::log_directory()) {
        std::error_code ec;
        std::filesystem::create_directories(*logDir, ec);
        if (!ec) {
            logPath = *logDir / "KeybindInspector.log";
        }
    }
    if (logPath.empty()) {
        wchar_t exePath[MAX_PATH] = {};
        if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) != 0) {
            auto dir =
                std::filesystem::path(exePath).parent_path() / L"Data" / L"SKSE" / L"Plugins";
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            logPath = dir / "KeybindInspector.log";
        }
    }
    if (logPath.empty()) {
        return;
    }

    auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logPath.string(), true);
    auto log = std::make_shared<spdlog::logger>("KeybindInspector", std::move(sink));
    log->set_level(spdlog::level::info);
    log->flush_on(spdlog::level::err);
    spdlog::set_default_logger(std::move(log));
}

void onSKSEMessage(SKSE::MessagingInterface::Message* msg) {
    if (!msg) {
        return;
    }

    switch (msg->type) {
    case SKSE::MessagingInterface::kPostLoad:
        logger::info("KeybindInspector: kPostLoad received (API v{})",
            keybind::api::kInterfaceVersion1);
        break;
    case SKSE::MessagingInterface::kDataLoaded:
        logger::info("KeybindInspector: kDataLoaded received (core ready, sample={})",
            keybind::formatKeyCombo(keybind::KeyCombo{
                keybind::InputDevice::Keyboard, 0x3F, keybind::ModifierFlags::None}));
        break;
    default:
        break;
    }
}

}  // namespace

SKSEPluginLoad(const SKSE::LoadInterface* a_skse) {
    SKSE::Init(a_skse);
    setupLogging();

#ifdef KEYBIND_INSPECTOR_VERSION
    logger::info("KeybindInspector v{} loaded", KEYBIND_INSPECTOR_VERSION);
#else
    logger::info("KeybindInspector loaded");
#endif

    if (auto* messaging = SKSE::GetMessagingInterface()) {
        messaging->RegisterListener("SKSE", onSKSEMessage);
    } else {
        logger::warn("KeybindInspector: SKSE messaging interface unavailable");
    }

    return true;
}
