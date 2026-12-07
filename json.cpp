#include "noticewise/json.hpp"

#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace noticewise {
namespace {

class JsonParser {
public:
    JsonParser(std::string_view input, std::size_t max_depth)
        : input_(input), max_depth_(max_depth) {}

    JsonValue parse() {
        skip_ws();
        JsonValue val = parse_value(0);
        skip_ws();
        if (pos_ != input_.size()) {
            throw std::runtime_error("Trailing characters after JSON value.");
        }
        return val;
    }

private:
    void skip_ws() noexcept {
        while (pos_ < input_.size() &&
               (input_[pos_] == ' ' || input_[pos_] == '\t' ||
                input_[pos_] == '\n' || input_[pos_] == '\r')) {
            ++pos_;
        }
    }

    char peek() const {
        if (pos_ >= input_.size()) {
            throw std::runtime_error("Unexpected end of JSON input.");
        }
        return input_[pos_];
    }

    JsonValue parse_value(std::size_t depth) {
        if (depth > max_depth_) {
            throw std::runtime_error("JSON nesting depth limit exceeded.");
        }
        skip_ws();
        const char ch = peek();
        if (ch == '{') return parse_object(depth + 1);
        if (ch == '[') return parse_array(depth + 1);
        if (ch == '"') return JsonValue(parse_string());
        if (ch == 't') return parse_literal("true", JsonValue(true));
        if (ch == 'f') return parse_literal("false", JsonValue(false));
        if (ch == 'n') return parse_literal("null", JsonValue(nullptr));
        if (ch == '-' || (ch >= '0' && ch <= '9')) return parse_number();
        throw std::runtime_error("Invalid JSON token.");
    }

    JsonValue parse_literal(std::string_view lit, JsonValue value) {
        if (input_.substr(pos_, lit.size()) != lit) {
            throw std::runtime_error("Invalid JSON literal.");
        }
        pos_ += lit.size();
        return value;
    }

    static void append_utf8(std::string& out, unsigned int cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    unsigned int parse_hex4() {
        if (pos_ + 4 > input_.size()) {
            throw std::runtime_error("Truncated unicode escape in JSON string.");
        }
        unsigned int val = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<unsigned int>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<unsigned int>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<unsigned int>(c - 'A' + 10);
            else throw std::runtime_error("Invalid hex digit in JSON unicode escape.");
        }
        return val;
    }

    std::string parse_string() {
        if (peek() != '"') {
            throw std::runtime_error("Expected '\"' to start JSON string.");
        }
        ++pos_;
        std::string out;
        while (pos_ < input_.size()) {
            const char ch = input_[pos_++];
            if (ch == '"') {
                return out;
            }
            if (ch == '\\') {
                if (pos_ >= input_.size()) {
                    throw std::runtime_error("Unterminated escape in JSON string.");
                }
                const char esc = input_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned int cp = parse_hex4();
                        if (cp >= 0xD800 && cp <= 0xDBFF &&
                            pos_ + 2 <= input_.size() &&
                            input_[pos_] == '\\' && input_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            const unsigned int low = parse_hex4();
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        throw std::runtime_error("Invalid escape sequence in JSON string.");
                }
            } else {
                out.push_back(ch);
            }
        }
        throw std::runtime_error("Unterminated JSON string.");
    }

