#include "keybind/scanners/ScannerCommon.h"

#include "keybind/KeyCode.h"

#include <cctype>
#include <charconv>
#include <fstream>
#include <system_error>

namespace keybind::scanners {
namespace {

[[nodiscard]] bool isUnboundSentinel(std::string_view trimmed) noexcept {
    return trimmed.empty() || trimmed == "0" || trimmed == "-1" ||
           ciEquals(trimmed, "none") || ciEquals(trimmed, "unbound") ||
           ciEquals(trimmed, "disabled") || ciEquals(trimmed, "null") ||
           ciEquals(trimmed, "false");
}

[[nodiscard]] std::optional<KeyCombo> parseReShadeTuple(
    std::string_view raw,
    std::uint8_t extraModifiers) noexcept {
    std::string_view parts[4];
    std::size_t count = 0;
    std::size_t start = 0;
    while (count < 4) {
        const auto comma = raw.find(',', start);
        if (comma == std::string_view::npos) {
            parts[count++] = trimAscii(raw.substr(start));
            break;
        }
        parts[count++] = trimAscii(raw.substr(start, comma - start));
        start = comma + 1;
    }
    if (count < 1) {
        return std::nullopt;
    }

    const auto vk = parseSignedInteger(parts[0]);
    if (!vk || *vk <= 0 || *vk > 0xFFFF) {
        return std::nullopt;
    }

    const auto dxScanCode = dxScanCodeFromWin32Vk(static_cast<std::uint32_t>(*vk));
    if (!dxScanCode || *dxScanCode == 0) {
        return std::nullopt;
    }

    std::uint8_t modifiers = static_cast<std::uint8_t>(extraModifiers & ModifierFlags::Mask);
    // ReShade format: keycode,ctrl,shift,alt
    if (count >= 2) {
        if (const auto ctrl = parseSignedInteger(parts[1]); ctrl && *ctrl != 0) {
            modifiers = static_cast<std::uint8_t>(modifiers | ModifierFlags::Ctrl);
        }
    }
    if (count >= 3) {
        if (const auto shift = parseSignedInteger(parts[2]); shift && *shift != 0) {
            modifiers = static_cast<std::uint8_t>(modifiers | ModifierFlags::Shift);
        }
    }
    if (count >= 4) {
        if (const auto alt = parseSignedInteger(parts[3]); alt && *alt != 0) {
            modifiers = static_cast<std::uint8_t>(modifiers | ModifierFlags::Alt);
        }
    }

    return KeyCombo{
        .device = deviceFromDxScanCode(*dxScanCode),
        .dxScanCode = *dxScanCode,
        .modifiers = modifiers,
    };
}

}  // namespace

std::string toLowerAscii(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (const char ch : value) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

std::string_view trimAscii(std::string_view value) noexcept {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())) != 0) {
        value.remove_prefix(1);
    }
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())) != 0) {
        value.remove_suffix(1);
    }
    return value;
}

bool ciEquals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string normalizeIdentifier(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (const char ch : value) {
        const auto uch = static_cast<unsigned char>(ch);
        if (std::isalnum(uch) != 0) {
            out.push_back(static_cast<char>(std::tolower(uch)));
        }
    }
    return out;
}

std::optional<std::string> readTextFileLimited(
    const std::filesystem::path& path,
    std::uintmax_t maxBytes,
    std::string* outError) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        if (outError) {
            *outError = ec ? ec.message() : "File does not exist";
        }
        return std::nullopt;
    }
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        if (outError) {
            *outError = ec ? ec.message() : "Path is not a regular file";
        }
        return std::nullopt;
    }

    const auto fileSize = std::filesystem::file_size(path, ec);
    if (ec) {
        if (outError) {
            *outError = ec.message();
        }
        return std::nullopt;
    }
    if (maxBytes > 0 && fileSize > maxBytes) {
        if (outError) {
            *outError = "File exceeds maxConfigFileBytes limit";
        }
        return std::nullopt;
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        if (outError) {
            *outError = "Failed to open file";
        }
        return std::nullopt;
    }

    std::string content(static_cast<std::size_t>(fileSize), '\0');
    if (fileSize > 0) {
        stream.read(content.data(), static_cast<std::streamsize>(fileSize));
        if (!stream && !stream.eof()) {
            if (outError) {
                *outError = "Failed reading file";
            }
            return std::nullopt;
        }
        content.resize(static_cast<std::size_t>(stream.gcount()));
    }

    // Strip UTF-8 BOM if present.
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF) {
        content.erase(0, 3);
    }

    return content;
}

