#include "pch.h"

#include "runtime/ClassicMcmScanner.h"

#include "keybind/KeyCode.h"
#include "keybind/scanners/ScannerCommon.h"

#include <atomic>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace kbi::runtime {
namespace {

std::atomic_bool g_classicMcmScanActive{false};

[[nodiscard]] bool isJournalOrModalMenuOpen() {
    auto* ui = RE::UI::GetSingleton();
    if (!ui) {
        return false;
    }
    return ui->IsMenuOpen(RE::JournalMenu::MENU_NAME) || ui->IsModalMenuOpen();
}

[[nodiscard]] bool inheritsFromSkiConfigBase(const RE::BSScript::ObjectTypeInfo* info) noexcept {
    for (const auto* cur = info; cur != nullptr; cur = cur->GetParent()) {
        const char* name = cur->GetName();
        if (name && _stricmp(name, "SKI_ConfigBase") == 0) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool isLikelyKeyVariableName(std::string_view name) {
    if (name.empty()) {
        return false;
    }
    if (name.size() >= 2 && name[0] == 'b' &&
        std::isupper(static_cast<unsigned char>(name[1])) != 0) {
        return false;
    }

    const auto norm = keybind::scanners::normalizeIdentifier(name);
    if (norm.empty()) {
        return false;
    }

    static constexpr std::string_view kExcluded[] = {
        "keyrepeat", "keydelay", "keycount", "maxkey",   "numkey",
        "keycolor",  "keyscale", "keysize",  "keylabel", "keyname",
        "enable",    "version",  "page",     "oid",      "slider",
    };
    for (const auto ex : kExcluded) {
        if (norm.find(ex) != std::string::npos) {
            return false;
        }
    }

    return norm.ends_with("key") || norm.ends_with("hotkey") ||
           norm.ends_with("keycode") || norm.ends_with("keybind") ||
           norm.ends_with("scancode") || norm.find("hotkey") != std::string::npos ||
           norm.find("keycode") != std::string::npos ||
           norm.find("keybind") != std::string::npos;
}

[[nodiscard]] std::string resolveQuestModName(
    const RE::TESQuest* quest,
    const RE::BSScript::Object* obj,
    std::string& outConfigPath) {
    if (obj) {
        if (const auto* modNameVar = obj->GetProperty("ModName");
            modNameVar && modNameVar->IsString()) {
            const auto sv = keybind::scanners::trimAscii(modNameVar->GetString());
            if (!sv.empty()) {
                return std::string(sv);
            }
        }
    }

    if (quest) {
        if (const auto* file = quest->GetFile(0); file && !file->GetFilename().empty()) {
            outConfigPath = std::string(file->GetFilename());
            return keybind::scanners::pathToUtf8Generic(
                keybind::scanners::pathFromUtf8(outConfigPath).stem());
        }
        if (quest->GetName() && quest->GetName()[0] != '\0') {
            return quest->GetName();
        }
        if (const char* edid = quest->GetFormEditorID(); edid && edid[0] != '\0') {
            return edid;
        }
    }
    return "SkyUI MCM";
}

void collectIntKeyVariables(
    const RE::BSScript::Object* obj,
    const RE::TESQuest* quest,
    const std::string& modName,
    const std::string& configPath,
    std::vector<keybind::KeyBindingEntry>& outEntries) {
    if (!obj) {
        return;
    }

    const auto* typeInfo = obj->GetTypeInfo();
    if (!typeInfo) {
        return;
    }

    for (const auto* cur = typeInfo; cur != nullptr; cur = cur->GetParent()) {
        if (const char* curName = cur->GetName();
            curName && _stricmp(curName, "SKI_ConfigBase") == 0) {
            break;
        }
        if (!cur->IsLinkedValid()) {
            continue;
        }
        const auto* vars = cur->GetVariableIter();
        const auto varCount = cur->GetNumVariables();
        if (!vars) {
            continue;
        }
        for (std::uint32_t i = 0; i < varCount; ++i) {
            const auto& varInfo = vars[i];
            if (!varInfo.name.c_str() || !isLikelyKeyVariableName(varInfo.name.c_str())) {
                continue;
            }
            const auto* val = obj->GetVariable(varInfo.name);
            if (!val || !val->IsInt()) {
                continue;
            }
            const std::int32_t rawCode = val->GetSInt();
            // Exclude 0 and 1 (boolean-like) from heuristic VM variable scan.
            if (rawCode < 2 || rawCode > 281) {
                continue;
            }
            const auto scanCode = static_cast<std::uint32_t>(rawCode);
            if (!keybind::findByDxScanCode(scanCode)) {
                continue;
            }

            const std::string varName(varInfo.name.c_str());
            const std::string questTag =
                quest ? std::to_string(quest->GetFormID()) : std::string("0");
            outEntries.push_back(keybind::KeyBindingEntry{
                .id = "classic_mcm:" + questTag + ":" + keybind::scanners::toLowerAscii(varName),
                .modName = modName,
                .actionName = varName,
                .key =
                    keybind::KeyCombo{
                        .device = keybind::deviceFromDxScanCode(scanCode),
                        .dxScanCode = scanCode,
                        .modifiers = keybind::ModifierFlags::None,
                    },
                .source = keybind::KeySourceType::SkyUiMcm,
                .confidence = keybind::ConfidenceLevel::High,
                .scope = keybind::InputContextScope::Gameplay,
                .configPath = configPath.empty() ? "SkyUI Classic MCM" : configPath,
                .configKey = varName,
                .disabled = false,
            });
        }
    }
}

}  // namespace

ClassicMcmScanReport scanClassicMcmNow(
    keybind::runtime::KeybindRegistry& registry,
    const ClassicMcmScanOptions& options) {
    ClassicMcmScanReport report;
    if (g_classicMcmScanActive.exchange(true, std::memory_order_acq_rel)) {
        report.status = ClassicMcmScanStatus::AlreadyRunning;
        return report;
    }

    struct ActiveGuard {
        ~ActiveGuard() {
            g_classicMcmScanActive.store(false, std::memory_order_release);
        }
    } guard;

    const auto start = std::chrono::steady_clock::now();
    auto finalizeElapsed = [&]() {
        report.elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start);
    };

    if (options.abortIfJournalOpen && isJournalOrModalMenuOpen()) {
        report.status = ClassicMcmScanStatus::AbortedMenuOpen;
        finalizeElapsed();
        return report;
    }

    auto* dataHandler = RE::TESDataHandler::GetSingleton();
    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
    if (!dataHandler || !vm) {
        report.status = ClassicMcmScanStatus::SkyUiNotFound;
        finalizeElapsed();
        return report;
    }

    auto* policy = vm->GetObjectHandlePolicy1();
    if (!policy) {
        report.status = ClassicMcmScanStatus::SkyUiNotFound;
        finalizeElapsed();
        return report;
    }

    {
        RE::BSSpinLockGuard typeLock(vm->typeInfoLock);
        const auto skyUiIt = vm->objectTypeMap.find(RE::BSFixedString("SKI_ConfigBase"));
        if (skyUiIt == vm->objectTypeMap.end()) {
            report.status = ClassicMcmScanStatus::SkyUiNotFound;
            finalizeElapsed();
            return report;
        }
    }

    std::vector<keybind::KeyBindingEntry> entries;
    const auto& quests = dataHandler->GetFormArray<RE::TESQuest>();

    for (const auto* quest : quests) {
        if (options.abortIfJournalOpen && isJournalOrModalMenuOpen()) {
            report.status = ClassicMcmScanStatus::AbortedMenuOpen;
            finalizeElapsed();
            return report;
        }
        if (std::chrono::steady_clock::now() - start >= options.timeout) {
            report.status = ClassicMcmScanStatus::TimedOut;
            finalizeElapsed();
            return report;
        }

        if (!quest) {
            continue;
        }
        ++report.questsVisited;

        const RE::VMHandle handle =
            policy->GetHandleForObject(RE::TESQuest::FORMTYPE, quest);
        if (handle == policy->EmptyHandle()) {
            continue;
        }

        std::vector<RE::BSTSmartPointer<RE::BSScript::Object>> matchingObjects;
        {
            RE::BSSpinLockGuard scriptLock(vm->attachedScriptsLock);
            const auto it = vm->attachedScripts.find(handle);
            if (it == vm->attachedScripts.end()) {
                continue;
            }
            for (const auto& attached : it->second) {
                if (attached && inheritsFromSkiConfigBase(attached->GetTypeInfo())) {
                    matchingObjects.emplace_back(attached.get());
                }
            }
        }

        for (const auto& obj : matchingObjects) {
            ++report.mcmScriptsFound;
            std::string configPath;
            if (const auto* file = quest->GetFile(0); file && !file->GetFilename().empty()) {
                configPath = std::string(file->GetFilename());
            }
            const std::string modName = resolveQuestModName(quest, obj.get(), configPath);
            collectIntKeyVariables(obj.get(), quest, modName, configPath, entries);
        }
    }

    report.bindingsFound = entries.size();
    registry.setClassicMcmBindings(std::move(entries));
    report.status = ClassicMcmScanStatus::Completed;
    finalizeElapsed();
    return report;
}

}  // namespace kbi::runtime
