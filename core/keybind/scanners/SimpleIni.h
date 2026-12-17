#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace keybind::scanners {

struct IniEntry {
    std::string section;
    std::string key;
    std::string value;
    std::size_t lineNumber{0};
};

struct IniDocument {
    std::vector<IniEntry> entries;

    [[nodiscard]] std::optional<std::string_view> get(
        std::string_view section,
        std::string_view key) const noexcept;

    [[nodiscard]] std::vector<IniEntry> entriesInSection(std::string_view section) const;
};

[[nodiscard]] IniDocument parseIni(std::string_view text);

}  // namespace keybind::scanners