std::filesystem::path resolveGameRootDir(const PassiveScanEnvironment& env) {
    if (!env.gameRootDir.empty()) {
        return env.gameRootDir;
    }
    if (!env.dataDir.empty() && env.dataDir.has_parent_path()) {
        return env.dataDir.parent_path();
    }
    return {};
}

std::filesystem::path resolveProfilesJsonPath(const PassiveScanEnvironment& env) {
    if (!env.profilesJsonPath.empty()) {
        return env.profilesJsonPath;
    }
    if (!env.dataDir.empty()) {
        return env.dataDir / "SKSE" / "Plugins" / "KeybindInspector" / "known_mod_profiles.json";
    }
    return {};
}

std::string pathToUtf8Generic(const std::filesystem::path& path) {
    const auto u8 = path.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::filesystem::path pathFromUtf8(std::string_view utf8) {
    return std::filesystem::path(
        std::u8string_view(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
}

std::optional<std::filesystem::path> lexicalRelativePath(
    const std::filesystem::path& path,
    const std::filesystem::path& baseDir) {
    if (path.empty() || baseDir.empty()) {
        return std::nullopt;
    }

    const auto splitNormalized = [](const std::filesystem::path& p) {
        std::vector<std::filesystem::path> elems;
        for (const auto& part : p.lexically_normal()) {
            const auto partUtf8 = pathToUtf8Generic(part);
            if (!partUtf8.empty() && partUtf8 != ".") {
                elems.push_back(part);
            }
        }
        return elems;
    };

    const auto pathElems = splitNormalized(path);
    const auto baseElems = splitNormalized(baseDir);
    if (baseElems.empty() || pathElems.size() <= baseElems.size()) {
        return std::nullopt;
    }

    for (std::size_t i = 0; i < baseElems.size(); ++i) {
        const auto pUtf8 = pathToUtf8Generic(pathElems[i]);
        const auto bUtf8 = pathToUtf8Generic(baseElems[i]);
#ifdef _WIN32
        if (!ciEquals(pUtf8, bUtf8)) {
            return std::nullopt;
        }
#else
        if (pUtf8 != bUtf8) {
            return std::nullopt;
        }
#endif
    }

    std::filesystem::path rel;
    for (std::size_t i = baseElems.size(); i < pathElems.size(); ++i) {
        rel /= pathElems[i];
    }
    if (rel.empty()) {
        return std::nullopt;
    }
    return rel;
}

std::string normalizePathForDisplay(
    const std::filesystem::path& path,
    const std::filesystem::path& baseDir) {
    if (path.empty()) {
        return {};
    }
    if (!baseDir.empty()) {
        if (const auto rel = lexicalRelativePath(path, baseDir)) {
            const auto relStr = pathToUtf8Generic(*rel);
            if (relStr != "." && !relStr.starts_with("..")) {
                return relStr;
            }
        }
    }
    return pathToUtf8Generic(path.lexically_normal());
}

std::string normalizePathKey(
    const std::filesystem::path& path,
    const std::filesystem::path& baseDir) {
    return toLowerAscii(normalizePathForDisplay(path, baseDir));
}

std::uint8_t modifierFlagFromScanCode(std::uint32_t dxScanCode) noexcept {
    switch (dxScanCode) {
    case 0x2A:  // LSHIFT
    case 0x36:  // RSHIFT
        return ModifierFlags::Shift;
    case 0x1D:  // LCTRL
    case 0x9D:  // RCTRL
        return ModifierFlags::Ctrl;
    case 0x38:  // LALT
    case 0xB8:  // RALT
        return ModifierFlags::Alt;
    default:
        return ModifierFlags::None;
    }
}

std::uint8_t modifierFlagFromWin32Vk(std::uint32_t win32Vk) noexcept {
    switch (win32Vk) {
    case 0x10:  // VK_SHIFT
    case 0xA0:  // VK_LSHIFT
    case 0xA1:  // VK_RSHIFT
        return ModifierFlags::Shift;
    case 0x11:  // VK_CONTROL
    case 0xA2:  // VK_LCONTROL
    case 0xA3:  // VK_RCONTROL
        return ModifierFlags::Ctrl;
    case 0x12:  // VK_MENU
    case 0xA4:  // VK_LMENU
    case 0xA5:  // VK_RMENU
        return ModifierFlags::Alt;
    default:
        return ModifierFlags::None;
    }
}

std::optional<std::int64_t> parseSignedInteger(std::string_view text) noexcept {
    const auto trimmed = trimAscii(text);
    if (trimmed.empty()) {
        return std::nullopt;
    }

    bool negative = false;
    std::string_view digits = trimmed;
    if (digits.front() == '-') {
        negative = true;
        digits.remove_prefix(1);
    } else if (digits.front() == '+') {
        digits.remove_prefix(1);
    }
    if (digits.empty()) {
        return std::nullopt;
    }

    std::uint64_t magnitude = 0;
    const char* begin = digits.data();
    const char* end = digits.data() + digits.size();
    std::from_chars_result res{};
    if (digits.size() > 2 && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
        res = std::from_chars(begin + 2, end, magnitude, 16);
    } else {
        res = std::from_chars(begin, end, magnitude, 10);
    }

    if (res.ec != std::errc{} || res.ptr != end ||
        magnitude > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return std::nullopt;
    }

    const auto signedVal = static_cast<std::int64_t>(magnitude);
    return negative ? -signedVal : signedVal;
}

std::optional<KeyCombo> parseNumericKeyCode(
    std::int64_t code,
    KeyEncoding encoding,
    std::uint8_t extraModifiers) noexcept {
    if (code <= 0 || code > 0xFFFF) {
        return std::nullopt;
    }

    const auto modMask = static_cast<std::uint8_t>(extraModifiers & ModifierFlags::Mask);
    if (encoding == KeyEncoding::Win32Vk) {
        const auto mapped = dxScanCodeFromWin32Vk(static_cast<std::uint32_t>(code));
        if (!mapped || *mapped == 0) {
            return std::nullopt;
        }
        return KeyCombo{
            .device = deviceFromDxScanCode(*mapped),
            .dxScanCode = *mapped,
            .modifiers = modMask,
        };
    }

    const auto scanCode = static_cast<std::uint32_t>(code);
    if (!findByDxScanCode(scanCode)) {
        return std::nullopt;
    }
    return KeyCombo{
        .device = deviceFromDxScanCode(scanCode),
        .dxScanCode = scanCode,
        .modifiers = modMask,
    };
}

std::optional<KeyCombo> parseKeyValue(
    std::string_view raw,
    KeyEncoding encoding,
    std::uint8_t extraModifiers) noexcept {
    const auto trimmed = trimAscii(raw);
    if (isUnboundSentinel(trimmed)) {
        return std::nullopt;
    }

    const auto modMask = static_cast<std::uint8_t>(extraModifiers & ModifierFlags::Mask);

    if (encoding == KeyEncoding::ReShadeTuple) {
        return parseReShadeTuple(trimmed, modMask);
    }

    if (encoding == KeyEncoding::Win32Vk) {
        if (const auto num = parseSignedInteger(trimmed)) {
            return parseNumericKeyCode(*num, KeyEncoding::Win32Vk, modMask);
        }
        if (auto combo = parseKeyCombo(trimmed); combo && combo->isBound()) {
            combo->modifiers = static_cast<std::uint8_t>(combo->modifiers | modMask);
            return combo->normalized();
        }
        return std::nullopt;
    }

    if (encoding == KeyEncoding::DxScanCode) {
        if (const auto num = parseSignedInteger(trimmed)) {
            return parseNumericKeyCode(*num, KeyEncoding::DxScanCode, modMask);
        }
        if (auto combo = parseKeyCombo(trimmed); combo && combo->isBound()) {
            combo->modifiers = static_cast<std::uint8_t>(combo->modifiers | modMask);
            return combo->normalized();
        }
        return std::nullopt;
    }

    if (encoding == KeyEncoding::KeyName) {
        if (auto combo = parseKeyCombo(trimmed); combo && combo->isBound()) {
            combo->modifiers = static_cast<std::uint8_t>(combo->modifiers | modMask);
            return combo->normalized();
        }
        return std::nullopt;
    }

    // KeyEncoding::Auto
    const bool isHex = trimmed.size() > 2 && trimmed[0] == '0' &&
                       (trimmed[1] == 'x' || trimmed[1] == 'X');
    if (const auto num = parseSignedInteger(trimmed)) {
        if (isHex || *num >= 10) {
            return parseNumericKeyCode(*num, KeyEncoding::DxScanCode, modMask);
        }
    }

    if (auto combo = parseKeyCombo(trimmed); combo && combo->isBound()) {
        combo->modifiers = static_cast<std::uint8_t>(combo->modifiers | modMask);
        return combo->normalized();
    }

    if (const auto num = parseSignedInteger(trimmed)) {
        return parseNumericKeyCode(*num, KeyEncoding::DxScanCode, modMask);
    }

    return std::nullopt;
}

std::optional<InputContextScope> parseScopeString(std::string_view text) noexcept {
    const auto trimmed = trimAscii(text);
    if (ciEquals(trimmed, "gameplay")) {
        return InputContextScope::Gameplay;
    }
    if (ciEquals(trimmed, "menu_only") || ciEquals(trimmed, "menuonly") ||
        ciEquals(trimmed, "menu")) {
        return InputContextScope::MenuOnly;
    }
    if (ciEquals(trimmed, "global")) {
        return InputContextScope::Global;
    }
    return std::nullopt;
}

std::optional<KeyEncoding> parseEncodingString(std::string_view text) noexcept {
    const auto trimmed = trimAscii(text);
    if (ciEquals(trimmed, "auto")) {
        return KeyEncoding::Auto;
    }
    if (ciEquals(trimmed, "dxscancode") || ciEquals(trimmed, "dx_scancode") ||
        ciEquals(trimmed, "scancode")) {
        return KeyEncoding::DxScanCode;
    }
    if (ciEquals(trimmed, "win32vk") || ciEquals(trimmed, "win32_vk") ||
        ciEquals(trimmed, "vk")) {
        return KeyEncoding::Win32Vk;
    }
    if (ciEquals(trimmed, "keyname") || ciEquals(trimmed, "key_name") ||
        ciEquals(trimmed, "name")) {
        return KeyEncoding::KeyName;
    }
    if (ciEquals(trimmed, "reshade_tuple") || ciEquals(trimmed, "reshade")) {
        return KeyEncoding::ReShadeTuple;
    }
    return std::nullopt;
}

void appendScanResult(PassiveScanResult& target, PassiveScanResult&& source) {
    target.entries.reserve(target.entries.size() + source.entries.size());
    for (auto& entry : source.entries) {
        target.entries.push_back(std::move(entry));
    }
    target.diagnostics.filesScanned += source.diagnostics.filesScanned;
    target.diagnostics.filesSkipped += source.diagnostics.filesSkipped;
    target.diagnostics.warnings.reserve(
        target.diagnostics.warnings.size() + source.diagnostics.warnings.size());
    for (auto& warning : source.diagnostics.warnings) {
        target.diagnostics.warnings.push_back(std::move(warning));
    }
}

}  // namespace keybind::scanners
