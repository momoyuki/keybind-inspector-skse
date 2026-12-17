#include "keybind/scanners/GenericConfigScanner.h"

#include "keybind/scanners/SimpleIni.h"
#include "keybind/scanners/SimpleJson.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace keybind::scanners {
namespace {

struct ExtractedPair {
    std::string keyPath;
    std::string leafKey;
    std::string value;
    bool valueWasExplicitString{false};
};

[[nodiscard]] bool isSupportedConfigExtension(std::string_view lowerExt) noexcept {
    return lowerExt == ".ini" || lowerExt == ".json" || lowerExt == ".toml" ||
           lowerExt == ".yaml" || lowerExt == ".yml";
}

[[nodiscard]] bool isBlockedDirectoryName(
    std::string_view lowerName,
    const GenericScannerOptions& options) noexcept {
    static constexpr std::string_view kBlockedDirs[] = {
        "translations", "localization", "locale", "presets", "meshes",
        "textures",     "shaders",      "logs",   "cache",   "backups",
        "backup",       "exports",      "keybindinspector",
    };
    for (const auto blocked : kBlockedDirs) {
        if (lowerName == blocked) {
            return true;
        }
    }
    for (const auto& extra : options.extraBlockedDirs) {
        if (ciEquals(lowerName, extra)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool isBlockedFileName(
    std::string_view lowerName,
    const GenericScannerOptions& options) noexcept {
    static constexpr std::string_view kBlockedFiles[] = {
        "skse.ini",
        "skse64.ini",
        "enginefixes.toml",
        "po3_tweaks.ini",
        "po3_papyrusextender.ini",
        "crashlogger.ini",
        "trainwreck.ini",
        "known_mod_profiles.json",
        "sksemenuframework.ini",
        "manifest.json",
        "package.json",
        "schema.json",
        "vcpkg.json",
    };
    for (const auto blocked : kBlockedFiles) {
        if (lowerName == blocked) {
            return true;
        }
    }
    for (const auto& extra : options.extraBlockedFiles) {
        if (ciEquals(lowerName, extra)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::string stripConfigSuffixes(std::string stem) {
    static constexpr std::string_view kSuffixes[] = {
        "config", "settings", "hotkeys", "hotkey", "mcm", "options", "keybinds",
    };
    bool stripped = true;
    while (stripped) {
        stripped = false;
        for (const auto suffix : kSuffixes) {
            if (stem.size() > suffix.size() + 2 && stem.ends_with(suffix)) {
                stem.erase(stem.size() - suffix.size());
                stripped = true;
                break;
            }
        }
    }
    return stem;
}

[[nodiscard]] std::unordered_set<std::string> buildActiveStemSet(
    const PassiveScanEnvironment& env,
    const std::filesystem::path& pluginsDir) {
    std::unordered_set<std::string> stems;
    auto insertItem = [&](std::string_view name) {
        const auto trimmed = trimAscii(name);
        if (trimmed.empty()) {
            return;
        }
        const std::filesystem::path p(trimmed);
        const auto normStem = normalizeIdentifier(p.stem().generic_string());
        if (!normStem.empty()) {
            stems.insert(normStem);
        }
        const auto normFull = normalizeIdentifier(trimmed);
        if (!normFull.empty()) {
            stems.insert(normFull);
        }
    };

    for (const auto& dll : env.activeDlls) {
        insertItem(dll);
    }
    for (const auto& plugin : env.activePlugins) {
        insertItem(plugin);
    }

    if (env.activeDlls.empty()) {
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
                    insertItem(entry.path().filename().generic_string());
                }
            }
        }
    }
    return stems;
}

[[nodiscard]] bool matchesActiveStem(
    const std::unordered_set<std::string>& activeStems,
    std::string_view candidateRaw) {
    const auto candidate = stripConfigSuffixes(normalizeIdentifier(candidateRaw));
    if (candidate.empty()) {
        return false;
    }
    if (activeStems.contains(candidate)) {
        return true;
    }
    for (const auto& active : activeStems) {
        if (active.size() >= 4 && candidate.size() >= 4) {
            if (active.starts_with(candidate) || candidate.starts_with(active)) {
                return true;
            }
        }
    }
    return false;
}

[[nodiscard]] bool passesActiveModFilter(
    const std::filesystem::path& filePath,
    const std::filesystem::path& pluginsDir,
    const PassiveScanEnvironment& env,
    const std::unordered_set<std::string>& activeStems) {
    if (!env.enforceActiveModFilter || activeStems.empty()) {
        return true;
    }

    std::error_code ec;
    const auto rel = std::filesystem::relative(filePath, pluginsDir, ec);
    if (ec || rel.empty()) {
        return false;
    }

    std::vector<std::string> parts;
    for (const auto& part : rel) {
        parts.push_back(part.generic_string());
    }
    if (parts.size() > 1) {
        if (matchesActiveStem(activeStems, parts.front())) {
            return true;
        }
    }
    return matchesActiveStem(activeStems, filePath.stem().generic_string());
}

[[nodiscard]] bool isBooleanHungarianKey(std::string_view leafKey) noexcept {
    return leafKey.size() >= 2 && leafKey[0] == 'b' &&
           std::isupper(static_cast<unsigned char>(leafKey[1])) != 0;
}

[[nodiscard]] bool isHeuristicKeyName(std::string_view leafKey) noexcept {
    const auto trimmed = trimAscii(leafKey);
    if (trimmed.empty() || isBooleanHungarianKey(trimmed)) {
        return false;
    }

    const auto lower = toLowerAscii(trimmed);
    const auto norm = normalizeIdentifier(trimmed);

    static constexpr std::string_view kBlockedSubstrings[] = {
        "apikey",        "publickey",     "privatekey",    "secretkey",    "licensekey",
        "sortkey",       "primarykey",    "foreignkey",    "keyboardlayout","keyrepeat",
        "keydelay",      "keyhold",       "keyduration",   "keythreshold", "hotkeyenabled",
        "enablehotkey",  "usehotkey",     "allowhotkey",   "showhotkey",   "disablehotkey",
        "keybindversion","keycount",      "maxkeys",       "numkeys",      "keycolor",
        "keyscale",      "keysize",       "keyoffset",     "keyopacity",   "keyalpha",
        "keyfont",       "keylabel",      "keytext",       "keyname",      "keydesc",
    };
    for (const auto blocked : kBlockedSubstrings) {
        if (norm.find(blocked) != std::string::npos || lower.find(blocked) != std::string::npos) {
            return false;
        }
    }

    if (norm == "key" || norm == "hotkey" || norm == "keycode" || norm == "keybind" ||
        norm == "togglekey" || norm == "openkey" || norm == "menukey" ||
        norm == "shortcut" || norm == "scancode" || norm == "activationkey") {
        return true;
    }

    if (norm.ends_with("key") || norm.ends_with("hotkey") || norm.ends_with("keycode") ||
        norm.ends_with("keybind") || norm.ends_with("scancode") || norm.ends_with("shortcut")) {
        return true;
    }

    return norm.find("hotkey") != std::string::npos ||
           norm.find("keybind") != std::string::npos ||
           norm.find("keycode") != std::string::npos ||
           norm.find("scancode") != std::string::npos;
}

[[nodiscard]] bool isFractionalNumberLiteral(std::string_view trimmed) noexcept {
    if (trimmed.empty()) {
        return false;
    }
    bool hasDot = false;
    std::size_t idx = 0;
    if (trimmed[0] == '-' || trimmed[0] == '+') {
        idx = 1;
    }
    if (idx >= trimmed.size()) {
        return false;
    }
    bool hasDigit = false;
    for (; idx < trimmed.size(); ++idx) {
        const char ch = trimmed[idx];
        if (ch == '.') {
            if (hasDot) {
                return false;
            }
            hasDot = true;
        } else if (std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            hasDigit = true;
        } else {
            return false;
        }
    }
    return hasDot && hasDigit;
}

[[nodiscard]] std::optional<KeyCombo> parseHeuristicValue(
    std::string_view raw,
    bool wasExplicitString) noexcept {
    const auto trimmed = trimAscii(raw);
    if (trimmed.empty() || ciEquals(trimmed, "true") || ciEquals(trimmed, "false")) {
        return std::nullopt;
    }
    if (isFractionalNumberLiteral(trimmed)) {
        return std::nullopt;
    }

    if (const auto num = parseSignedInteger(trimmed)) {
        const bool isHex = trimmed.size() > 2 && trimmed[0] == '0' &&
                           (trimmed[1] == 'x' || trimmed[1] == 'X');
        if (*num <= 0 || *num > 281) {
            return std::nullopt;
        }
        // Reject bare numeric 1 (e.g. EnableKey = 1) in heuristic mode to avoid boolean false positives.
        if (!isHex && *num == 1 && !wasExplicitString) {
            return std::nullopt;
        }
        return parseNumericKeyCode(*num, KeyEncoding::DxScanCode);
    }

    return parseKeyValue(trimmed, KeyEncoding::KeyName);
}

void collectJsonPairs(
    const JsonValue& node,
    const std::string& prefix,
    std::vector<ExtractedPair>& outPairs) {
    const auto* obj = node.asObject();
    if (!obj) {
        return;
    }
    for (const auto& [k, v] : *obj) {
        const std::string fullPath = prefix.empty() ? k : (prefix + "." + k);
        if (v.isObject()) {
            collectJsonPairs(v, fullPath, outPairs);
        } else if (const auto sv = v.asString()) {
            outPairs.push_back(ExtractedPair{
                .keyPath = fullPath,
                .leafKey = k,
                .value = std::string(*sv),
                .valueWasExplicitString = true,
            });
        } else if (const auto iv = v.asInt()) {
            outPairs.push_back(ExtractedPair{
                .keyPath = fullPath,
                .leafKey = k,
                .value = std::to_string(*iv),
                .valueWasExplicitString = false,
            });
        }
    }
}

[[nodiscard]] std::string_view stripTomlOrYamlComment(std::string_view raw) noexcept {
    bool inDouble = false;
    bool inSingle = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char ch = raw[i];
        if (ch == '"' && !inSingle && (i == 0 || raw[i - 1] != '\\')) {
            inDouble = !inDouble;
        } else if (ch == '\'' && !inDouble) {
            inSingle = !inSingle;
        } else if (!inDouble && !inSingle && ch == '#') {
            return raw.substr(0, i);
        }
    }
    return raw;
}

[[nodiscard]] std::pair<std::string_view, bool> unquoteScalar(std::string_view raw) noexcept {
    const auto trimmed = trimAscii(raw);
    if (trimmed.size() >= 2 &&
        ((trimmed.front() == '"' && trimmed.back() == '"') ||
         (trimmed.front() == '\'' && trimmed.back() == '\''))) {
        return {trimmed.substr(1, trimmed.size() - 2), true};
    }
    return {trimmed, false};
}

[[nodiscard]] std::vector<std::string_view> splitTopLevelCommas(std::string_view text) noexcept {
    std::vector<std::string_view> parts;
    bool inDouble = false;
    bool inSingle = false;
    int braceDepth = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '"' && !inSingle && (i == 0 || text[i - 1] != '\\')) {
            inDouble = !inDouble;
        } else if (ch == '\'' && !inDouble) {
            inSingle = !inSingle;
        } else if (!inDouble && !inSingle) {
            if (ch == '{' || ch == '[') {
                ++braceDepth;
            } else if ((ch == '}' || ch == ']') && braceDepth > 0) {
                --braceDepth;
            } else if (ch == ',' && braceDepth == 0) {
                parts.push_back(text.substr(start, i - start));
                start = i + 1;
            }
        }
    }
    if (start <= text.size()) {
        parts.push_back(text.substr(start));
    }
    return parts;
}

void parseTomlInlineTable(
    std::string_view body,
    const std::string& prefix,
    std::vector<ExtractedPair>& outPairs) {
    for (const auto item : splitTopLevelCommas(body)) {
        const auto trimmedItem = trimAscii(item);
        const auto eq = trimmedItem.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }
        const auto [rawKey, keyQuoted] = unquoteScalar(trimmedItem.substr(0, eq));
        (void)keyQuoted;
        if (rawKey.empty()) {
            continue;
        }
        const auto valRaw = trimAscii(trimmedItem.substr(eq + 1));
        const std::string fullPath =
            prefix.empty() ? std::string(rawKey) : (prefix + "." + std::string(rawKey));
        if (valRaw.size() >= 2 && valRaw.front() == '{' && valRaw.back() == '}') {
            parseTomlInlineTable(valRaw.substr(1, valRaw.size() - 2), fullPath, outPairs);
        } else {
            const auto [scalar, wasQuoted] = unquoteScalar(valRaw);
            outPairs.push_back(ExtractedPair{
                .keyPath = fullPath,
                .leafKey = std::string(rawKey),
                .value = std::string(scalar),
                .valueWasExplicitString = wasQuoted,
            });
        }
    }
}

