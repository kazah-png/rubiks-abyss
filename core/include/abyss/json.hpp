// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// A small, dependency-free JSON value with an RFC 8259 parser and writer.
//
// The platform exchanges experiment records, benchmark reports and task
// descriptions as JSON. Keeping the implementation in-tree means builds are
// offline-reproducible and the exact serialisation is under our control:
// object members keep insertion order, numbers that are integral are written
// without a fractional part, and strings escape the mandated characters.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace abyss::json {

class Value {
public:
    enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };

    using Array = std::vector<Value>;
    using Member = std::pair<std::string, Value>;
    using Object = std::vector<Member>;

    Value() noexcept = default;
    Value(std::nullptr_t) noexcept {}                                          // NOLINT(google-explicit-constructor)
    Value(bool value) noexcept : data_(value) {}                               // NOLINT
    Value(int value) noexcept : data_(static_cast<double>(value)) {}           // NOLINT
    Value(std::int64_t value) noexcept : data_(static_cast<double>(value)) {}  // NOLINT
    Value(std::size_t value) noexcept : data_(static_cast<double>(value)) {}   // NOLINT
    Value(double value) noexcept : data_(value) {}                             // NOLINT
    Value(std::string value) : data_(std::move(value)) {}                      // NOLINT
    Value(const char* value) : data_(std::string(value)) {}                    // NOLINT
    Value(Array value) : data_(std::move(value)) {}                            // NOLINT
    Value(Object value) : data_(std::move(value)) {}                           // NOLINT

    static Value object() { return Value(Object{}); }
    static Value array() { return Value(Array{}); }

    [[nodiscard]] Type type() const noexcept {
        switch (data_.index()) {
            case 0:
                return Type::Null;
            case 1:
                return Type::Bool;
            case 2:
                return Type::Number;
            case 3:
                return Type::String;
            case 4:
                return Type::Array;
            default:
                return Type::Object;
        }
    }
    [[nodiscard]] bool is_null() const noexcept { return type() == Type::Null; }
    [[nodiscard]] bool is_bool() const noexcept { return type() == Type::Bool; }
    [[nodiscard]] bool is_number() const noexcept { return type() == Type::Number; }
    [[nodiscard]] bool is_string() const noexcept { return type() == Type::String; }
    [[nodiscard]] bool is_array() const noexcept { return type() == Type::Array; }
    [[nodiscard]] bool is_object() const noexcept { return type() == Type::Object; }

    [[nodiscard]] bool as_bool(bool fallback = false) const noexcept;
    [[nodiscard]] double as_number(double fallback = 0.0) const noexcept;
    [[nodiscard]] std::int64_t as_int(std::int64_t fallback = 0) const noexcept;
    //! Throws std::logic_error when the value is not a string.
    [[nodiscard]] const std::string& as_string() const;
    [[nodiscard]] std::string as_string_or(std::string fallback) const;

    [[nodiscard]] const Array& items() const;
    [[nodiscard]] Array& items();
    [[nodiscard]] const Object& members() const;
    [[nodiscard]] Object& members();

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }
    void push(Value value);

    //! Object lookup; returns nullptr when absent or when this is not an object.
    [[nodiscard]] const Value* find(std::string_view key) const noexcept;
    //! Object access, inserting a null member when the key is absent.
    Value& operator[](std::string_view key);
    //! Reads a string member, returning `fallback` when absent or not a string.
    [[nodiscard]] std::string string_at(std::string_view key, std::string fallback = {}) const;
    [[nodiscard]] std::int64_t int_at(std::string_view key, std::int64_t fallback = 0) const;
    [[nodiscard]] double number_at(std::string_view key, double fallback = 0.0) const;
    [[nodiscard]] bool bool_at(std::string_view key, bool fallback = false) const;

    //! Serialises the value. `indent == 0` produces compact output.
    [[nodiscard]] std::string dump(int indent = 2) const;

    static std::optional<Value> parse(std::string_view text, std::string* error = nullptr);

private:
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data_{nullptr};
};

}  // namespace abyss::json