    JsonValue parse_number() {
        const std::size_t start = pos_;
        if (input_[pos_] == '-') ++pos_;
        while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) ++pos_;
        if (pos_ < input_.size() && input_[pos_] == '.') {
            ++pos_;
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) ++pos_;
        }
        if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) ++pos_;
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) ++pos_;
        }
        const std::string token(input_.substr(start, pos_ - start));
        try {
            return JsonValue(std::stod(token));
        } catch (...) {
            throw std::runtime_error("Invalid JSON number.");
        }
    }

    JsonValue parse_array(std::size_t depth) {
        ++pos_;  // '['
        JsonValue::Array arr;
        skip_ws();
        if (peek() == ']') {
            ++pos_;
            return JsonValue(std::move(arr));
        }
        while (true) {
            arr.push_back(parse_value(depth));
            skip_ws();
            const char ch = peek();
            if (ch == ']') {
                ++pos_;
                return JsonValue(std::move(arr));
            }
            if (ch != ',') {
                throw std::runtime_error("Expected ',' or ']' in JSON array.");
            }
            ++pos_;
        }
    }

    JsonValue parse_object(std::size_t depth) {
        ++pos_;  // '{'
        JsonValue::Object obj;
        skip_ws();
        if (peek() == '}') {
            ++pos_;
            return JsonValue(std::move(obj));
        }
        while (true) {
            skip_ws();
            std::string key = parse_string();
            skip_ws();
            if (peek() != ':') {
                throw std::runtime_error("Expected ':' after JSON object key.");
            }
            ++pos_;
            obj[std::move(key)] = parse_value(depth);
            skip_ws();
            const char ch = peek();
            if (ch == '}') {
                ++pos_;
                return JsonValue(std::move(obj));
            }
            if (ch != ',') {
                throw std::runtime_error("Expected ',' or '}' in JSON object.");
            }
            ++pos_;
        }
    }

    std::string_view input_;
    std::size_t max_depth_;
    std::size_t pos_ = 0;
};

}  // namespace

bool JsonValue::as_bool(bool fallback) const noexcept {
    return is_bool() ? std::get<bool>(data_) : fallback;
}

double JsonValue::as_number(double fallback) const noexcept {
    return is_number() ? std::get<double>(data_) : fallback;
}

const std::string& JsonValue::as_string() const {
    return std::get<std::string>(data_);
}

const JsonValue::Array& JsonValue::as_array() const {
    return std::get<Array>(data_);
}

const JsonValue::Object& JsonValue::as_object() const {
    return std::get<Object>(data_);
}

const JsonValue* JsonValue::find(const std::string& key) const noexcept {
    if (!is_object()) {
        return nullptr;
    }
    const auto& obj = std::get<Object>(data_);
    const auto it = obj.find(key);
    return it == obj.end() ? nullptr : &it->second;
}

std::string JsonValue::get_string(const std::string& key, std::string_view fallback) const {
    const JsonValue* found = find(key);
    if (found != nullptr && found->is_string() && !found->as_string().empty()) {
        return found->as_string();
    }
    return std::string(fallback);
}

std::string json_escape(std::string_view text) {
    std::ostringstream oss;
    for (char ch : text) {
        const auto byte = static_cast<unsigned char>(ch);
        switch (ch) {
            case '"': oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (byte < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(byte) << std::dec;
                } else {
                    oss << ch;
                }
        }
    }
    return oss.str();
}

std::string JsonValue::dump() const {
    if (is_null()) return "null";
    if (is_bool()) return std::get<bool>(data_) ? "true" : "false";
    if (is_number()) {
        const double v = std::get<double>(data_);
        if (std::floor(v) == v && std::abs(v) < 1e15) {
            return std::to_string(static_cast<long long>(v));
        }
        std::ostringstream oss;
        oss << v;
        return oss.str();
    }
    if (is_string()) {
        return "\"" + json_escape(std::get<std::string>(data_)) + "\"";
    }
    if (is_array()) {
        std::string out = "[";
        const auto& arr = std::get<Array>(data_);
        for (std::size_t i = 0; i < arr.size(); ++i) {
            if (i > 0) out += ",";
            out += arr[i].dump();
        }
        out += "]";
        return out;
    }
    std::string out = "{";
    const auto& obj = std::get<Object>(data_);
    bool first = true;
    for (const auto& [k, v] : obj) {
        if (!first) out += ",";
        first = false;
        out += "\"" + json_escape(k) + "\":" + v.dump();
    }
    out += "}";
    return out;
}

JsonValue parse_json(std::string_view input, std::size_t max_depth) {
    return JsonParser(input, max_depth).parse();
}

}  // namespace noticewise
