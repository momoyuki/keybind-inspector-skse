#include "keybind/scanners/McmHelperScanner.h"

#include "keybind/scanners/SimpleIni.h"
#include "keybind/scanners/SimpleJson.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace keybind::scanners {
namespace {

struct ModConfigMeta {
    std::string modName;
    std::string displayName;
    std::string configDirName;
};

struct KeybindSpec {
    std::string modName;
    std::string displayName;
    std::string id;
    std::string desc;
    std::string sourcePath;
    std::optional<KeyCombo> key;
    ConfidenceLevel confidence{ConfidenceLevel::High};
    bool hasUserOverride{false};
};

[[nodiscard]] std::vector<std::filesystem::path> sortedDirectoryEntries(
    const std::filesystem::path& dir,
    bool directoriesOnly) {
    std::vector<std::filesystem::path> entries;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec) || ec) {
        return entries;
    }
    for (const auto& entry : std::filesystem::directory_iterator(
             dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
        std::error_code entryEc;
        if (directoriesOnly) {
            if (entry.is_directory(entryEc) && !entryEc) {
                entries.push_back(entry.path());
            }
        } else {
            if (entry.is_regular_file(entryEc) && !entryEc) {
                entries.push_back(entry.path());
            }
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return toLowerAscii(pathToUtf8Generic(a.filename())) <
               toLowerAscii(pathToUtf8Generic(b.filename()));
    });
    return entries;
}

