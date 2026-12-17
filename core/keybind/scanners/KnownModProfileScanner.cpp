#include "keybind/scanners/KnownModProfileScanner.h"

#include "keybind/scanners/SimpleIni.h"
#include "keybind/scanners/SimpleJson.h"

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_set>

namespace keybind::scanners {
namespace {

[[nodiscard]] std::unordered_set<std::string> collectEffectiveActiveItems(
    const PassiveScanEnvironment& env) {
    std::unordered_set<std::string> active;
    for (const auto& dll : env.activeDlls) {
        const auto lower = toLowerAscii(trimAscii(dll));
        if (!lower.empty()) {
            active.insert(lower);
            const std::filesystem::path p(lower);
            active.insert(toLowerAscii(p.stem().generic_string()));
        }
    }
    for (const auto& plugin : env.activePlugins) {
        const auto lower = toLowerAscii(trimAscii(plugin));
        if (!lower.empty()) {
            active.insert(lower);
            const std::filesystem::path p(lower);
            active.insert(toLowerAscii(p.stem().generic_string()));
        }
    }

    if (env.activeDlls.empty() && !env.dataDir.empty()) {
        const auto pluginsDir = env.dataDir / "SKSE" / "Plugins";
        std::error_code ec;
        if (std::filesystem::exists(pluginsDir, ec) &&
            std::filesystem::is_directory(pluginsDir, ec) && !ec) {
            for (const auto& entry : std::filesystem::directory_iterator(
                     pluginsDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
                std::error_code fEc;
                if (!entry.is_regular_file(fEc) || fEc) {
                    continue;
                }
                if (ciEquals(entry.path().extension().generic_string(), ".dll")) {
                    active.insert(toLowerAscii(entry.path().filename().generic_string()));
                    active.insert(toLowerAscii(entry.path().stem().generic_string()));
                }
            }
        }
    }
    return active;
}

[[nodiscard]] bool isProfileActive(
    const ModProfile& profile,
    const PassiveScanEnvironment& env,
    const std::unordered_set<std::string>& effectiveActive) {
    if (!env.enforceActiveModFilter || profile.activeMarkers.empty() || effectiveActive.empty()) {
        return true;
    }
    for (const auto& marker : profile.activeMarkers) {
        const auto lower = toLowerAscii(trimAscii(marker));
        const auto stem = toLowerAscii(std::filesystem::path(lower).stem().generic_string());
        if (effectiveActive.contains(lower) || effectiveActive.contains(stem)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::optional<std::filesystem::path> resolveRelativePathCaseInsensitive(
    const std::filesystem::path& baseDir,
    std::string_view relativePath) {
    if (baseDir.empty() || relativePath.empty()) {
        return std::nullopt;
    }
    std::error_code ec;
    const auto rel = std::filesystem::path(relativePath);
    const auto direct = baseDir / rel;
    if (std::filesystem::exists(direct, ec) && !ec) {
        return direct;
    }

    std::filesystem::path current = baseDir;
    for (const auto& part : rel) {
        if (part.empty() || part == ".") {
            continue;
        }
        const auto nextDirect = current / part;
        if (std::filesystem::exists(nextDirect, ec) && !ec) {
            current = nextDirect;
            continue;
        }
        if (!std::filesystem::exists(current, ec) || !std::filesystem::is_directory(current, ec) ||
            ec) {
            return std::nullopt;
        }
        bool matched = false;
        const auto expected = part.generic_string();
        for (const auto& entry : std::filesystem::directory_iterator(
                 current, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ciEquals(entry.path().filename().generic_string(), expected)) {
                current = entry.path();
                matched = true;
                break;
            }
        }
        if (!matched) {
            return std::nullopt;
        }
    }
    if (std::filesystem::exists(current, ec) && !ec) {
        return current;
    }
    return std::nullopt;
}

[[nodiscard]] std::uint8_t extractModifierFromRaw(
    std::string_view raw,
    KeyEncoding encoding) noexcept {
    const auto trimmed = trimAscii(raw);
    if (trimmed.empty() || trimmed == "0" || trimmed == "-1" ||
        ciEquals(trimmed, "none") || ciEquals(trimmed, "false")) {
        return ModifierFlags::None;
    }

    if (const auto num = parseSignedInteger(trimmed); num && *num > 0) {
        if (encoding == KeyEncoding::Win32Vk) {
            return modifierFlagFromWin32Vk(static_cast<std::uint32_t>(*num));
        }
        if (const auto scanMod = modifierFlagFromScanCode(static_cast<std::uint32_t>(*num));
            scanMod != ModifierFlags::None) {
            return scanMod;
        }
        return modifierFlagFromWin32Vk(static_cast<std::uint32_t>(*num));
    }

    const auto lower = toLowerAscii(trimmed);
    std::uint8_t flags = ModifierFlags::None;
    if (lower.find("shift") != std::string::npos) {
        flags = static_cast<std::uint8_t>(flags | ModifierFlags::Shift);
    }
    if (lower.find("ctrl") != std::string::npos || lower.find("control") != std::string::npos) {
        flags = static_cast<std::uint8_t>(flags | ModifierFlags::Ctrl);
    }
    if (lower.find("alt") != std::string::npos) {
        flags = static_cast<std::uint8_t>(flags | ModifierFlags::Alt);
    }
    return flags;
}

[[nodiscard]] std::optional<std::string> jsonScalarToString(const JsonValue* val) {
    if (!val) {
        return std::nullopt;
    }
    if (const auto sv = val->asString()) {
        return std::string(*sv);
    }
    if (const auto iv = val->asInt()) {
        return std::to_string(*iv);
    }
    return std::nullopt;
}

}  // namespace

bool loadKnownModProfilesFromJson(
    std::string_view jsonText,
    std::vector<ModProfile>& outProfiles,
    std::string* outError) {
    outProfiles.clear();
    std::string jsonErr;
    const auto root = parseJson(jsonText, &jsonErr);
    if (!root || !root->isObject()) {
        if (outError) {
            *outError = jsonErr.empty() ? "Expected root JSON object" : jsonErr;
        }
        return false;
    }

    const auto* profilesVal = root->findCaseInsensitive("profiles");
    const auto* arr = profilesVal ? profilesVal->asArray() : nullptr;
    if (!arr) {
        if (outError) {
            *outError = "Missing 'profiles' array in known_mod_profiles.json";
        }
        return false;
    }

    for (const auto& item : *arr) {
        if (!item.isObject()) {
            continue;
        }

        ModProfile profile;
        if (const auto* idVal = item.findCaseInsensitive("id"); idVal && idVal->asString()) {
            profile.id = std::string(trimAscii(*idVal->asString()));
        }
        if (const auto* nameVal = item.findCaseInsensitive("modName");
            nameVal && nameVal->asString()) {
            profile.modName = std::string(trimAscii(*nameVal->asString()));
        }
        if (profile.modName.empty()) {
            profile.modName = profile.id;
        }
        if (profile.id.empty()) {
            profile.id = normalizeIdentifier(profile.modName);
        }

        if (const auto* rootVal = item.findCaseInsensitive("root");
            rootVal && rootVal->asString()) {
            profile.root = toLowerAscii(trimAscii(*rootVal->asString()));
        }
        if (const auto* fmtVal = item.findCaseInsensitive("format");
            fmtVal && fmtVal->asString()) {
            profile.format = toLowerAscii(trimAscii(*fmtVal->asString()));
        }

        if (const auto* pathsVal = item.findCaseInsensitive("configPaths");
            pathsVal && pathsVal->asArray()) {
            for (const auto& p : *pathsVal->asArray()) {
                if (const auto sv = p.asString(); sv && !trimAscii(*sv).empty()) {
                    profile.configPaths.emplace_back(trimAscii(*sv));
                }
            }
        }
        if (const auto* singlePathVal = item.findCaseInsensitive("configPath");
            singlePathVal && singlePathVal->asString()) {
            const auto sv = trimAscii(*singlePathVal->asString());
            if (!sv.empty()) {
                profile.configPaths.emplace_back(sv);
            }
        }

        if (const auto* markersVal = item.findCaseInsensitive("activeMarkers");
            markersVal && markersVal->asArray()) {
            for (const auto& m : *markersVal->asArray()) {
                if (const auto sv = m.asString(); sv && !trimAscii(*sv).empty()) {
                    profile.activeMarkers.emplace_back(trimAscii(*sv));
                }
            }
        }

        KeyEncoding defaultEncoding = KeyEncoding::Auto;
        if (const auto* encVal = item.findCaseInsensitive("encoding");
            encVal && encVal->asString()) {
            if (const auto parsed = parseEncodingString(*encVal->asString())) {
                defaultEncoding = *parsed;
            }
        }

        InputContextScope defaultScope = InputContextScope::Gameplay;
        if (const auto* scopeVal = item.findCaseInsensitive("scope");
            scopeVal && scopeVal->asString()) {
            if (const auto parsed = parseScopeString(*scopeVal->asString())) {
                defaultScope = *parsed;
            }
        }

        std::string defaultModSection;
        if (const auto* ms = item.findCaseInsensitive("modifierSection");
            ms && ms->asString()) {
            defaultModSection = std::string(trimAscii(*ms->asString()));
        }
        std::string defaultModKeyPath;
        if (const auto* mk = item.findCaseInsensitive("modifierKeyPath");
            mk && mk->asString()) {
            defaultModKeyPath = std::string(trimAscii(*mk->asString()));
        }

        if (const auto* bindingsVal = item.findCaseInsensitive("bindings");
            bindingsVal && bindingsVal->asArray()) {
            for (const auto& b : *bindingsVal->asArray()) {
                if (!b.isObject()) {
                    continue;
                }
                ModProfileBindingSpec spec;
                spec.encoding = defaultEncoding;
                spec.scope = defaultScope;
                spec.modifierSection = defaultModSection;
                spec.modifierKeyPath = defaultModKeyPath;

                if (const auto* actionVal = b.findCaseInsensitive("actionName");
                    actionVal && actionVal->asString()) {
                    spec.actionName = std::string(trimAscii(*actionVal->asString()));
                }
                if (const auto* secVal = b.findCaseInsensitive("section");
                    secVal && secVal->asString()) {
                    spec.section = std::string(trimAscii(*secVal->asString()));
                }
                if (const auto* kpVal = b.findCaseInsensitive("keyPath");
                    kpVal && kpVal->asString()) {
                    spec.keyPath = std::string(trimAscii(*kpVal->asString()));
                }
                if (const auto* msVal = b.findCaseInsensitive("modifierSection");
                    msVal && msVal->asString()) {
                    spec.modifierSection = std::string(trimAscii(*msVal->asString()));
                }
                if (const auto* mkVal = b.findCaseInsensitive("modifierKeyPath");
                    mkVal && mkVal->asString()) {
                    spec.modifierKeyPath = std::string(trimAscii(*mkVal->asString()));
                }
                if (const auto* encVal = b.findCaseInsensitive("encoding");
                    encVal && encVal->asString()) {
                    if (const auto parsed = parseEncodingString(*encVal->asString())) {
                        spec.encoding = *parsed;
                    }
                }
                if (const auto* scopeVal = b.findCaseInsensitive("scope");
                    scopeVal && scopeVal->asString()) {
                    if (const auto parsed = parseScopeString(*scopeVal->asString())) {
                        spec.scope = *parsed;
                    }
                }

                if (!spec.keyPath.empty()) {
                    if (spec.actionName.empty()) {
                        spec.actionName = spec.keyPath;
                    }
                    profile.bindings.push_back(std::move(spec));
                }
            }
        }

        if (!profile.modName.empty() && !profile.configPaths.empty() && !profile.bindings.empty()) {
            outProfiles.push_back(std::move(profile));
        }
    }

    return true;
}

bool loadKnownModProfilesFromFile(
    const std::filesystem::path& path,
    std::vector<ModProfile>& outProfiles,
    std::string* outError) {
    std::string readErr;
    const auto text = readTextFileLimited(path, 2u * 1024u * 1024u, &readErr);
    if (!text) {
        if (outError) {
            *outError = readErr;
        }
        return false;
    }
    return loadKnownModProfilesFromJson(*text, outProfiles, outError);
}

PassiveScanResult scanKnownModProfiles(
    const PassiveScanEnvironment& env,
    std::span<const ModProfile> profiles,
    std::unordered_set<std::string>* outClaimedPaths) {
    PassiveScanResult result;
    const auto gameRoot = resolveGameRootDir(env);
    const auto effectiveActive = collectEffectiveActiveItems(env);

    for (const auto& profile : profiles) {
        const bool isGameRoot = ciEquals(profile.root, "game");
        const auto& baseDir = isGameRoot ? gameRoot : env.dataDir;
        if (baseDir.empty()) {
            continue;
        }

        std::vector<std::filesystem::path> resolvedFiles;
        for (const auto& relPath : profile.configPaths) {
            if (const auto found = resolveRelativePathCaseInsensitive(baseDir, relPath)) {
                if (outClaimedPaths) {
                    outClaimedPaths->insert(normalizePathKey(*found, env.dataDir));
                }
                resolvedFiles.push_back(*found);
            }
        }

        if (resolvedFiles.empty()) {
            continue;
        }
        if (!isProfileActive(profile, env, effectiveActive)) {
            result.diagnostics.filesSkipped += resolvedFiles.size();
            continue;
        }

        for (const auto& filePath : resolvedFiles) {
            std::string readErr;
            const auto text = readTextFileLimited(filePath, env.maxConfigFileBytes, &readErr);
            if (!text) {
                ++result.diagnostics.filesSkipped;
                result.diagnostics.warnings.push_back(
                    "Known mod profile config skipped (" +
                    normalizePathForDisplay(filePath, env.dataDir) + "): " + readErr);
                continue;
            }

            const std::string displayPath =
                isGameRoot ? filePath.filename().generic_string()
                           : normalizePathForDisplay(filePath, env.dataDir);

            const std::string ext = toLowerAscii(filePath.extension().generic_string());
            const bool useJson = (ext == ".json") || (ext != ".ini" && ciEquals(profile.format, "json"));

            if (useJson) {
                std::string jsonErr;
                const auto root = parseJson(*text, &jsonErr);
                ++result.diagnostics.filesScanned;
                if (!root || !root->isObject()) {
                    result.diagnostics.warnings.push_back(
                        "Malformed JSON in known mod profile (" + displayPath + "): " + jsonErr);
                    continue;
                }

                for (const auto& spec : profile.bindings) {
                    std::uint8_t extraMods = ModifierFlags::None;
                    if (!spec.modifierKeyPath.empty()) {
                        const JsonValue* modNode = root->findByPath(spec.modifierKeyPath);
                        if (!modNode && !spec.modifierSection.empty()) {
                            modNode = root->findByPath(
                                spec.modifierSection + "." + spec.modifierKeyPath);
                        }
                        if (const auto modStr = jsonScalarToString(modNode)) {
                            extraMods = extractModifierFromRaw(*modStr, spec.encoding);
                        }
                    }
                    const JsonValue* keyNode = root->findByPath(spec.keyPath);
                    if (!keyNode && !spec.section.empty()) {
                        keyNode = root->findByPath(spec.section + "." + spec.keyPath);
                    }
                    const auto keyStr = jsonScalarToString(keyNode);
                    if (!keyStr) {
                        continue;
                    }
                    const auto combo = parseKeyValue(*keyStr, spec.encoding, extraMods);
                    if (!combo || !combo->isBound()) {
                        continue;
                    }
                    result.entries.push_back(KeyBindingEntry{
                        .id = "known:" + profile.id + ":" + toLowerAscii(spec.keyPath),
                        .modName = profile.modName,
                        .actionName = spec.actionName,
                        .key = *combo,
                        .source = KeySourceType::SksePluginKnown,
                        .confidence = ConfidenceLevel::Exact,
                        .scope = spec.scope,
                        .configPath = displayPath,
                        .configKey = spec.keyPath,
                        .disabled = false,
                    });
                }
            } else {
                ++result.diagnostics.filesScanned;
                const auto doc = parseIni(*text);
                for (const auto& spec : profile.bindings) {
                    std::uint8_t extraMods = ModifierFlags::None;
                    if (!spec.modifierKeyPath.empty()) {
                        const auto& modSec =
                            spec.modifierSection.empty() ? spec.section : spec.modifierSection;
                        if (const auto modRaw = doc.get(modSec, spec.modifierKeyPath)) {
                            extraMods = extractModifierFromRaw(*modRaw, spec.encoding);
                        }
                    }
                    const auto keyRaw = doc.get(spec.section, spec.keyPath);
                    if (!keyRaw) {
                        continue;
                    }
                    const auto combo = parseKeyValue(*keyRaw, spec.encoding, extraMods);
                    if (!combo || !combo->isBound()) {
                        continue;
                    }
                    const std::string cfgKey = spec.section.empty()
                                                   ? spec.keyPath
                                                   : (spec.section + "." + spec.keyPath);
                    result.entries.push_back(KeyBindingEntry{
                        .id = "known:" + profile.id + ":" + toLowerAscii(cfgKey),
                        .modName = profile.modName,
                        .actionName = spec.actionName,
                        .key = *combo,
                        .source = KeySourceType::SksePluginKnown,
                        .confidence = ConfidenceLevel::Exact,
                        .scope = spec.scope,
                        .configPath = displayPath,
                        .configKey = cfgKey,
                        .disabled = false,
                    });
                }
            }
        }
    }

    return result;
}

PassiveScanResult scanKnownModProfiles(
    const PassiveScanEnvironment& env,
    std::unordered_set<std::string>* outClaimedPaths) {
    const auto profilesPath = resolveProfilesJsonPath(env);
    if (profilesPath.empty()) {
        return {};
    }
    std::error_code ec;
    if (!std::filesystem::exists(profilesPath, ec) || ec) {
        return {};
    }

    std::vector<ModProfile> profiles;
    std::string err;
    if (!loadKnownModProfilesFromFile(profilesPath, profiles, &err)) {
        PassiveScanResult result;
        result.diagnostics.warnings.push_back(
            "Failed to load known mod profiles (" + profilesPath.generic_string() + "): " + err);
        return result;
    }

    return scanKnownModProfiles(env, profiles, outClaimedPaths);
}

}  // namespace keybind::scanners
