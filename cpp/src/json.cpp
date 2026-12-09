#include "libriichi/json.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace libriichi::json {

const Value* Value::find(std::string_view key) const noexcept {
    const auto* obj = std::get_if<Object>(&data);
    if (!obj) return nullptr;
    for (const auto& [k, v] : *obj) {
        if (k == key) return &v;
    }
    return nullptr;
}

std::string_view Value::as_string(std::string_view context) const {
    if (const auto* p = std::get_if<std::string>(&data)) {
        return *p;
    }
    throw std::runtime_error("expected JSON string" + (context.empty() ? "" : " for " + std::string(context)));
}

bool Value::as_bool(std::string_view context) const {
    if (const auto* p = std::get_if<bool>(&data)) {
        return *p;
    }
    throw std::runtime_error("expected JSON boolean" + (context.empty() ? "" : " for " + std::string(context)));
}

std::int64_t Value::as_i64(std::string_view context) const {
    if (const auto* p = std::get_if<std::int64_t>(&data)) {
        return *p;
    }
    if (const auto* p = std::get_if<std::uint64_t>(&data)) {
        if (*p <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return static_cast<std::int64_t>(*p);
        }
    }
    throw std::runtime_error("expected JSON integer" + (context.empty() ? "" : " for " + std::string(context)));
}

std::uint64_t Value::as_u64(std::string_view context) const {
    if (const auto* p = std::get_if<std::uint64_t>(&data)) {
        return *p;
    }
    if (const auto* p = std::get_if<std::int64_t>(&data)) {
        if (*p >= 0) {
            return static_cast<std::uint64_t>(*p);
        }
    }
    throw std::runtime_error("expected JSON unsigned integer" + (context.empty() ? "" : " for " + std::string(context)));
}

double Value::as_f64(std::string_view context) const {
    if (const auto* p = std::get_if<double>(&data)) {
        return *p;
    }
    if (const auto* p = std::get_if<std::int64_t>(&data)) {
        return static_cast<double>(*p);
    }
    if (const auto* p = std::get_if<std::uint64_t>(&data)) {
        return static_cast<double>(*p);
    }
    throw std::runtime_error("expected JSON number" + (context.empty() ? "" : " for " + std::string(context)));
}

const Array& Value::as_array(std::string_view context) const {
    if (const auto* p = std::get_if<Array>(&data)) {
        return *p;
    }
    throw std::runtime_error("expected JSON array" + (context.empty() ? "" : " for " + std::string(context)));
}

const Object& Value::as_object(std::string_view context) const {
    if (const auto* p = std::get_if<Object>(&data)) {
        return *p;
    }
    throw std::runtime_error("expected JSON object" + (context.empty() ? "" : " for " + std::string(context)));
}

namespace {

class Parser {
public:
    explicit Parser(std::string_view input) noexcept : s_(input) {}

    Value parse_root() {
        skip_ws();
        Value v = parse_value(0);
        skip_ws();
        if (pos_ != s_.size()) {
            fail("unexpected trailing characters in JSON");
        }
        return v;
    }

private:
    static constexpr int kMaxDepth = 128;

    [[noreturn]] void fail(std::string_view msg) const {
        throw std::runtime_error(std::string(msg) + " at offset " + std::to_string(pos_));
    }

    void skip_ws() noexcept {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= s_.size()) fail("unexpected end of JSON");
        return s_[pos_];
    }

    char get() {
        const char c = peek();
        ++pos_;
        return c;
    }

    void expect(char expected) {
        const char c = get();
        if (c != expected) {
            fail(std::string("expected '") + expected + "'");
        }
    }

    Value parse_value(int depth) {
        if (depth > kMaxDepth) fail("JSON nesting depth exceeded");
        skip_ws();
        const char c = peek();
        switch (c) {
            case 'n': return parse_null();
            case 't':
            case 'f': return parse_bool();
            case '"': return Value{parse_string()};
            case '[': return parse_array(depth + 1);
            case '{': return parse_object(depth + 1);
            default:
                if (c == '-' || (c >= '0' && c <= '9')) {
                    return parse_number();
                }
                fail("unexpected character in JSON");
        }
    }

    Value parse_null() {
        if (s_.substr(pos_, 4) == "null") {
            pos_ += 4;
            return Value{nullptr};
        }
        fail("invalid literal");
    }

    Value parse_bool() {
        if (s_.substr(pos_, 4) == "true") {
            pos_ += 4;
            return Value{true};
        }
        if (s_.substr(pos_, 5) == "false") {
            pos_ += 5;
            return Value{false};
        }
        fail("invalid boolean literal");
    }