[[nodiscard]] std::optional<std::filesystem::path> findChildCaseInsensitive(
    const std::filesystem::path& dir,
    std::string_view expectedName) {
    std::error_code ec;
    const auto direct = dir / pathFromUtf8(expectedName);
    if (std::filesystem::exists(direct, ec) && !ec) {
        return direct;
    }
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec) || ec) {
        return std::nullopt;
    }
    for (const auto& entry : std::filesystem::directory_iterator(
             dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
        const auto name = pathToUtf8Generic(entry.path().filename());
        if (ciEquals(name, expectedName)) {
            return entry.path();
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<std::int64_t> jsonValueToInt(const JsonValue* val) noexcept {
    if (!val) {
        return std::nullopt;
    }
    if (const auto iv = val->asInt()) {
        return iv;
    }
    if (const auto sv = val->asString()) {
        return parseSignedInteger(*sv);
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<KeyCombo> parseJsonKeyField(
    const JsonValue* val,
    std::uint8_t modifiers) noexcept {
    if (!val) {
        return std::nullopt;
    }
    if (const auto iv = val->asInt()) {
        return parseNumericKeyCode(*iv, KeyEncoding::DxScanCode, modifiers);
    }
    if (const auto sv = val->asString()) {
        return parseKeyValue(*sv, KeyEncoding::Auto, modifiers);
    }
    return std::nullopt;
}

[[nodiscard]] std::uint8_t parseModifiersFromJson(const JsonValue& obj) noexcept {
    std::uint8_t mods = ModifierFlags::None;
    if (const auto* modVal = obj.findCaseInsensitive("modifiers")) {
        if (const auto iv = modVal->asInt()) {
            mods = static_cast<std::uint8_t>(static_cast<std::uint32_t>(*iv) & ModifierFlags::Mask);
        } else if (const auto* arr = modVal->asArray()) {
            for (const auto& item : *arr) {
                if (const auto sv = item.asString()) {
                    if (ciEquals(*sv, "shift")) {
                        mods = static_cast<std::uint8_t>(mods | ModifierFlags::Shift);
                    } else if (ciEquals(*sv, "ctrl") || ciEquals(*sv, "control")) {
                        mods = static_cast<std::uint8_t>(mods | ModifierFlags::Ctrl);
                    } else if (ciEquals(*sv, "alt")) {
                        mods = static_cast<std::uint8_t>(mods | ModifierFlags::Alt);
                    }
                }
            }
        } else if (const auto sv = modVal->asString()) {
            if (toLowerAscii(*sv).find("shift") != std::string::npos) {
                mods = static_cast<std::uint8_t>(mods | ModifierFlags::Shift);
            }
            if (toLowerAscii(*sv).find("ctrl") != std::string::npos ||
                toLowerAscii(*sv).find("control") != std::string::npos) {
                mods = static_cast<std::uint8_t>(mods | ModifierFlags::Ctrl);
            }
            if (toLowerAscii(*sv).find("alt") != std::string::npos) {
                mods = static_cast<std::uint8_t>(mods | ModifierFlags::Alt);
            }
        }
    }
    if (const auto* shiftVal = obj.findCaseInsensitive("shift");
        shiftVal && shiftVal->asBool().value_or(false)) {
        mods = static_cast<std::uint8_t>(mods | ModifierFlags::Shift);
    }
    if (const auto* ctrlVal = obj.findCaseInsensitive("ctrl");
        ctrlVal && ctrlVal->asBool().value_or(false)) {
        mods = static_cast<std::uint8_t>(mods | ModifierFlags::Ctrl);
    }
    if (const auto* altVal = obj.findCaseInsensitive("alt");
        altVal && altVal->asBool().value_or(false)) {
        mods = static_cast<std::uint8_t>(mods | ModifierFlags::Alt);
    }
    return mods;
}

void collectKeymapControlsFromJson(
    const JsonValue& node,
    std::vector<const JsonValue*>& outControls) {
    if (const auto* arr = node.asArray()) {
        for (const auto& elem : *arr) {
            collectKeymapControlsFromJson(elem, outControls);
        }
        return;
    }

    const auto* obj = node.asObject();
    if (!obj) {
        return;
    }

    if (const auto* typeVal = node.findCaseInsensitive("type")) {
        if (const auto typeStr = typeVal->asString(); typeStr && ciEquals(*typeStr, "keymap")) {
            outControls.push_back(&node);
        }
    }

    if (const auto* contentVal = node.findCaseInsensitive("content")) {
        collectKeymapControlsFromJson(*contentVal, outControls);
    }
    if (const auto* pagesVal = node.findCaseInsensitive("pages")) {
        collectKeymapControlsFromJson(*pagesVal, outControls);
    }
}

[[nodiscard]] std::optional<IniDocument> loadIniCached(
    const std::filesystem::path& path,
    std::uintmax_t maxBytes,
    std::unordered_map<std::string, std::optional<IniDocument>>& cache,
    PassiveScanDiagnostics& diag) {
    const auto key = toLowerAscii(pathToUtf8Generic(path.lexically_normal()));
    if (const auto it = cache.find(key); it != cache.end()) {
        return it->second;
    }

    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        cache.emplace(key, std::nullopt);
        return std::nullopt;
    }

    std::string err;
    const auto text = readTextFileLimited(path, maxBytes, &err);
    if (!text) {
        ++diag.filesSkipped;
        diag.warnings.push_back("MCM Helper INI skipped (" + pathToUtf8Generic(path) + "): " + err);
        cache.emplace(key, std::nullopt);
        return std::nullopt;
    }

    ++diag.filesScanned;
    IniDocument doc = parseIni(*text);
    cache.emplace(key, doc);
    return doc;
}

[[nodiscard]] std::pair<std::string, std::string> splitSettingId(std::string_view id) {
    const auto colon = id.find(':');
    if (colon == std::string_view::npos) {
        return {std::string(trimAscii(id)), {}};
    }
    return {
        std::string(trimAscii(id.substr(0, colon))),
        std::string(trimAscii(id.substr(colon + 1))),
    };
}

}  // namespace

PassiveScanResult scanMcmHelper(
    const PassiveScanEnvironment& env,
    const McmHelperGlobalResolver& globalResolver) {
    PassiveScanResult result;
    if (env.dataDir.empty()) {
        return result;
    }

    const auto mcmRoot = findChildCaseInsensitive(env.dataDir, "MCM");
    if (!mcmRoot) {
        return result;
    }

    const auto configRoot = findChildCaseInsensitive(*mcmRoot, "Config");
    const auto settingsRoot = findChildCaseInsensitive(*mcmRoot, "Settings");

    std::unordered_map<std::string, std::optional<IniDocument>> iniCache;
    std::unordered_map<std::string, ModConfigMeta> modMetaByLowerName;

    // 1. Scan Data/MCM/Config/*/config.json
    if (configRoot) {
        for (const auto& modDir : sortedDirectoryEntries(*configRoot, true)) {
            const auto modDirName = pathToUtf8Generic(modDir.filename());
            ModConfigMeta meta{
                .modName = modDirName,
                .displayName = modDirName,
                .configDirName = modDirName,
            };

            const auto configJsonPath = findChildCaseInsensitive(modDir, "config.json");
            if (!configJsonPath) {
                modMetaByLowerName.try_emplace(toLowerAscii(meta.modName), meta);
                continue;
            }

            std::string readErr;
            const auto text = readTextFileLimited(*configJsonPath, env.maxConfigFileBytes, &readErr);
            if (!text) {
                ++result.diagnostics.filesSkipped;
                result.diagnostics.warnings.push_back(
                    "MCM Helper config skipped (" +
                    normalizePathForDisplay(*configJsonPath, env.dataDir) + "): " + readErr);
                continue;
            }

            std::string jsonErr;
            const auto root = parseJson(*text, &jsonErr);
            ++result.diagnostics.filesScanned;
            if (!root || !root->isObject()) {
                result.diagnostics.warnings.push_back(
                    "Malformed MCM Helper config (" +
                    normalizePathForDisplay(*configJsonPath, env.dataDir) + "): " + jsonErr);
                continue;
            }

            if (const auto* mn = root->findCaseInsensitive("modName"); mn && mn->asString()) {
                const auto trimmed = trimAscii(*mn->asString());
                if (!trimmed.empty()) {
                    meta.modName = std::string(trimmed);
                }
            }
            if (const auto* dn = root->findCaseInsensitive("displayName"); dn && dn->asString()) {
                const auto trimmed = trimAscii(*dn->asString());
                if (!trimmed.empty()) {
                    meta.displayName = std::string(trimmed);
                }
            } else {
                meta.displayName = meta.modName;
            }

            modMetaByLowerName[toLowerAscii(meta.modName)] = meta;
            modMetaByLowerName.try_emplace(toLowerAscii(modDirName), meta);

            std::vector<const JsonValue*> controls;
            collectKeymapControlsFromJson(*root, controls);

            // Candidate INI paths for ModSettingInt precedence:
            //   1. Data/MCM/Settings/<modName>.ini (and <modDir>.ini if distinct)
            //   2. Data/MCM/Config/<modDir>/settings.ini
            std::vector<std::filesystem::path> iniCandidates;
            if (settingsRoot) {
                if (const auto p = findChildCaseInsensitive(*settingsRoot, meta.modName + ".ini")) {
                    iniCandidates.push_back(*p);
                }
                if (!ciEquals(meta.modName, modDirName)) {
                    if (const auto p = findChildCaseInsensitive(*settingsRoot, modDirName + ".ini")) {
                        iniCandidates.push_back(*p);
                    }
                }
            }
            if (const auto p = findChildCaseInsensitive(modDir, "settings.ini")) {
                iniCandidates.push_back(*p);
            }

            std::size_t controlIndex = 0;
            for (const JsonValue* ctrl : controls) {
                ++controlIndex;
                std::string idAttr;
                if (const auto* idVal = ctrl->findCaseInsensitive("id"); idVal && idVal->asString()) {
                    idAttr = std::string(trimAscii(*idVal->asString()));
                }

                std::string actionName = idAttr;
                if (const auto* textVal = ctrl->findCaseInsensitive("text");
                    textVal && textVal->asString()) {
                    const auto t = trimAscii(*textVal->asString());
                    if (!t.empty()) {
                        actionName = std::string(t);
                    }
                }
                if (actionName.empty()) {
                    actionName = "Keymap #" + std::to_string(controlIndex);
                }

                const JsonValue* valueOptions = ctrl->findCaseInsensitive("valueOptions");
                const JsonValue* sourceTypeVal =
                    valueOptions ? valueOptions->findCaseInsensitive("sourceType") : nullptr;
                if (!sourceTypeVal) {
                    sourceTypeVal = ctrl->findCaseInsensitive("sourceType");
                }
                std::string sourceType = "ModSettingInt";
                if (sourceTypeVal && sourceTypeVal->asString()) {
                    const auto s = trimAscii(*sourceTypeVal->asString());
                    if (!s.empty()) {
                        sourceType = std::string(s);
                    }
                }

                const JsonValue* defaultVal =
                    valueOptions ? valueOptions->findCaseInsensitive("defaultValue") : nullptr;
                if (!defaultVal) {
                    defaultVal = ctrl->findCaseInsensitive("defaultValue");
                }

                const JsonValue* sourceFormVal =
                    valueOptions ? valueOptions->findCaseInsensitive("sourceForm") : nullptr;
                if (!sourceFormVal) {
                    sourceFormVal = ctrl->findCaseInsensitive("sourceForm");
                }

                std::optional<KeyCombo> resolvedKey;
                ConfidenceLevel confidence = ConfidenceLevel::High;
                std::string resolvedConfigPath =
                    normalizePathForDisplay(*configJsonPath, env.dataDir);
                bool explicitlyUnbound = false;

                if (ciEquals(sourceType, "ModSettingInt")) {
                    const auto [settingKey, sectionName] = splitSettingId(idAttr);
                    if (!settingKey.empty()) {
                        for (const auto& iniPath : iniCandidates) {
                            const auto iniDoc = loadIniCached(
                                iniPath, env.maxConfigFileBytes, iniCache, result.diagnostics);
                            if (!iniDoc) {
                                continue;
                            }
                            if (const auto rawVal = iniDoc->get(sectionName, settingKey)) {
                                resolvedConfigPath = normalizePathForDisplay(iniPath, env.dataDir);
                                confidence = ConfidenceLevel::Exact;
                                if (const auto num = parseSignedInteger(*rawVal)) {
                                    if (*num <= 0) {
                                        explicitlyUnbound = true;
                                    } else {
                                        resolvedKey =
                                            parseNumericKeyCode(*num, KeyEncoding::DxScanCode);
                                    }
                                } else {
                                    resolvedKey = parseKeyValue(*rawVal, KeyEncoding::Auto);
                                    if (!resolvedKey) {
                                        explicitlyUnbound = true;
                                    }
                                }
                                break;
                            }
                        }
                    }

                    if (!explicitlyUnbound && !resolvedKey && defaultVal) {
                        resolvedKey = parseJsonKeyField(defaultVal, ModifierFlags::None);
                        confidence = ConfidenceLevel::High;
                    }
                } else if (ciEquals(sourceType, "GlobalValue")) {
                    bool resolvedFromRuntime = false;
                    if (globalResolver && sourceFormVal && sourceFormVal->asString()) {
                        if (const auto runtimeCode = globalResolver(*sourceFormVal->asString())) {
                            resolvedFromRuntime = true;
                            if (*runtimeCode > 0) {
                                resolvedKey = parseNumericKeyCode(
                                    static_cast<std::int64_t>(*runtimeCode),
                                    KeyEncoding::DxScanCode);
                                confidence = ConfidenceLevel::Exact;
                            } else {
                                explicitlyUnbound = true;
                            }
                        }
                    }
                    if (!resolvedFromRuntime && !explicitlyUnbound && defaultVal) {
                        resolvedKey = parseJsonKeyField(defaultVal, ModifierFlags::None);
                        confidence = ConfidenceLevel::High;
                    }
                } else {
                    if (defaultVal) {
                        resolvedKey = parseJsonKeyField(defaultVal, ModifierFlags::None);
                        confidence = ConfidenceLevel::High;
                    }
                }

                if (explicitlyUnbound || !resolvedKey || !resolvedKey->isBound()) {
                    continue;
                }

                const std::string idSuffix = idAttr.empty()
                                                 ? ("idx_" + std::to_string(controlIndex))
                                                 : toLowerAscii(idAttr);
                result.entries.push_back(KeyBindingEntry{
                    .id = "mcm_helper:config:" + toLowerAscii(meta.modName) + ":" + idSuffix,
                    .modName = meta.displayName,
                    .actionName = actionName,
                    .key = *resolvedKey,
                    .source = KeySourceType::McmHelper,
                    .confidence = confidence,
                    .scope = InputContextScope::Gameplay,
                    .configPath = resolvedConfigPath,
                    .configKey = idAttr,
                    .disabled = false,
                });
            }
        }
    }

    // 2. Scan Data/MCM/Config/*/keybinds.json and Data/MCM/Settings/keybinds.json
    // Map keyed by (lower(modName), lower(id)) so Settings/keybinds.json cleanly overrides/unbinds.
    std::map<std::pair<std::string, std::string>, KeybindSpec> keybindSpecs;

    if (configRoot) {
        for (const auto& modDir : sortedDirectoryEntries(*configRoot, true)) {
            const auto keybindsPath = findChildCaseInsensitive(modDir, "keybinds.json");
            if (!keybindsPath) {
                continue;
            }
            std::string readErr;
            const auto text = readTextFileLimited(*keybindsPath, env.maxConfigFileBytes, &readErr);
            if (!text) {
                ++result.diagnostics.filesSkipped;
                result.diagnostics.warnings.push_back(
                    "MCM Helper keybinds.json skipped (" +
                    normalizePathForDisplay(*keybindsPath, env.dataDir) + "): " + readErr);
                continue;
            }
            std::string jsonErr;
            const auto root = parseJson(*text, &jsonErr);
            ++result.diagnostics.filesScanned;
            if (!root || !root->isObject()) {
                result.diagnostics.warnings.push_back(
                    "Malformed MCM Helper keybinds.json (" +
                    normalizePathForDisplay(*keybindsPath, env.dataDir) + "): " + jsonErr);
                continue;
            }

            std::string modName = pathToUtf8Generic(modDir.filename());
            if (const auto* mn = root->findCaseInsensitive("modName"); mn && mn->asString()) {
                const auto trimmed = trimAscii(*mn->asString());
                if (!trimmed.empty()) {
                    modName = std::string(trimmed);
                }
            }

            std::string displayName = modName;
            if (const auto it = modMetaByLowerName.find(toLowerAscii(modName));
                it != modMetaByLowerName.end()) {
                displayName = it->second.displayName;
            } else if (const auto dirIt =
                           modMetaByLowerName.find(toLowerAscii(pathToUtf8Generic(modDir.filename())));
                       dirIt != modMetaByLowerName.end()) {
                displayName = dirIt->second.displayName;
            }

            const auto* keybindsVal = root->findCaseInsensitive("keybinds");
            const auto* arr = keybindsVal ? keybindsVal->asArray() : nullptr;
            if (!arr) {
                continue;
            }

            for (const auto& item : *arr) {
                if (!item.isObject()) {
                    continue;
                }
                const auto* idVal = item.findCaseInsensitive("id");
                if (!idVal || !idVal->asString()) {
                    continue;
                }
                const auto id = std::string(trimAscii(*idVal->asString()));
                if (id.empty()) {
                    continue;
                }

                std::string desc = id;
                if (const auto* descVal = item.findCaseInsensitive("desc");
                    descVal && descVal->asString()) {
                    const auto d = trimAscii(*descVal->asString());
                    if (!d.empty()) {
                        desc = std::string(d);
                    }
                } else if (const auto* nameVal = item.findCaseInsensitive("name");
                           nameVal && nameVal->asString()) {
                    const auto n = trimAscii(*nameVal->asString());
                    if (!n.empty()) {
                        desc = std::string(n);
                    }
                }

                const auto mods = parseModifiersFromJson(item);
                const JsonValue* codeVal = item.findCaseInsensitive("keycode");
                if (!codeVal) {
                    codeVal = item.findCaseInsensitive("defaultKeycode");
                }
                if (!codeVal) {
                    codeVal = item.findCaseInsensitive("defaultValue");
                }

                const auto key = parseJsonKeyField(codeVal, mods);
                keybindSpecs[{toLowerAscii(modName), toLowerAscii(id)}] = KeybindSpec{
                    .modName = modName,
                    .displayName = displayName,
                    .id = id,
                    .desc = desc,
                    .sourcePath = normalizePathForDisplay(*keybindsPath, env.dataDir),
                    .key = key,
                    .confidence = ConfidenceLevel::High,
                    .hasUserOverride = false,
                };
            }
        }
    }

    if (settingsRoot) {
        if (const auto userKeybindsPath = findChildCaseInsensitive(*settingsRoot, "keybinds.json")) {
            std::string readErr;
            const auto text =
                readTextFileLimited(*userKeybindsPath, env.maxConfigFileBytes, &readErr);
            if (!text) {
                ++result.diagnostics.filesSkipped;
                result.diagnostics.warnings.push_back(
                    "MCM Helper user keybinds.json skipped (" +
                    normalizePathForDisplay(*userKeybindsPath, env.dataDir) + "): " + readErr);
            } else {
                std::string jsonErr;
                const auto root = parseJson(*text, &jsonErr);
                ++result.diagnostics.filesScanned;
                if (!root) {
                    result.diagnostics.warnings.push_back(
                        "Malformed MCM Helper user keybinds.json (" +
                        normalizePathForDisplay(*userKeybindsPath, env.dataDir) + "): " + jsonErr);
                } else {
                    const JsonValue::ArrayType* arr = root->asArray();
                    if (!arr && root->isObject()) {
                        if (const auto* kb = root->findCaseInsensitive("keybinds")) {
                            arr = kb->asArray();
                        }
                    }
                    if (arr) {
                        const auto displayPath =
                            normalizePathForDisplay(*userKeybindsPath, env.dataDir);
                        for (const auto& item : *arr) {
                            if (!item.isObject()) {
                                continue;
                            }
                            const auto* mn = item.findCaseInsensitive("modName");
                            const auto* idVal = item.findCaseInsensitive("id");
                            if (!mn || !mn->asString() || !idVal || !idVal->asString()) {
                                continue;
                            }
                            const auto modName = std::string(trimAscii(*mn->asString()));
                            const auto id = std::string(trimAscii(*idVal->asString()));
                            if (modName.empty() || id.empty()) {
                                continue;
                            }

                            const auto mapKey =
                                std::make_pair(toLowerAscii(modName), toLowerAscii(id));
                            auto it = keybindSpecs.find(mapKey);

                            std::string displayName = modName;
                            if (const auto metaIt = modMetaByLowerName.find(mapKey.first);
                                metaIt != modMetaByLowerName.end()) {
                                displayName = metaIt->second.displayName;
                            } else if (it != keybindSpecs.end()) {
                                displayName = it->second.displayName;
                            }

                            std::string desc = (it != keybindSpecs.end()) ? it->second.desc : id;
                            if (const auto* descVal = item.findCaseInsensitive("desc");
                                descVal && descVal->asString()) {
                                const auto d = trimAscii(*descVal->asString());
                                if (!d.empty()) {
                                    desc = std::string(d);
                                }
                            }

                            const auto mods = parseModifiersFromJson(item);
                            const auto* codeVal = item.findCaseInsensitive("keycode");
                            std::optional<KeyCombo> key;
                            if (const auto intCode = jsonValueToInt(codeVal)) {
                                if (*intCode > 0) {
                                    key = parseNumericKeyCode(
                                        *intCode, KeyEncoding::DxScanCode, mods);
                                }
                            } else {
                                key = parseJsonKeyField(codeVal, mods);
                            }

                            keybindSpecs[mapKey] = KeybindSpec{
                                .modName = modName,
                                .displayName = displayName,
                                .id = id,
                                .desc = desc,
                                .sourcePath = displayPath,
                                .key = key,
                                .confidence = ConfidenceLevel::Exact,
                                .hasUserOverride = true,
                            };
                        }
                    }
                }
            }
        }
    }

    for (const auto& [mapKey, spec] : keybindSpecs) {
        if (!spec.key || !spec.key->isBound()) {
            continue;
        }
        result.entries.push_back(KeyBindingEntry{
            .id = "mcm_helper:keybind:" + mapKey.first + ":" + mapKey.second,
            .modName = spec.displayName,
            .actionName = spec.desc,
            .key = *spec.key,
            .source = KeySourceType::McmHelper,
            .confidence = spec.confidence,
            .scope = InputContextScope::Gameplay,
            .configPath = spec.sourcePath,
            .configKey = spec.id,
            .disabled = false,
        });
    }

    return result;
}

}  // namespace keybind::scanners
