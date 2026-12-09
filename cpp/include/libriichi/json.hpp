#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace libriichi::json {

struct Value;
using Array = std::vector<Value>;
using Object = std::vector<std::pair<std::string, Value>>;

struct Value {
    using Storage = std::variant<
        std::nullptr_t,
        bool,
        std::int64_t,
        std::uint64_t,
        double,
        std::string,
        Array,
        Object>;

    Storage data{nullptr};

    [[nodiscard]] bool is_null() const noexcept { return std::holds_alternative<std::nullptr_t>(data); }
    [[nodiscard]] bool is_bool() const noexcept { return std::holds_alternative<bool>(data); }
    [[nodiscard]] bool is_int() const noexcept {
        return std::holds_alternative<std::int64_t>(data) || std::holds_alternative<std::uint64_t>(data);
    }
    [[nodiscard]] bool is_string() const noexcept { return std::holds_alternative<std::string>(data); }
    [[nodiscard]] bool is_array() const noexcept { return std::holds_alternative<Array>(data); }
    [[nodiscard]] bool is_object() const noexcept { return std::holds_alternative<Object>(data); }

    [[nodiscard]] const Value* find(std::string_view key) const noexcept;
    [[nodiscard]] std::string_view as_string(std::string_view context = "") const;
    [[nodiscard]] bool as_bool(std::string_view context = "") const;
    [[nodiscard]] std::int64_t as_i64(std::string_view context = "") const;
    [[nodiscard]] std::uint64_t as_u64(std::string_view context = "") const;
    [[nodiscard]] double as_f64(std::string_view context = "") const;
    [[nodiscard]] const Array& as_array(std::string_view context = "") const;
    [[nodiscard]] const Object& as_object(std::string_view context = "") const;
};

/// Parses a single RFC 8259 JSON value. Throws std::runtime_error on invalid input.
[[nodiscard]] Value parse(std::string_view input);

class Writer {
public:
    void begin_object() {
        comma_if_needed();
        buf_.push_back('{');
        first_ = true;
    }
    void end_object() {
        buf_.push_back('}');
        first_ = false;
    }
    void begin_array() {
        comma_if_needed();
        buf_.push_back('[');
        first_ = true;
    }
    void end_array() {
        buf_.push_back(']');
        first_ = false;
    }
    void key(std::string_view k) {
        comma_if_needed();
        write_escaped_string(k);
        buf_.push_back(':');
        first_ = true;  // next value should not emit a comma
    }

    void value_null() {
        comma_if_needed();
        buf_ += "null";
        first_ = false;
    }
    void value_bool(bool v) {
        comma_if_needed();
        buf_ += (v ? "true" : "false");
        first_ = false;
    }
    void value_i64(std::int64_t v);
    void value_u64(std::uint64_t v);
    void value_f32(float v);
    void value_f64(double v);
    void value_string(std::string_view s) {
        comma_if_needed();
        write_escaped_string(s);
        first_ = false;
    }

    [[nodiscard]] std::string finish() { return std::move(buf_); }

private:
    void comma_if_needed() {
        if (!first_) {
            buf_.push_back(',');
        }
    }
    void write_escaped_string(std::string_view s);

    std::string buf_;
    bool first_ = true;
};

}  // namespace libriichi::json