[[nodiscard]] std::vector<ExtractedPair> parseTomlPairs(std::string_view text) {
    std::vector<ExtractedPair> pairs;
    std::string currentTable;
    std::size_t start = 0;

    while (start <= text.size()) {
        const auto nl = text.find('\n', start);
        auto line = (nl == std::string_view::npos)
                        ? text.substr(start)
                        : text.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }

        const auto noComment = trimAscii(stripTomlOrYamlComment(line));
        if (!noComment.empty()) {
            if (noComment.front() == '[') {
                const bool isArrayTable =
                    noComment.size() >= 4 && noComment[1] == '[' && noComment.ends_with("]]");
                if (isArrayTable) {
                    currentTable = std::string(
                        trimAscii(noComment.substr(2, noComment.size() - 4)));
                } else if (noComment.back() == ']') {
                    currentTable = std::string(
                        trimAscii(noComment.substr(1, noComment.size() - 2)));
                }
            } else if (const auto eq = noComment.find('='); eq != std::string_view::npos) {
                const auto [rawKey, keyQuoted] = unquoteScalar(noComment.substr(0, eq));
                (void)keyQuoted;
                const auto rawVal = trimAscii(noComment.substr(eq + 1));
                if (!rawKey.empty()) {
                    const std::string fullPath =
                        currentTable.empty() ? std::string(rawKey)
                                             : (currentTable + "." + std::string(rawKey));
                    if (rawVal.size() >= 2 && rawVal.front() == '{' && rawVal.back() == '}') {
                        parseTomlInlineTable(
                            rawVal.substr(1, rawVal.size() - 2), fullPath, pairs);
                    } else {
                        const auto [scalar, wasQuoted] = unquoteScalar(rawVal);
                        pairs.push_back(ExtractedPair{
                            .keyPath = fullPath,
                            .leafKey = std::string(rawKey),
                            .value = std::string(scalar),
                            .valueWasExplicitString = wasQuoted,
                        });
                    }
                }
            }
        }

        if (nl == std::string_view::npos) {
            break;
        }
        start = nl + 1;
    }

    return pairs;
}

