#include "keybind/scanners/SmfConfigScanner.h"

#include "keybind/scanners/SimpleIni.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>

namespace keybind::scanners {
namespace {

[[nodiscard]] std::optional<std::filesystem::path> findSmfIniPath(
    const std::filesystem::path& dataDir) {
    if (dataDir.empty()) {
        return std::nullopt;
    }
    const auto direct = dataDir / "SKSE" / "Plugins" / "SKSEMenuFramework.ini";
    std::error_code ec;
    if (std::filesystem::exists(direct, ec) && !ec) {
        return direct;
    }

    const auto pluginsDir = dataDir / "SKSE" / "Plugins";
    if (!std::filesystem::exists(pluginsDir, ec) || !std::filesystem::is_directory(pluginsDir, ec) ||
        ec) {
        return std::nullopt;
    }
    for (const auto& entry : std::filesystem::directory_iterator(
             pluginsDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
        if (ciEquals(pathToUtf8Generic(entry.path().filename()), "SKSEMenuFramework.ini")) {
            return entry.path();
        }
    }
    return std::nullopt;
}

[[nodiscard]] bool isNonKeySetting(std::string_view lowerKey) noexcept {
    if (lowerKey.empty() || lowerKey[0] == 'b') {
        // Guard Hungarian boolean keys like bEnableGamepad / bUseModifier.
        if (lowerKey == "b" || lowerKey.starts_with("benable") ||
            lowerKey.starts_with("buse") || lowerKey.starts_with("ballow") ||
            lowerKey.starts_with("bshow") || lowerKey.starts_with("bdisable")) {
            return true;
        }
    }
    static constexpr std::string_view kNonKeySubstrings[] = {
        "enable",   "fontsize", "scale",   "theme",   "keyrepeat",
        "keydelay", "opacity",  "alpha",   "color",   "width",
        "height",   "pos",      "offset",  "version", "language",
        "modifier",
    };
    for (const auto sub : kNonKeySubstrings) {
        if (lowerKey.find(sub) != std::string_view::npos) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool isSmfKeyField(std::string_view key) noexcept {
    const auto lower = toLowerAscii(key);
    if (isNonKeySetting(lower)) {
        return false;
    }
    return lower == "togglekey" || lower == "openkey" || lower == "menukey" ||
           lower == "hotkey" || lower == "gamepadtogglekey" || lower == "gamepadkey" ||
           lower == "controllerkey" || lower.ends_with("key") || lower.ends_with("hotkey");
}

[[nodiscard]] bool isModifierField(std::string_view key) noexcept {
    const auto lower = toLowerAscii(key);
    return lower == "togglemodifier" || lower == "modifierkey" || lower == "modifier";
}

[[nodiscard]] std::uint8_t parseSmfModifierValue(std::string_view raw) noexcept {
    const auto trimmed = trimAscii(raw);
    if (trimmed.empty() || trimmed == "0" || trimmed == "-1" ||
        ciEquals(trimmed, "none") || ciEquals(trimmed, "false")) {
        return ModifierFlags::None;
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
    if (flags != ModifierFlags::None) {
        return flags;
    }

    if (const auto code = parseSignedInteger(trimmed); code && *code > 0) {
        return modifierFlagFromScanCode(static_cast<std::uint32_t>(*code));
    }
    return ModifierFlags::None;
}

}  // namespace

PassiveScanResult scanSmfConfig(
    const PassiveScanEnvironment& env,
    std::unordered_set<std::string>* outClaimedPaths) {
    PassiveScanResult result;
    const auto iniPath = findSmfIniPath(env.dataDir);
    if (!iniPath) {
        return result;
    }

    if (outClaimedPaths) {
        outClaimedPaths->insert(normalizePathKey(*iniPath, env.dataDir));
    }

    std::string readErr;
    const auto text = readTextFileLimited(*iniPath, env.maxConfigFileBytes, &readErr);
    if (!text) {
        ++result.diagnostics.filesSkipped;
        result.diagnostics.warnings.push_back(
            "SMF config skipped (" + normalizePathForDisplay(*iniPath, env.dataDir) +
            "): " + readErr);
        return result;
    }

    ++result.diagnostics.filesScanned;
    const auto doc = parseIni(*text);
    const auto displayPath = normalizePathForDisplay(*iniPath, env.dataDir);

    std::unordered_map<std::string, std::uint8_t> sectionModifiers;
    for (const auto& entry : doc.entries) {
        if (isModifierField(entry.key)) {
            const auto secKey = toLowerAscii(entry.section);
            sectionModifiers[secKey] = static_cast<std::uint8_t>(
                sectionModifiers[secKey] | parseSmfModifierValue(entry.value));
        }
    }

    for (const auto& entry : doc.entries) {
        if (!isSmfKeyField(entry.key)) {
            continue;
        }
        const auto lowerKey = toLowerAscii(entry.key);
        const bool isGamepadKey = lowerKey.find("gamepad") != std::string::npos ||
                                  lowerKey.find("controller") != std::string::npos;
        const std::uint8_t extraMod =
            isGamepadKey ? ModifierFlags::None : sectionModifiers[toLowerAscii(entry.section)];

        auto parsed = parseKeyValue(entry.value, KeyEncoding::Auto, extraMod);
        if (!parsed || !parsed->isBound()) {
            continue;
        }
        if (isGamepadKey) {
            parsed->device = InputDevice::Gamepad;
        }

        const std::string actionName =
            isGamepadKey ? "Toggle Menu (Gamepad)" : ("Toggle Menu (" + entry.key + ")");
        result.entries.push_back(KeyBindingEntry{
            .id = "smf:" + toLowerAscii(entry.section) + ":" + lowerKey,
            .modName = "SKSE Menu Framework",
            .actionName = actionName,
            .key = *parsed,
            .source = KeySourceType::SkseMenuFramework,
            .confidence = ConfidenceLevel::Exact,
            .scope = InputContextScope::Global,
            .configPath = displayPath,
            .configKey = entry.section.empty() ? entry.key : (entry.section + "." + entry.key),
            .disabled = false,
        });
    }

    return result;
}

}  // namespace keybind::scanners
