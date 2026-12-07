#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace noticewise {

/// Lightweight, dependency-free JSON value supporting depth-limited parsing and safe serialization.
class JsonValue {
public:
    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue>;
    using Storage = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;

    JsonValue() : data_(nullptr) {}
    JsonValue(std::nullptr_t) : data_(nullptr) {}
    JsonValue(bool v) : data_(v) {}
    JsonValue(int v) : data_(static_cast<double>(v)) {}
    JsonValue(double v) : data_(v) {}
    JsonValue(const char* v) : data_(std::string(v)) {}
    JsonValue(std::string v) : data_(std::move(v)) {}
    JsonValue(Array v) : data_(std::move(v)) {}
    JsonValue(Object v) : data_(std::move(v)) {}

    [[nodiscard]] bool is_null() const noexcept { return std::holds_alternative<std::nullptr_t>(data_); }
    [[nodiscard]] bool is_bool() const noexcept { return std::holds_alternative<bool>(data_); }
    [[nodiscard]] bool is_number() const noexcept { return std::holds_alternative<double>(data_); }
    [[nodiscard]] bool is_string() const noexcept { return std::holds_alternative<std::string>(data_); }
    [[nodiscard]] bool is_array() const noexcept { return std::holds_alternative<Array>(data_); }
    [[nodiscard]] bool is_object() const noexcept { return std::holds_alternative<Object>(data_); }

    [[nodiscard]] bool as_bool(bool fallback = false) const noexcept;
    [[nodiscard]] double as_number(double fallback = 0.0) const noexcept;
    [[nodiscard]] const std::string& as_string() const;
    [[nodiscard]] const Array& as_array() const;
    [[nodiscard]] const Object& as_object() const;

    [[nodiscard]] const JsonValue* find(const std::string& key) const noexcept;
    [[nodiscard]] std::string get_string(const std::string& key, std::string_view fallback = "") const;

    [[nodiscard]] std::string dump() const;

private:
    Storage data_;
};

/// Parse a JSON document with recursion depth capped at `max_depth` (DoS protection).
/// Throws std::runtime_error on malformed JSON or excessive nesting.
[[nodiscard]] JsonValue parse_json(std::string_view input, std::size_t max_depth = 32);

/// Escape a UTF-8 string for JSON emission.
[[nodiscard]] std::string json_escape(std::string_view text);

}  // namespace noticewise
