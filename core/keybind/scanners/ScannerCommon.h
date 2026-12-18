#pragma once

#include "keybind/KeybindModels.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace keybind::scanners {

enum class KeyEncoding : std::uint8_t {
    Auto = 0,
    DxScanCode = 1,
    Win32Vk = 2,
    KeyName = 3,
    ReShadeTuple = 4,
};

struct PassiveScanEnvironment {
    std::filesystem::path dataDir;
    std::filesystem::path gameRootDir;
    std::filesystem::path profilesJsonPath;
    std::unordered_set<std::string> activePlugins;
    std::unordered_set<std::string> activeDlls;
    bool enforceActiveModFilter{true};
    std::uintmax_t maxConfigFileBytes{2u * 1024u * 1024u};
};

struct PassiveScanDiagnostics {
    std::size_t filesScanned{0};
    std::size_t filesSkipped{0};
    std::vector<std::string> warnings;
};

struct PassiveScanResult {
    std::vector<KeyBindingEntry> entries;
    PassiveScanDiagnostics diagnostics;
};

[[nodiscard]] std::string toLowerAscii(std::string_view value);
[[nodiscard]] std::string_view trimAscii(std::string_view value) noexcept;
[[nodiscard]] bool ciEquals(std::string_view a, std::string_view b) noexcept;
[[nodiscard]] std::string normalizeIdentifier(std::string_view value);

[[nodiscard]] std::optional<std::string> readTextFileLimited(
    const std::filesystem::path& path,
    std::uintmax_t maxBytes,
    std::string* outError = nullptr);

[[nodiscard]] std::filesystem::path resolveGameRootDir(const PassiveScanEnvironment& env);
[[nodiscard]] std::filesystem::path resolveProfilesJsonPath(const PassiveScanEnvironment& env);

[[nodiscard]] std::string pathToUtf8Generic(const std::filesystem::path& path);
[[nodiscard]] std::filesystem::path pathFromUtf8(std::string_view utf8);
[[nodiscard]] std::optional<std::filesystem::path> lexicalRelativePath(
    const std::filesystem::path& path,
    const std::filesystem::path& baseDir);

[[nodiscard]] std::string normalizePathForDisplay(
    const std::filesystem::path& path,
    const std::filesystem::path& baseDir);

[[nodiscard]] std::string normalizePathKey(
    const std::filesystem::path& path,
    const std::filesystem::path& baseDir);

[[nodiscard]] std::uint8_t modifierFlagFromScanCode(std::uint32_t dxScanCode) noexcept;
[[nodiscard]] std::uint8_t modifierFlagFromWin32Vk(std::uint32_t win32Vk) noexcept;

[[nodiscard]] std::optional<std::int64_t> parseSignedInteger(std::string_view text) noexcept;

[[nodiscard]] std::optional<KeyCombo> parseNumericKeyCode(
    std::int64_t code,
    KeyEncoding encoding = KeyEncoding::Auto,
    std::uint8_t extraModifiers = ModifierFlags::None) noexcept;

[[nodiscard]] std::optional<KeyCombo> parseKeyValue(
    std::string_view raw,
    KeyEncoding encoding = KeyEncoding::Auto,
    std::uint8_t extraModifiers = ModifierFlags::None) noexcept;

[[nodiscard]] std::optional<InputContextScope> parseScopeString(std::string_view text) noexcept;
[[nodiscard]] std::optional<KeyEncoding> parseEncodingString(std::string_view text) noexcept;

void appendScanResult(PassiveScanResult& target, PassiveScanResult&& source);

}  // namespace keybind::scanners
