// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// State serialisation. Two formats are defined:
//
//   JSON document   {"format":"abyss.cubie","version":1,"cp":[...],"co":[...],
//                    "ep":[...],"eo":[...]}
//   Hex string      "cx1:" followed by the 40-byte canonical layout in hex.
//
// Both are canonical: equal states always serialise to identical text, which is
// what lets experiment records be compared and de-duplicated by content.

#pragma once

#include <optional>
#include <string>

#include "abyss/core/cubie.hpp"
#include "abyss/json.hpp"

namespace abyss::core {

inline constexpr const char* kStateFormat = "abyss.cubie";
inline constexpr int kStateFormatVersion = 1;

json::Value to_json(const CubieCube& cube);
std::optional<CubieCube> from_json(const json::Value& value, std::string* error = nullptr);

std::string to_hex(const CubieCube& cube);
std::optional<CubieCube> from_hex(std::string_view text, std::string* error = nullptr);

//! Structural summary used by `abyss inspect` and the discovery reports.
//! The facelets field is null for malformed cubie arrays; raw bytes are retained.
json::Value describe(const CubieCube& cube);

}  // namespace abyss::core
