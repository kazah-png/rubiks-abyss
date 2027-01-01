// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/serialization.hpp"

#include <cmath>
#include <sstream>

#include "abyss/core/facelet.hpp"
#include "abyss/core/invariants.hpp"
#include "abyss/core/validation.hpp"

namespace abyss::core {
namespace {

template <std::size_t N>
json::Value to_array(const std::array<std::uint8_t, N>& values) {
    json::Value::Array array;
    array.reserve(N);
    for (const std::uint8_t value : values) {
        array.emplace_back(static_cast<int>(value));
    }
    return json::Value(std::move(array));
}

template <std::size_t N>
bool read_array(const json::Value* value, std::array<std::uint8_t, N>& out, std::string_view name, std::string* error) {
    if (value == nullptr || !value->is_array() || value->size() != N) {
        if (error != nullptr) {
            *error = "field '" + std::string(name) + "' must be an array of " + std::to_string(N) + " integers";
        }
        return false;
    }
    for (std::size_t i = 0; i < N; ++i) {
        const auto& item = value->items()[i];
        if (!item.is_number()) {
            if (error != nullptr) {
                *error = "field '" + std::string(name) + "' contains a non-numeric entry";
            }
            return false;
        }
        const double number = item.as_number();
        if (!std::isfinite(number) || number < 0 || number > 255 || std::trunc(number) != number) {
            if (error != nullptr) {
                *error = "field '" + std::string(name) + "' must contain whole numbers between 0 and 255";
            }
            return false;
        }
        out[i] = static_cast<std::uint8_t>(number);
    }
    return true;
}

int hex_value(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

}  // namespace

json::Value to_json(const CubieCube& cube) {
    json::Value document = json::Value::object();
    document["format"] = std::string(kStateFormat);
    document["version"] = kStateFormatVersion;
    document["cp"] = to_array(cube.cp);
    document["co"] = to_array(cube.co);
    document["ep"] = to_array(cube.ep);
    document["eo"] = to_array(cube.eo);
    return document;
}

std::optional<CubieCube> from_json(const json::Value& value, std::string* error) {
    if (!value.is_object()) {
        if (error != nullptr) {
            *error = "state document must be a JSON object";
        }
        return std::nullopt;
    }
    if (const auto* format = value.find("format");
        format != nullptr && (!format->is_string() || format->as_string() != kStateFormat)) {
        if (error != nullptr) {
            *error = "state format must be 'abyss.cubie'";
        }
        return std::nullopt;
    }
    if (const auto* version = value.find("version");
        version != nullptr && (!version->is_number() || version->as_number() != kStateFormatVersion)) {
        if (error != nullptr) {
            *error = "unsupported state format version (expected 1)";
        }
        return std::nullopt;
    }
    CubieCube cube{};
    if (!read_array(value.find("cp"), cube.cp, "cp", error) || !read_array(value.find("co"), cube.co, "co", error) ||
        !read_array(value.find("ep"), cube.ep, "ep", error) || !read_array(value.find("eo"), cube.eo, "eo", error)) {
        return std::nullopt;
    }
    return cube;
}

std::string to_hex(const CubieCube& cube) {
    static constexpr char kDigits[] = "0123456789abcdef";
    const auto data = cube.bytes();
    std::string text = "cx1:";
    text.reserve(text.size() + data.size() * 2);
    for (const std::uint8_t byte : data) {
        text.push_back(kDigits[byte >> 4]);
        text.push_back(kDigits[byte & 0x0F]);
    }
    return text;
}

std::optional<CubieCube> from_hex(std::string_view text, std::string* error) {
    constexpr std::string_view kPrefix = "cx1:";
    if (text.substr(0, kPrefix.size()) != kPrefix) {
        if (error != nullptr) {
            *error = "hex state must start with 'cx1:'";
        }
        return std::nullopt;
    }
    const std::string_view payload = text.substr(kPrefix.size());
    if (payload.size() != 80) {
        if (error != nullptr) {
            *error = "hex state payload must contain 80 hex digits (40 bytes)";
        }
        return std::nullopt;
    }
    std::array<std::uint8_t, 40> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const int high = hex_value(payload[2 * i]);
        const int low = hex_value(payload[2 * i + 1]);
        if (high < 0 || low < 0) {
            if (error != nullptr) {
                *error = "hex state payload contains a non-hex digit";
            }
            return std::nullopt;
        }
        bytes[i] = static_cast<std::uint8_t>(high * 16 + low);
    }
    CubieCube cube{};
    for (std::size_t i = 0; i < kCornerCount; ++i) {
        cube.cp[i] = bytes[i];
        cube.co[i] = bytes[8 + i];
    }
    for (std::size_t i = 0; i < kEdgeCount; ++i) {
        cube.ep[i] = bytes[16 + i];
        cube.eo[i] = bytes[28 + i];
    }
    return cube;
}

json::Value describe(const CubieCube& cube) {
    const ValidationReport report = validate(cube);
    json::Value document = to_json(cube);
    document["hex"] = to_hex(cube);
    // The low-level projection normalizes out-of-range bytes. A structural
    // report must never present that lossy projection as the original state.
    document["facelets"] = report.valid() ? json::Value(to_facelet_string(to_facelet(cube))) : json::Value(nullptr);
    document["status"] = to_string(report.status);
    document["twist_sum"] = report.corner_twist_sum;
    document["flip_sum"] = report.edge_flip_sum;
    document["corner_parity"] = report.corner_permutation_parity;
    document["edge_parity"] = report.edge_permutation_parity;
    document["issues"] = json::Value::array();
    for (const auto& issue : report.issues) {
        document["issues"].push(issue);
    }
    return document;
}

}  // namespace abyss::core
