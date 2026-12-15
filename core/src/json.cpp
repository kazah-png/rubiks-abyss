// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/json.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace abyss::json {
namespace {

void append_escaped(std::string& out, std::string_view text) {
    out.push_back('"');
    for (const char c : text) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned>(c));
                    out += buffer;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back('"');
}

void append_number(std::string& out, double value) {
    if (std::isfinite(value) && value == std::floor(value) && std::fabs(value) < 1e15) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(value));
        out += buffer;
        return;
    }
    // std::to_chars yields the shortest representation that round-trips, so
    // reports stay readable without losing precision.
    char buffer[40];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec == std::errc{}) {
        out.append(buffer, result.ptr);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.17g", value);
        out += buffer;
    }
}

void dump_into(const Value& value, std::string& out, int indent, int depth);

void dump_array(const Value::Array& items, std::string& out, int indent, int depth) {
    out.push_back('[');
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i != 0) {
            out.push_back(',');
        }
        if (indent > 0) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(indent * (depth + 1)), ' ');
        }
        dump_into(items[i], out, indent, depth + 1);
    }
    if (indent > 0 && !items.empty()) {
        out.push_back('\n');
        out.append(static_cast<std::size_t>(indent * depth), ' ');
    }
    out.push_back(']');
}

void dump_object(const Value::Object& members, std::string& out, int indent, int depth) {
    out.push_back('{');
    for (std::size_t i = 0; i < members.size(); ++i) {
        if (i != 0) {
            out.push_back(',');
        }
        if (indent > 0) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(indent * (depth + 1)), ' ');
        }
        append_escaped(out, members[i].first);
        out += indent > 0 ? ": " : ":";
        dump_into(members[i].second, out, indent, depth + 1);
    }
    if (indent > 0 && !members.empty()) {
        out.push_back('\n');
        out.append(static_cast<std::size_t>(indent * depth), ' ');
    }
    out.push_back('}');
}

void dump_into(const Value& value, std::string& out, int indent, int depth) {
    switch (value.type()) {
        case Value::Type::Null:
            out += "null";
            break;
        case Value::Type::Bool:
            out += value.as_bool() ? "true" : "false";
            break;
        case Value::Type::Number:
            append_number(out, value.as_number());
            break;
        case Value::Type::String:
            append_escaped(out, value.as_string());
            break;
        case Value::Type::Array:
            dump_array(value.items(), out, indent, depth);
            break;
        case Value::Type::Object:
            dump_object(value.members(), out, indent, depth);
            break;
    }
}

}  // namespace

bool Value::as_bool(bool fallback) const noexcept {
    if (const auto* p = std::get_if<bool>(&data_)) {
        return *p;
    }
    if (const auto* n = std::get_if<double>(&data_)) {
        return *n != 0.0;
    }
    return fallback;
}

double Value::as_number(double fallback) const noexcept {
    if (const auto* p = std::get_if<double>(&data_)) {
        return *p;
    }
    if (const auto* b = std::get_if<bool>(&data_)) {
        return *b ? 1.0 : 0.0;
    }
    return fallback;
}

std::int64_t Value::as_int(std::int64_t fallback) const noexcept {
    return static_cast<std::int64_t>(as_number(static_cast<double>(fallback)));
}

const std::string& Value::as_string() const {
    const auto* p = std::get_if<std::string>(&data_);
    if (p == nullptr) {
        throw std::logic_error("json: value is not a string");
    }
    return *p;
}

std::string Value::as_string_or(std::string fallback) const {
    if (const auto* p = std::get_if<std::string>(&data_)) {
        return *p;
    }
    return fallback;
}

const Value::Array& Value::items() const {
    const auto* p = std::get_if<Array>(&data_);
    if (p == nullptr) {
        throw std::logic_error("json: value is not an array");
    }
    return *p;
}

Value::Array& Value::items() {
    auto* p = std::get_if<Array>(&data_);
    if (p == nullptr) {
        data_ = Array{};
        p = std::get_if<Array>(&data_);
    }
    return *p;
}