[[nodiscard]] std::optional<std::size_t> findYamlColon(std::string_view line) noexcept {
    bool inDouble = false;
    bool inSingle = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == '"' && !inSingle) {
            inDouble = !inDouble;
        } else if (ch == '\'' && !inDouble) {
            inSingle = !inSingle;
        } else if (!inDouble && !inSingle && ch == ':') {
            if (i + 1 == line.size() ||
                std::isspace(static_cast<unsigned char>(line[i + 1])) != 0) {
                return i;
            }
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::vector<ExtractedPair> parseYamlPairs(std::string_view text) {
    std::vector<ExtractedPair> pairs;
    struct IndentFrame {
        std::size_t indent;
        std::string key;
    };
    std::vector<IndentFrame> stack;

    std::size_t start = 0;
    while (start <= text.size()) {
        const auto nl = text.find('\n', start);
        auto line = (nl == std::string_view::npos)
                        ? text.substr(start)
                        : text.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }

        const auto withoutComment = stripTomlOrYamlComment(line);
        std::size_t indent = 0;
        while (indent < withoutComment.size() && withoutComment[indent] == ' ') {
            ++indent;
        }
        auto content = trimAscii(withoutComment.substr(indent));
        if (!content.empty() && content != "---" && content != "...") {
            if (content.starts_with("- ")) {
                content = trimAscii(content.substr(2));
                indent += 2;
            }

            if (const auto colon = findYamlColon(content)) {
                const auto [rawKey, keyQuoted] = unquoteScalar(content.substr(0, *colon));
                (void)keyQuoted;
                const auto rawVal = trimAscii(content.substr(*colon + 1));
                while (!stack.empty() && stack.back().indent >= indent) {
                    stack.pop_back();
                }

                if (!rawKey.empty()) {
                    if (rawVal.empty()) {
                        stack.push_back(IndentFrame{indent, std::string(rawKey)});
                    } else {
                        std::string fullPath;
                        for (const auto& frame : stack) {
                            fullPath += frame.key + ".";
                        }
                        fullPath += rawKey;
                        const auto [scalar, wasQuoted] = unquoteScalar(rawVal);
                        pairs.push_back(ExtractedPair{
                            .keyPath = fullPath,
                            .leafKey = std::string(rawKey),
                            .value = std::string(scalar),
                            .valueWasExplicitString = wasQuoted,
                        });
                    }
                }
            }
        }

        if (nl == std::string_view::npos) {
            break;
        }
        start = nl + 1;
    }

    return pairs;
}

