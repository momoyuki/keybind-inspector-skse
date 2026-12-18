#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace kbi::runtime {

[[nodiscard]] std::optional<std::uint32_t> resolveMcmHelperGlobalValue(
    std::string_view sourceForm);

}  // namespace kbi::runtime