const Value::Object& Value::members() const {
    const auto* p = std::get_if<Object>(&data_);
    if (p == nullptr) {
        throw std::logic_error("json: value is not an object");
    }
    return *p;
}

Value::Object& Value::members() {
    auto* p = std::get_if<Object>(&data_);
    if (p == nullptr) {
        data_ = Object{};
        p = std::get_if<Object>(&data_);
    }
    return *p;
}

std::size_t Value::size() const noexcept {
    if (const auto* a = std::get_if<Array>(&data_)) {
        return a->size();
    }
    if (const auto* o = std::get_if<Object>(&data_)) {
        return o->size();
    }
    if (const auto* s = std::get_if<std::string>(&data_)) {
        return s->size();
    }
    return 0;
}

void Value::push(Value value) {
    items().push_back(std::move(value));
}

const Value* Value::find(std::string_view key) const noexcept {
    const auto* object = std::get_if<Object>(&data_);
    if (object == nullptr) {
        return nullptr;
    }
    for (const auto& member : *object) {
        if (member.first == key) {
            return &member.second;
        }
    }
    return nullptr;
}

Value& Value::operator[](std::string_view key) {
    auto& object = members();
    for (auto& member : object) {
        if (member.first == key) {
            return member.second;
        }
    }
    object.emplace_back(std::string(key), Value{});
    return object.back().second;
}

std::string Value::string_at(std::string_view key, std::string fallback) const {
    const Value* found = find(key);
    if (found == nullptr) {
        return fallback;
    }
    return found->as_string_or(std::move(fallback));
}

std::int64_t Value::int_at(std::string_view key, std::int64_t fallback) const {
    const Value* found = find(key);
    return found == nullptr ? fallback : found->as_int(fallback);
}

double Value::number_at(std::string_view key, double fallback) const {
    const Value* found = find(key);
    return found == nullptr ? fallback : found->as_number(fallback);
}

bool Value::bool_at(std::string_view key, bool fallback) const {
    const Value* found = find(key);
    return found == nullptr ? fallback : found->as_bool(fallback);
}

std::string Value::dump(int indent) const {
    std::string out;
    dump_into(*this, out, indent, 0);
    return out;
}

namespace {

class Parser {
public:
    Parser(std::string_view text, std::string* error) : text_(text), error_(error) {}

    std::optional<Value> parse_document() {
        auto value = parse_value(0);
        if (!value.has_value()) {
            return std::nullopt;
        }
        skip_space();
        if (position_ != text_.size()) {
            return report("trailing characters after the top-level value");
        }
        return value;
    }

private:
    static constexpr int kMaxDepth = 128;

    std::optional<Value> report(std::string message) {
        if (error_ != nullptr && error_->empty()) {
            *error_ = std::move(message) + " (at offset " + std::to_string(position_) + ")";
        }
        return std::nullopt;
    }

    void skip_space() {
        while (position_ < text_.size()) {
            const char c = text_[position_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++position_;
            } else {
                break;
            }
        }
    }

    bool consume(char expected) {
        if (position_ < text_.size() && text_[position_] == expected) {
            ++position_;
            return true;
        }
        return false;
    }

    std::optional<std::string> parse_string() {
        if (!consume('"')) {
            report("expected a string");
            return std::nullopt;
        }
        std::string out;
        while (true) {
            if (position_ >= text_.size()) {
                report("unterminated string");
                return std::nullopt;
            }
            const char c = text_[position_++];
            if (c == '"') {
                return out;
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (position_ >= text_.size()) {
                report("unterminated escape");
                return std::nullopt;
            }
            const char escape = text_[position_++];
            switch (escape) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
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
                    unsigned code = 0;
                    for (int i = 0; i < 4; ++i) {
                        if (position_ >= text_.size()) {
                            report("truncated unicode escape");
                            return std::nullopt;
                        }
                        const char hex = text_[position_++];
                        code <<= 4;
                        if (hex >= '0' && hex <= '9') {
                            code |= static_cast<unsigned>(hex - '0');
                        } else if (hex >= 'a' && hex <= 'f') {
                            code |= static_cast<unsigned>(hex - 'a' + 10);
                        } else if (hex >= 'A' && hex <= 'F') {
                            code |= static_cast<unsigned>(hex - 'A' + 10);
                        } else {
                            report("invalid hex digit in unicode escape");
                            return std::nullopt;
                        }
                    }
                    append_utf8(out, code);
                    break;
                }
                default:
                    report("unknown escape sequence");
                    return std::nullopt;
            }
        }
    }