[[nodiscard]] std::string deriveHeuristicModName(
    const std::filesystem::path& filePath,
    const std::filesystem::path& pluginsDir) {
    std::error_code ec;
    const auto rel = std::filesystem::relative(filePath, pluginsDir, ec);
    if (!ec && !rel.empty()) {
        std::vector<std::string> parts;
        for (const auto& part : rel) {
            parts.push_back(part.generic_string());
        }
        if (parts.size() > 1) {
            return parts.front();
        }
    }
    return filePath.stem().generic_string();
}

void enumerateConfigFiles(
    const std::filesystem::path& dir,
    std::size_t depth,
    const GenericScannerOptions& options,
    std::vector<std::filesystem::path>& outFiles) {
    if (depth > options.maxDepth) {
        return;
    }
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec) || ec) {
        return;
    }

    std::vector<std::filesystem::path> subDirs;
    std::vector<std::filesystem::path> files;

    for (const auto& entry : std::filesystem::directory_iterator(
             dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
        std::error_code itemEc;
        if (entry.is_directory(itemEc) && !itemEc) {
            const auto lowerDir = toLowerAscii(entry.path().filename().generic_string());
            if (!isBlockedDirectoryName(lowerDir, options)) {
                subDirs.push_back(entry.path());
            }
        } else if (entry.is_regular_file(itemEc) && !itemEc) {
            const auto lowerName = toLowerAscii(entry.path().filename().generic_string());
            const auto lowerExt = toLowerAscii(entry.path().extension().generic_string());
            if (isSupportedConfigExtension(lowerExt) && !isBlockedFileName(lowerName, options)) {
                files.push_back(entry.path());
            }
        }
    }

    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        return toLowerAscii(a.generic_string()) < toLowerAscii(b.generic_string());
    });
    std::sort(subDirs.begin(), subDirs.end(), [](const auto& a, const auto& b) {
        return toLowerAscii(a.generic_string()) < toLowerAscii(b.generic_string());
    });

    for (auto& f : files) {
        outFiles.push_back(std::move(f));
    }
    for (const auto& sub : subDirs) {
        enumerateConfigFiles(sub, depth + 1, options, outFiles);
    }
}

}  // namespace

