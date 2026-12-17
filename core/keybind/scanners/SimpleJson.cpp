#include "keybind/scanners/SimpleJson.h"

#include "keybind/scanners/ScannerCommon.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>

namespace keybind::scanners {
namespace {

constexpr std::size_t kMaxJsonDepth = 64;

void appendUtf8CodePoint(std::uint32_t codePoint, std::string& out) {
    if (codePoint <= 0x7Fu) {
        out.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((codePoint >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    } else if (codePoint <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((codePoint >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    } else if (codePoint <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | ((codePoint >> 18) & 0x07u)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    }
}

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : input_(input) {
        // Strip UTF-8 BOM if passed directly.
        if (input_.size() >= 3 &&
            static_cast<unsigned char>(input_[0]) == 0xEF &&
            static_cast<unsigned char>(input_[1]) == 0xBB &&
            static_cast<unsigned char>(input_[2]) == 0xBF) {
            pos_ = 3;
        }
    }

    [[nodiscard]] std::optional<JsonValue> parseRoot(std::string* outError) {
        skipWhitespaceAndComments();
        if (eof()) {
            setError("Empty JSON input");
            if (outError) {
                *outError = error_;
            }
            return std::nullopt;
        }

        auto root = parseValue(0);
        if (!root) {
            if (outError) {
                *outError = error_;
            }
            return std::nullopt;
        }

        skipWhitespaceAndComments();
        if (!eof()) {
            setError("Unexpected trailing characters after JSON root");
            if (outError) {
                *outError = error_;
            }
            return std::nullopt;
        }
        return root;
    }

private:
    std::string_view input_;
    std::size_t pos_{0};
    std::string error_;

    [[nodiscard]] bool eof() const noexcept {
        return pos_ >= input_.size();
    }

    [[nodiscard]] char peek(std::size_t offset = 0) const noexcept {
        return (pos_ + offset < input_.size()) ? input_[pos_ + offset] : '\0';
    }

    void setError(std::string msg) {
        if (error_.empty()) {
            error_ = std::move(msg);
        }
    }

    void skipWhitespaceAndComments() noexcept {
        while (!eof()) {
            const char ch = peek();
            if (std::isspace(static_cast<unsigned char>(ch)) != 0) {
                ++pos_;
                continue;
            }
            if (ch == '/' && peek(1) == '/') {
                pos_ += 2;
                while (!eof() && peek() != '\n' && peek() != '\r') {
                    ++pos_;
                }
                continue;
            }
            if (ch == '/' && peek(1) == '*') {
                pos_ += 2;
                while (!eof()) {
                    if (peek() == '*' && peek(1) == '/') {
                        pos_ += 2;
                        break;
                    }
                    ++pos_;
                }
                continue;
            }
            break;
        }
    }

    [[nodiscard]] std::optional<std::uint16_t> parseHex4() noexcept {
        if (pos_ + 4 > input_.size()) {
            return std::nullopt;
        }
        std::uint16_t val = 0;
        for (int i = 0; i < 4; ++i) {
            const char ch = input_[pos_++];
            val = static_cast<std::uint16_t>(val << 4);
            if (ch >= '0' && ch <= '9') {
                val = static_cast<std::uint16_t>(val | static_cast<std::uint16_t>(ch - '0'));
            } else if (ch >= 'a' && ch <= 'f') {
                val = static_cast<std::uint16_t>(val | static_cast<std::uint16_t>(10 + (ch - 'a')));
            } else if (ch >= 'A' && ch <= 'F') {
                val = static_cast<std::uint16_t>(val | static_cast<std::uint16_t>(10 + (ch - 'A')));
            } else {
                return std::nullopt;
            }
        }
        return val;
    }

    [[nodiscard]] std::optional<std::string> parseString() {
        if (peek() != '"') {
            setError("Expected '\"'");
            return std::nullopt;
        }
        ++pos_;

        std::string out;
        while (!eof()) {
            const char ch = input_[pos_++];
            if (ch == '"') {
                return out;
            }
            if (static_cast<unsigned char>(ch) < 0x20u) {
                setError("Unescaped control character in JSON string");
                return std::nullopt;
            }
            if (ch != '\\') {
                out.push_back(ch);
                continue;
            }

            if (eof()) {
                setError("Unterminated escape sequence in JSON string");
                return std::nullopt;
            }
            const char esc = input_[pos_++];
            switch (esc) {
            case '"':
            case '\\':
            case '/':
                out.push_back(esc);
                break;
            case 'b':
                out.push_back('\b');
                break;
            case 'f':
                out.push_back('\f');
                break;
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            case 'u': {
                const auto unit1 = parseHex4();
                if (!unit1) {
                    setError("Invalid \\uXXXX escape in JSON string");
                    return std::nullopt;
                }
                std::uint32_t codePoint = *unit1;
                if (codePoint >= 0xD800u && codePoint <= 0xDBFFu &&
                    peek() == '\\' && peek(1) == 'u') {
                    const std::size_t savedPos = pos_;
                    pos_ += 2;
                    if (const auto unit2 = parseHex4();
                        unit2 && *unit2 >= 0xDC00u && *unit2 <= 0xDFFFu) {
                        codePoint = 0x10000u +
                                    (((codePoint - 0xD800u) << 10) | (*unit2 - 0xDC00u));
                    } else {
                        pos_ = savedPos;
                    }
                }
                appendUtf8CodePoint(codePoint, out);
                break;
            }
            default:
                setError("Unsupported escape sequence in JSON string");
                return std::nullopt;
            }
        }

        setError("Unterminated JSON string");
        return std::nullopt;
    }

    [[nodiscard]] std::optional<JsonValue> parseNumber() {
        const std::size_t start = pos_;
        if (peek() == '-') {
            ++pos_;
        }
        if (eof() || std::isdigit(static_cast<unsigned char>(peek())) == 0) {
            setError("Invalid JSON number");
            return std::nullopt;
        }
        if (peek() == '0') {
            ++pos_;
        } else {
            while (!eof() && std::isdigit(static_cast<unsigned char>(peek())) != 0) {
                ++pos_;
            }
        }

        bool isFloat = false;
        if (peek() == '.') {
            isFloat = true;
            ++pos_;
            if (eof() || std::isdigit(static_cast<unsigned char>(peek())) == 0) {
                setError("Invalid fractional JSON number");
                return std::nullopt;
            }
            while (!eof() && std::isdigit(static_cast<unsigned char>(peek())) != 0) {
                ++pos_;
            }
        }
        if (peek() == 'e' || peek() == 'E') {
            isFloat = true;
            ++pos_;
            if (peek() == '+' || peek() == '-') {
                ++pos_;
            }
            if (eof() || std::isdigit(static_cast<unsigned char>(peek())) == 0) {
                setError("Invalid exponent in JSON number");
                return std::nullopt;
            }
            while (!eof() && std::isdigit(static_cast<unsigned char>(peek())) != 0) {
                ++pos_;
            }
        }

        const auto token = input_.substr(start, pos_ - start);
        if (!isFloat) {
            std::int64_t intVal = 0;
            const auto res = std::from_chars(token.data(), token.data() + token.size(), intVal, 10);
            if (res.ec == std::errc{} && res.ptr == token.data() + token.size()) {
                return JsonValue{intVal};
            }
        }

        std::string copy(token);
        char* endPtr = nullptr;
        const double dblVal = std::strtod(copy.c_str(), &endPtr);
        if (endPtr != copy.c_str() + copy.size() || !std::isfinite(dblVal)) {
            setError("JSON number out of range");
            return std::nullopt;
        }
        return JsonValue{dblVal};
    }

    [[nodiscard]] std::optional<JsonValue> parseArray(std::size_t depth) {
        ++pos_;  // '['
        JsonValue::ArrayType arr;
        skipWhitespaceAndComments();
        if (peek() == ']') {
            ++pos_;
            return JsonValue{std::move(arr)};
        }

        while (!eof()) {
            skipWhitespaceAndComments();
            if (peek() == ']') {
                ++pos_;
                return JsonValue{std::move(arr)};
            }
            auto elem = parseValue(depth + 1);
            if (!elem) {
                return std::nullopt;
            }
            arr.push_back(std::move(*elem));
            skipWhitespaceAndComments();
            if (peek() == ',') {
                ++pos_;
                skipWhitespaceAndComments();
                continue;
            }
            if (peek() == ']') {
                ++pos_;
                return JsonValue{std::move(arr)};
            }
            setError("Expected ',' or ']' in JSON array");
            return std::nullopt;
        }

        setError("Unterminated JSON array");
        return std::nullopt;
    }

    [[nodiscard]] std::optional<JsonValue> parseObject(std::size_t depth) {
        ++pos_;  // '{'
        JsonValue::ObjectType obj;
        skipWhitespaceAndComments();
        if (peek() == '}') {
            ++pos_;
            return JsonValue{std::move(obj)};
        }

        while (!eof()) {
            skipWhitespaceAndComments();
            if (peek() == '}') {
                ++pos_;
                return JsonValue{std::move(obj)};
            }
            auto key = parseString();
            if (!key) {
                return std::nullopt;
            }
            skipWhitespaceAndComments();
            if (peek() != ':') {
                setError("Expected ':' after JSON object key");
                return std::nullopt;
            }
            ++pos_;
            auto val = parseValue(depth + 1);
            if (!val) {
                return std::nullopt;
            }

            // Last duplicate key wins while preserving order cleanly.
            bool replaced = false;
            for (auto& pair : obj) {
                if (pair.first == *key) {
                    pair.second = std::move(*val);
                    replaced = true;
                    break;
                }
            }
            if (!replaced) {
                obj.emplace_back(std::move(*key), std::move(*val));
            }

            skipWhitespaceAndComments();
            if (peek() == ',') {
                ++pos_;
                skipWhitespaceAndComments();
                continue;
            }
            if (peek() == '}') {
                ++pos_;
                return JsonValue{std::move(obj)};
            }
            setError("Expected ',' or '}' in JSON object");
            return std::nullopt;
        }

        setError("Unterminated JSON object");
        return std::nullopt;
    }

    [[nodiscard]] std::optional<JsonValue> parseValue(std::size_t depth) {
        if (depth > kMaxJsonDepth) {
            setError("JSON nesting depth exceeds limit");
            return std::nullopt;
        }
        skipWhitespaceAndComments();
        if (eof()) {
            setError("Unexpected end of JSON input");
            return std::nullopt;
        }

        const char ch = peek();
        if (ch == '"') {
            auto s = parseString();
            if (!s) {
                return std::nullopt;
            }
            return JsonValue{std::move(*s)};
        }
        if (ch == '{') {
            return parseObject(depth);
        }
        if (ch == '[') {
            return parseArray(depth);
        }
        if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            return parseNumber();
        }
        if (input_.substr(pos_).starts_with("true")) {
            pos_ += 4;
            return JsonValue{true};
        }
        if (input_.substr(pos_).starts_with("false")) {
            pos_ += 5;
            return JsonValue{false};
        }
        if (input_.substr(pos_).starts_with("null")) {
            pos_ += 4;
            return JsonValue{nullptr};
        }

        setError("Unexpected token in JSON input");
        return std::nullopt;
    }
};

}  // namespace

std::optional<bool> JsonValue::asBool() const noexcept {
    if (const auto* b = std::get_if<bool>(&storage)) {
        return *b;
    }
    return std::nullopt;
}

std::optional<std::int64_t> JsonValue::asInt() const noexcept {
    if (const auto* i = std::get_if<std::int64_t>(&storage)) {
        return *i;
    }
    if (const auto* d = std::get_if<double>(&storage)) {
        if (std::isfinite(*d) && std::trunc(*d) == *d &&
            *d >= static_cast<double>(std::numeric_limits<std::int64_t>::min()) &&
            *d <= static_cast<double>(std::numeric_limits<std::int64_t>::max())) {
            return static_cast<std::int64_t>(*d);
        }
    }
    return std::nullopt;
}

std::optional<double> JsonValue::asDouble() const noexcept {
    if (const auto* d = std::get_if<double>(&storage)) {
        return *d;
    }
    if (const auto* i = std::get_if<std::int64_t>(&storage)) {
        return static_cast<double>(*i);
    }
    return std::nullopt;
}

std::optional<std::string_view> JsonValue::asString() const noexcept {
    if (const auto* s = std::get_if<std::string>(&storage)) {
        return std::string_view{*s};
    }
    return std::nullopt;
}

const JsonValue* JsonValue::find(std::string_view key) const noexcept {
    const auto* obj = asObject();
    if (!obj) {
        return nullptr;
    }
    for (const auto& [k, v] : *obj) {
        if (k == key) {
            return &v;
        }
    }
    return nullptr;
}

const JsonValue* JsonValue::findCaseInsensitive(std::string_view key) const noexcept {
    const auto* obj = asObject();
    if (!obj) {
        return nullptr;
    }
    for (const auto& [k, v] : *obj) {
        if (ciEquals(k, key)) {
            return &v;
        }
    }
    return nullptr;
}

const JsonValue* JsonValue::findByPath(std::string_view dottedPath) const noexcept {
    if (dottedPath.empty()) {
        return this;
    }
    const JsonValue* current = this;
    std::size_t start = 0;
    while (start <= dottedPath.size()) {
        const auto dot = dottedPath.find('.', start);
        const auto segment = (dot == std::string_view::npos)
                                 ? dottedPath.substr(start)
                                 : dottedPath.substr(start, dot - start);
        if (segment.empty() || !current) {
            return nullptr;
        }
        current = current->findCaseInsensitive(segment);
        if (!current) {
            return nullptr;
        }
        if (dot == std::string_view::npos) {
            break;
        }
        start = dot + 1;
    }
    return current;
}

std::optional<JsonValue> parseJson(std::string_view text, std::string* outError) {
    JsonParser parser(text);
    return parser.parseRoot(outError);
}

}  // namespace keybind::scanners