    std::uint32_t parse_hex4() {
        if (pos_ + 4 > s_.size()) fail("incomplete \\uXXXX escape");
        std::uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<std::uint32_t>(c - 'A' + 10);
            else fail("invalid hex digit in \\u escape");
        }
        return val;
    }

    static void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    std::string parse_string() {
        expect('"');
        std::string out;
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') {
                return out;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                fail("unescaped control character in JSON string");
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            const char esc = get();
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
                    std::uint32_t cp = parse_hex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 2 > s_.size() || s_[pos_] != '\\' || s_[pos_ + 1] != 'u') {
                            fail("unpaired high surrogate in JSON string");
                        }
                        pos_ += 2;
                        const std::uint32_t low = parse_hex4();
                        if (low < 0xDC00 || low > 0xDFFF) {
                            fail("invalid low surrogate in JSON string");
                        }
                        cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        fail("unexpected low surrogate in JSON string");
                    }
                    append_utf8(out, cp);
                    break;
                }
                default:
                    fail("invalid escape sequence in JSON string");
            }
        }
        fail("unterminated JSON string");
    }

    Value parse_number() {
        const std::size_t start = pos_;
        bool is_float = false;
        const bool negative = (s_[pos_] == '-');
        if (negative) ++pos_;

        if (pos_ >= s_.size()) fail("invalid JSON number");
        if (s_[pos_] == '0') {
            ++pos_;
            if (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                fail("leading zero in JSON number");
            }
        } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        } else {
            fail("invalid JSON number");
        }

        if (pos_ < s_.size() && s_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                fail("expected digit after '.' in JSON number");
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }

        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                fail("expected digit in exponent of JSON number");
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }

        const char* first = s_.data() + start;
        const char* last = s_.data() + pos_;
        if (!is_float) {
            if (negative) {
                std::int64_t val = 0;
                const auto res = std::from_chars(first, last, val);
                if (res.ec == std::errc{} && res.ptr == last) {
                    return Value{val};
                }
            } else {
                std::uint64_t val = 0;
                const auto res = std::from_chars(first, last, val);
                if (res.ec == std::errc{} && res.ptr == last) {
                    if (val <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                        return Value{static_cast<std::int64_t>(val)};
                    }
                    return Value{val};
                }
            }
        }

        double d = 0.0;
        const auto res = std::from_chars(first, last, d);
        if (res.ec != std::errc{} || res.ptr != last || !std::isfinite(d)) {
            fail("JSON number out of range");
        }
        return Value{d};
    }

    Value parse_array(int depth) {
        expect('[');
        Array arr;
        skip_ws();
        if (peek() == ']') {
            ++pos_;
            return Value{std::move(arr)};
        }
        while (true) {
            arr.push_back(parse_value(depth));
            skip_ws();
            const char c = get();
            if (c == ']') break;
            if (c != ',') fail("expected ',' or ']' in JSON array");
        }
        return Value{std::move(arr)};
    }

    Value parse_object(int depth) {
        expect('{');
        Object obj;
        skip_ws();
        if (peek() == '}') {
            ++pos_;
            return Value{std::move(obj)};
        }
        while (true) {
            skip_ws();
            if (peek() != '"') fail("expected string key in JSON object");
            std::string k = parse_string();
            skip_ws();
            expect(':');
            Value v = parse_value(depth);
            obj.emplace_back(std::move(k), std::move(v));
            skip_ws();
            const char c = get();
            if (c == '}') break;
            if (c != ',') fail("expected ',' or '}' in JSON object");
        }
        return Value{std::move(obj)};
    }

    std::string_view s_;
    std::size_t pos_ = 0;
};

}  // namespace

Value parse(std::string_view input) {
    return Parser(input).parse_root();
}

void Writer::value_i64(std::int64_t v) {
    comma_if_needed();
    char tmp[32];
    const auto res = std::to_chars(tmp, tmp + sizeof(tmp), v);
    buf_.append(tmp, static_cast<std::size_t>(res.ptr - tmp));
    first_ = false;
}

void Writer::value_u64(std::uint64_t v) {
    comma_if_needed();
    char tmp[32];
    const auto res = std::to_chars(tmp, tmp + sizeof(tmp), v);
    buf_.append(tmp, static_cast<std::size_t>(res.ptr - tmp));
    first_ = false;
}

void Writer::value_f32(float v) {
    comma_if_needed();
    if (!std::isfinite(v)) {
        buf_ += "null";
    } else {
        char tmp[64];
        const auto res = std::to_chars(tmp, tmp + sizeof(tmp), v);
        buf_.append(tmp, static_cast<std::size_t>(res.ptr - tmp));
    }
    first_ = false;
}

void Writer::value_f64(double v) {
    comma_if_needed();
    if (!std::isfinite(v)) {
        buf_ += "null";
    } else {
        char tmp[64];
        const auto res = std::to_chars(tmp, tmp + sizeof(tmp), v);
        buf_.append(tmp, static_cast<std::size_t>(res.ptr - tmp));
    }
    first_ = false;
}

void Writer::write_escaped_string(std::string_view s) {
    buf_.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': buf_ += "\\\""; break;
            case '\\': buf_ += "\\\\"; break;
            case '\b': buf_ += "\\b"; break;
            case '\f': buf_ += "\\f"; break;
            case '\n': buf_ += "\\n"; break;
            case '\r': buf_ += "\\r"; break;
            case '\t': buf_ += "\\t"; break;
            default:
                if (c < 0x20) {
                    static constexpr char kHex[] = "0123456789abcdef";
                    buf_ += "\\u00";
                    buf_.push_back(kHex[(c >> 4) & 0xF]);
                    buf_.push_back(kHex[c & 0xF]);
                } else {
                    buf_.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    buf_.push_back('"');
}

}  // namespace libriichi::json
