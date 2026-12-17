#include "keybind/scanners/SimpleIni.h"

#include "keybind/scanners/ScannerCommon.h"

namespace keybind::scanners {
namespace {

[[nodiscard]] std::string_view stripInlineCommentOutsideQuotes(std::string_view raw) noexcept {
    bool inDoubleQuote = false;
    bool inSingleQuote = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char ch = raw[i];
        if (ch == '"' && !inSingleQuote) {
            inDoubleQuote = !inDoubleQuote;
        } else if (ch == '\'' && !inDoubleQuote) {
            inSingleQuote = !inSingleQuote;
        } else if (!inDoubleQuote && !inSingleQuote && (ch == ';' || ch == '#')) {
            return raw.substr(0, i);
        }
    }
    return raw;
}

[[nodiscard]] std::string_view stripBalancedQuotes(std::string_view text) noexcept {
    if (text.size() >= 2 &&
        ((text.front() == '"' && text.back() == '"') ||
         (text.front() == '\'' && text.back() == '\''))) {
        return text.substr(1, text.size() - 2);
    }
    return text;
}

}  // namespace

std::optional<std::string_view> IniDocument::get(
    std::string_view section,
    std::string_view key) const noexcept {
    // Reverse scan so later entries override earlier ones.
    for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
        if (ciEquals(it->section, section) && ciEquals(it->key, key)) {
            return std::string_view{it->value};
        }
    }
    return std::nullopt;
}

std::vector<IniEntry> IniDocument::entriesInSection(std::string_view section) const {
    std::vector<IniEntry> result;
    for (const auto& entry : entries) {
        if (ciEquals(entry.section, section)) {
            result.push_back(entry);
        }
    }
    return result;
}

IniDocument parseIni(std::string_view text) {
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }

    IniDocument doc;
    std::string currentSection;
    std::size_t lineNumber = 0;

    std::size_t start = 0;
    while (start <= text.size()) {
        ++lineNumber;
        const auto nl = text.find('\n', start);
        auto line = (nl == std::string_view::npos)
                        ? text.substr(start)
                        : text.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }

        const auto trimmed = trimAscii(line);
        if (!trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
            if (trimmed.front() == '[') {
                const auto close = trimmed.find(']');
                if (close != std::string_view::npos) {
                    currentSection = std::string(trimAscii(trimmed.substr(1, close - 1)));
                }
            } else if (const auto eq = trimmed.find('='); eq != std::string_view::npos) {
                const auto key = trimAscii(trimmed.substr(0, eq));
                const auto rawValue =
                    trimAscii(stripInlineCommentOutsideQuotes(trimmed.substr(eq + 1)));
                const auto value = stripBalancedQuotes(rawValue);
                if (!key.empty()) {
                    doc.entries.push_back(IniEntry{
                        .section = currentSection,
                        .key = std::string(key),
                        .value = std::string(value),
                        .lineNumber = lineNumber,
                    });
                }
            }
        }

        if (nl == std::string_view::npos) {
            break;
        }
        start = nl + 1;
    }

    return doc;
}

}  // namespace keybind::scanners
