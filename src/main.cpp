#include "pch.h"

#include "KeybindInspectorAPI.h"
#include "api/MessagingApiServer.h"
#include "keybind/runtime/KeybindRegistry.h"
#include "keybind/scanners/PassiveScanCoordinator.h"
#include "keybind/scanners/ScannerCommon.h"
#include "runtime/ClassicMcmScanner.h"
#include "runtime/ControlMapScanner.h"
#include "runtime/McmHelperRuntimeResolver.h"
#include "runtime/PapyrusKeyHook.h"
#include "ui/SmfInspectorPage.h"

#include <filesystem>
#include <string>

namespace {

keybind::runtime::KeybindRegistry g_registry;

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

[[nodiscard]] keybind::scanners::PassiveScanEnvironment buildRuntimeScanEnvironment() {
    keybind::scanners::PassiveScanEnvironment env;

    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) != 0) {
        env.gameRootDir = std::filesystem::path(exePath).parent_path();
        env.dataDir = env.gameRootDir / L"Data";
    } else {
        env.dataDir = std::filesystem::path("Data");
    }

    std::error_code ec;
    const auto bundledProfiles =
        env.dataDir / "SKSE" / "Plugins" / "KeybindInspector" / "known_mod_profiles.json";
    const auto flatProfiles = env.dataDir / "SKSE" / "Plugins" / "known_mod_profiles.json";
    if (std::filesystem::exists(bundledProfiles, ec) && !ec) {
        env.profilesJsonPath = bundledProfiles;
    } else if (std::filesystem::exists(flatProfiles, ec) && !ec) {
        env.profilesJsonPath = flatProfiles;
    }

    if (auto* dataHandler = RE::TESDataHandler::GetSingleton()) {
        const auto* mods = dataHandler->GetLoadedMods();
        const auto modCount = dataHandler->GetLoadedModCount();
        if (mods) {
            for (std::uint8_t i = 0; i < modCount; ++i) {
                if (mods[i] && !mods[i]->GetFilename().empty()) {
                    env.activePlugins.insert(
                        keybind::scanners::toLowerAscii(mods[i]->GetFilename()));
                }
            }
        }
        const auto* lightMods = dataHandler->GetLoadedLightMods();
        const auto lightCount = dataHandler->GetLoadedLightModCount();
        if (lightMods) {
            for (std::uint16_t i = 0; i < lightCount; ++i) {
                if (lightMods[i] && !lightMods[i]->GetFilename().empty()) {
                    env.activePlugins.insert(
                        keybind::scanners::toLowerAscii(lightMods[i]->GetFilename()));
                }
            }
        }
    }

    return env;
}

void refreshControlsAndPassiveScan() {
    auto controlEntries = kbi::runtime::scanControlMap();
    const auto controlCount = controlEntries.size();
    g_registry.setControlMapBindings(std::move(controlEntries));

    const auto env = buildRuntimeScanEnvironment();
    keybind::scanners::PassiveScanOptions scanOptions;
    scanOptions.mcmGlobalResolver = [](std::string_view sourceForm) {
        return kbi::runtime::resolveMcmHelperGlobalValue(sourceForm);
    };

    auto passive = keybind::scanners::runPassiveScan(env, scanOptions);
    const auto passiveCount = passive.entries.size();
    for (const auto& warning : passive.diagnostics.warnings) {
        logger::warn("PassiveScan: {}", warning);
    }
    g_registry.setPassiveBindings(std::move(passive.entries));

    logger::info(
        "KeybindInspector scan refreshed: controlMap={}, passive={}",
        controlCount,
        passiveCount);
}

void runInitialBaselineScan() {
    refreshControlsAndPassiveScan();
    const auto hookCount = kbi::runtime::PapyrusKeyHook::install(g_registry);
    logger::info(
        "KeybindInspector baseline ready (papyrusHooks={})",
        hookCount);
}

[[nodiscard]] std::filesystem::path resolveReportExportDirectory() {
    if (auto logDir = SKSE::log::log_directory()) {
        return *logDir;
    }
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) != 0) {
        return std::filesystem::path(exePath).parent_path() / L"Data" / L"SKSE" / L"Plugins";
    }
    return std::filesystem::path("Data/SKSE/Plugins");
}

void onPluginMessage(SKSE::MessagingInterface::Message* msg) {
    if (!msg) {
        return;
    }
    kbi::api::MessagingApiServer::handleMessage(
        msg->sender, msg->type, msg->data, msg->dataLen);
}

void onSKSEMessage(SKSE::MessagingInterface::Message* msg) {
    if (!msg) {
        return;
    }

    switch (msg->type) {
    case SKSE::MessagingInterface::kPostLoad: {
        logger::info(
            "KeybindInspector: kPostLoad (API v{} ready)",
            keybind::api::kInterfaceVersion1);
        kbi::ui::InspectorUiCallbacks uiCallbacks{
            .rescanPassiveAndControls = &refreshControlsAndPassiveScan,
            .scanClassicMcm = []() { return kbi::runtime::scanClassicMcmNow(g_registry); },
            .exportDirectory = resolveReportExportDirectory(),
#ifdef KEYBIND_INSPECTOR_VERSION
            .pluginVersion = KEYBIND_INSPECTOR_VERSION,
#else
            .pluginVersion = "0.1.0",
#endif
        };
        kbi::ui::SmfInspectorPage::registerUi(g_registry, std::move(uiCallbacks));
        break;
    }
    case SKSE::MessagingInterface::kDataLoaded:
        runInitialBaselineScan();
        break;
    case SKSE::MessagingInterface::kPreLoadGame:
    case SKSE::MessagingInterface::kNewGame:
        g_registry.clearPapyrusBindings();
        break;
    case SKSE::MessagingInterface::kPostLoadGame: {
        g_registry.setControlMapBindings(kbi::runtime::scanControlMap());
        const auto wrapped = kbi::runtime::PapyrusKeyHook::install(g_registry);
        if (wrapped > 0) {
            logger::info("KeybindInspector: attached {} late Papyrus key hook(s)", wrapped);
        }
        break;
    }
    default:
        break;
    }
}

}  // namespace

SKSEPluginLoad(const SKSE::LoadInterface* a_skse) {
    SKSE::Init(a_skse);
    setupLogging();

    kbi::api::MessagingApiServer::bindRegistry(&g_registry);

#ifdef KEYBIND_INSPECTOR_VERSION
    logger::info("KeybindInspector v{} loaded", KEYBIND_INSPECTOR_VERSION);
#else
    logger::info("KeybindInspector loaded");
#endif

    if (auto* messaging = SKSE::GetMessagingInterface()) {
        messaging->RegisterListener("SKSE", onSKSEMessage);
        messaging->RegisterListener(nullptr, onPluginMessage);
    } else {
        logger::warn("KeybindInspector: SKSE messaging interface unavailable");
    }

    return true;
}
