#include "pch.h"

#include "runtime/McmHelperRuntimeResolver.h"

#include "keybind/scanners/ScannerCommon.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace kbi::runtime {
namespace {

[[nodiscard]] std::optional<RE::FormID> parseHexFormId(std::string_view text) noexcept {
    auto trimmed = keybind::scanners::trimAscii(text);
    if (trimmed.size() > 2 && trimmed[0] == '0' &&
        (trimmed[1] == 'x' || trimmed[1] == 'X')) {
        trimmed.remove_prefix(2);
    }
    if (trimmed.empty()) {
        return std::nullopt;
    }

    RE::FormID formId = 0;
    const auto res =
        std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), formId, 16);
    if (res.ec != std::errc{} || res.ptr != trimmed.data() + trimmed.size()) {
        return std::nullopt;
    }
    return formId;
}

}  // namespace

std::optional<std::uint32_t> resolveMcmHelperGlobalValue(std::string_view sourceForm) {
    const auto trimmed = keybind::scanners::trimAscii(sourceForm);
    if (trimmed.empty()) {
        return std::nullopt;
    }

    auto* dataHandler = RE::TESDataHandler::GetSingleton();
    if (!dataHandler) {
        return std::nullopt;
    }

    RE::TESGlobal* global = nullptr;
    const auto pipe = trimmed.find('|');
    if (pipe != std::string_view::npos) {
        const auto modName = keybind::scanners::trimAscii(trimmed.substr(0, pipe));
        const auto formIdOpt = parseHexFormId(trimmed.substr(pipe + 1));
        if (modName.empty() || !formIdOpt) {
            return std::nullopt;
        }
        global = dataHandler->LookupForm<RE::TESGlobal>(*formIdOpt, modName);
    } else if (const auto formIdOpt = parseHexFormId(trimmed)) {
        global = RE::TESForm::LookupByID<RE::TESGlobal>(*formIdOpt);
    }

    if (!global || !std::isfinite(global->value)) {
        return std::nullopt;
    }

    const long rounded = std::lround(global->value);
    if (rounded < 0 || rounded > 281) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(rounded);
}

}  // namespace kbi::runtime
