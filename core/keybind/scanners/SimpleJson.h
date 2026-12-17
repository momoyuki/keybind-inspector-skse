#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace keybind::scanners {

struct JsonValue {
    using ArrayType = std::vector<JsonValue>;
    using ObjectType = std::vector<std::pair<std::string, JsonValue>>;
    using StorageType =
        std::variant<std::nullptr_t, bool, std::int64_t, double, std::string, ArrayType, ObjectType>;

    StorageType storage{nullptr};

    [[nodiscard]] bool isNull() const noexcept {
        return std::holds_alternative<std::nullptr_t>(storage);
    }
    [[nodiscard]] bool isBool() const noexcept {
        return std::holds_alternative<bool>(storage);
    }
    [[nodiscard]] bool isInt() const noexcept {
        return std::holds_alternative<std::int64_t>(storage);
    }
    [[nodiscard]] bool isDouble() const noexcept {
        return std::holds_alternative<double>(storage);
    }
    [[nodiscard]] bool isNumber() const noexcept {
        return isInt() || isDouble();
    }
    [[nodiscard]] bool isString() const noexcept {
        return std::holds_alternative<std::string>(storage);
    }
    [[nodiscard]] bool isArray() const noexcept {
        return std::holds_alternative<ArrayType>(storage);
    }
    [[nodiscard]] bool isObject() const noexcept {
        return std::holds_alternative<ObjectType>(storage);
    }

    [[nodiscard]] std::optional<bool> asBool() const noexcept;
    [[nodiscard]] std::optional<std::int64_t> asInt() const noexcept;
    [[nodiscard]] std::optional<double> asDouble() const noexcept;
    [[nodiscard]] std::optional<std::string_view> asString() const noexcept;

    [[nodiscard]] const ArrayType* asArray() const noexcept {
        return std::get_if<ArrayType>(&storage);
    }
    [[nodiscard]] const ObjectType* asObject() const noexcept {
        return std::get_if<ObjectType>(&storage);
    }

    [[nodiscard]] const JsonValue* find(std::string_view key) const noexcept;
    [[nodiscard]] const JsonValue* findCaseInsensitive(std::string_view key) const noexcept;
    [[nodiscard]] const JsonValue* findByPath(std::string_view dottedPath) const noexcept;
};

[[nodiscard]] std::optional<JsonValue> parseJson(
    std::string_view text,
    std::string* outError = nullptr);

}  // namespace keybind::scanners