    static void append_utf8(std::string& out, unsigned code) {
        if (code < 0x80) {
            out.push_back(static_cast<char>(code));
        } else if (code < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        }
    }

    std::optional<Value> parse_number() {
        const std::size_t start = position_;
        if (position_ < text_.size() && text_[position_] == '-') {
            ++position_;
        }
        while (position_ < text_.size()) {
            const char c = text_[position_];
            if ((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') {
                ++position_;
            } else {
                break;
            }
        }
        double result = 0.0;
        const auto* first = text_.data() + start;
        const auto* last = text_.data() + position_;
        const auto outcome = std::from_chars(first, last, result);
        if (outcome.ec != std::errc{} || outcome.ptr != last || position_ == start) {
            position_ = start;
            return report("invalid number literal");
        }
        return Value(result);
    }

    std::optional<Value> parse_literal(std::string_view literal, Value value) {
        if (text_.substr(position_, literal.size()) == literal) {
            position_ += literal.size();
            return value;
        }
        return report("expected a literal");
    }

    std::optional<Value> parse_array(int depth) {
        if (depth >= kMaxDepth) {
            return report("nesting too deep");
        }
        consume('[');
        Value::Array items;
        skip_space();
        if (consume(']')) {
            return Value(std::move(items));
        }
        while (true) {
            auto item = parse_value(depth + 1);
            if (!item.has_value()) {
                return std::nullopt;
            }
            items.push_back(std::move(*item));
            skip_space();
            if (consume(']')) {
                return Value(std::move(items));
            }
            if (!consume(',')) {
                return report("expected ',' or ']' in array");
            }
            skip_space();
        }
    }

    std::optional<Value> parse_object(int depth) {
        if (depth >= kMaxDepth) {
            return report("nesting too deep");
        }
        consume('{');
        Value::Object members;
        skip_space();
        if (consume('}')) {
            return Value(std::move(members));
        }
        while (true) {
            skip_space();
            auto key = parse_string();
            if (!key.has_value()) {
                return std::nullopt;
            }
            skip_space();
            if (!consume(':')) {
                return report("expected ':' after object key");
            }
            auto value = parse_value(depth + 1);
            if (!value.has_value()) {
                return std::nullopt;
            }
            members.emplace_back(std::move(*key), std::move(*value));
            skip_space();
            if (consume('}')) {
                return Value(std::move(members));
            }
            if (!consume(',')) {
                return report("expected ',' or '}' in object");
            }
        }
    }

    std::optional<Value> parse_value(int depth) {
        skip_space();
        if (position_ >= text_.size()) {
            return report("unexpected end of input");
        }
        switch (text_[position_]) {
            case '{':
                return parse_object(depth);
            case '[':
                return parse_array(depth);
            case '"': {
                auto text = parse_string();
                if (!text.has_value()) {
                    return std::nullopt;
                }
                return Value(std::move(*text));
            }
            case 't':
                return parse_literal("true", Value(true));
            case 'f':
                return parse_literal("false", Value(false));
            case 'n':
                return parse_literal("null", Value(nullptr));
            default:
                return parse_number();
        }
    }

    std::string_view text_;
    std::string* error_;
    std::size_t position_ = 0;
};

}  // namespace

std::optional<Value> Value::parse(std::string_view text, std::string* error) {
    std::string scratch;
    Parser parser(text, error != nullptr ? error : &scratch);
    return parser.parse_document();
}

}  // namespace abyss::json
