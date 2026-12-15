// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/invariants.hpp"

namespace abyss::core {

int twist_sum(const std::array<std::uint8_t, 8>& corner_orientation) noexcept {
    int sum = 0;
    for (const std::uint8_t twist : corner_orientation) {
        sum += twist;
    }
    return sum % 3;
}

int flip_sum(const std::array<std::uint8_t, 12>& edge_orientation) noexcept {
    int sum = 0;
    for (const std::uint8_t flip : edge_orientation) {
        sum += flip;
    }
    return sum % 2;
}

}  // namespace abyss::core