PassiveScanResult scanGenericConfigs(
    const PassiveScanEnvironment& env,
    const GenericScannerOptions& options) {
    PassiveScanResult result;
    if (env.dataDir.empty()) {
        return result;
    }

    const auto pluginsDir = env.dataDir / "SKSE" / "Plugins";
    std::error_code ec;
    if (!std::filesystem::exists(pluginsDir, ec) ||
        !std::filesystem::is_directory(pluginsDir, ec) || ec) {
        return result;
    }

    std::unordered_set<std::string> claimedKeys;
    claimedKeys.reserve(options.claimedPaths.size());
    for (const auto& claimed : options.claimedPaths) {
        claimedKeys.insert(toLowerAscii(claimed));
    }

    const auto activeStems = buildActiveStemSet(env, pluginsDir);

    std::vector<std::filesystem::path> candidates;
    enumerateConfigFiles(pluginsDir, 0, options, candidates);

    for (const auto& filePath : candidates) {
        const auto pathKey = normalizePathKey(filePath, env.dataDir);
        if (claimedKeys.contains(pathKey)) {
            ++result.diagnostics.filesSkipped;
            continue;
        }
        if (!passesActiveModFilter(filePath, pluginsDir, env, activeStems)) {
            ++result.diagnostics.filesSkipped;
            continue;
        }

        std::string readErr;
        const auto text = readTextFileLimited(filePath, env.maxConfigFileBytes, &readErr);
        if (!text) {
            ++result.diagnostics.filesSkipped;
            result.diagnostics.warnings.push_back(
                "Generic config skipped (" + normalizePathForDisplay(filePath, env.dataDir) +
                "): " + readErr);
            continue;
        }

        const auto displayPath = normalizePathForDisplay(filePath, env.dataDir);
        const auto lowerExt = toLowerAscii(filePath.extension().generic_string());
        const std::string modName = deriveHeuristicModName(filePath, pluginsDir);

        std::vector<ExtractedPair> extracted;
        if (lowerExt == ".ini") {
            ++result.diagnostics.filesScanned;
            const auto doc = parseIni(*text);
            extracted.reserve(doc.entries.size());
            for (const auto& entry : doc.entries) {
                extracted.push_back(ExtractedPair{
                    .keyPath = entry.section.empty() ? entry.key : (entry.section + "." + entry.key),
                    .leafKey = entry.key,
                    .value = entry.value,
                    .valueWasExplicitString = false,
                });
            }
        } else if (lowerExt == ".json") {
            std::string jsonErr;
            const auto root = parseJson(*text, &jsonErr);
            ++result.diagnostics.filesScanned;
            if (!root || !root->isObject()) {
                result.diagnostics.warnings.push_back(
                    "Malformed JSON config (" + displayPath + "): " + jsonErr);
                continue;
            }
            collectJsonPairs(*root, "", extracted);
        } else if (lowerExt == ".toml") {
            ++result.diagnostics.filesScanned;
            extracted = parseTomlPairs(*text);
        } else if (lowerExt == ".yaml" || lowerExt == ".yml") {
            ++result.diagnostics.filesScanned;
            extracted = parseYamlPairs(*text);
        }

        for (const auto& pair : extracted) {
            if (!isHeuristicKeyName(pair.leafKey)) {
                continue;
            }
            const auto combo = parseHeuristicValue(pair.value, pair.valueWasExplicitString);
            if (!combo || !combo->isBound()) {
                continue;
            }

            result.entries.push_back(KeyBindingEntry{
                .id = "heuristic:" + pathKey + ":" + toLowerAscii(pair.keyPath),
                .modName = modName,
                .actionName = pair.keyPath,
                .key = *combo,
                .source = KeySourceType::SksePluginHeuristic,
                .confidence = ConfidenceLevel::Heuristic,
                .scope = InputContextScope::Gameplay,
                .configPath = displayPath,
                .configKey = pair.keyPath,
                .disabled = false,
            });
        }
    }

    return result;
}

}  // namespace keybind::scanners
