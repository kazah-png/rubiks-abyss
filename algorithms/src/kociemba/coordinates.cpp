// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/kociemba/coordinates.hpp"

#include "abyss/core/invariants.hpp"

namespace abyss::algorithms::kociemba {

std::uint16_t get_twist(const core::CubieCube& cube) noexcept {
    std::uint16_t twist = 0;
    for (std::size_t i = 0; i < core::kCornerCount - 1; ++i) {
        twist = static_cast<std::uint16_t>(twist * 3 + cube.co[i]);
    }
    return twist;
}

void set_twist(core::CubieCube& cube, std::uint16_t twist) noexcept {
    int sum = 0;
    for (std::size_t i = core::kCornerCount - 1; i-- > 0;) {
        cube.co[i] = static_cast<std::uint8_t>(twist % 3);
        sum += cube.co[i];
        twist = static_cast<std::uint16_t>(twist / 3);
    }
    cube.co[core::kCornerCount - 1] = static_cast<std::uint8_t>((3 - sum % 3) % 3);
}

std::uint16_t get_flip(const core::CubieCube& cube) noexcept {
    std::uint16_t flip = 0;
    for (std::size_t i = 0; i < core::kEdgeCount - 1; ++i) {
        flip = static_cast<std::uint16_t>(flip * 2 + cube.eo[i]);
    }
    return flip;
}

void set_flip(core::CubieCube& cube, std::uint16_t flip) noexcept {
    int sum = 0;
    for (std::size_t i = core::kEdgeCount - 1; i-- > 0;) {
        cube.eo[i] = static_cast<std::uint8_t>(flip & 1U);
        sum += cube.eo[i];
        flip = static_cast<std::uint16_t>(flip >> 1);
    }
    cube.eo[core::kEdgeCount - 1] = static_cast<std::uint8_t>(sum % 2);
}

std::uint16_t get_slice(const core::CubieCube& cube) noexcept {
    std::uint16_t rank = 0;
    std::uint32_t seen = 0;
    for (int j = 11; j >= 0; --j) {
        if (cube.ep[j] >= 8) {
            ++seen;
            rank = static_cast<std::uint16_t>(rank + choose(11 - j, static_cast<int>(seen)));
        }
    }
    return rank;
}

void set_slice(core::CubieCube& cube, std::uint16_t slice) noexcept {
    // Unrank the four occupied indices i0 < i1 < i2 < i3 with rank = sum C(i_k, k+1).
    std::array<int, 4> indices{};
    int remainder = slice;
    int k = 4;
    for (int index = 11; index >= 0 && k > 0; --index) {
        const std::uint32_t block = choose(index, k);
        if (remainder >= static_cast<int>(block)) {
            indices[static_cast<std::size_t>(k - 1)] = index;
            remainder -= static_cast<int>(block);
            --k;
        }
    }
    std::array<bool, 12> is_slice_position{};
    for (const int index : indices) {
        is_slice_position[static_cast<std::size_t>(11 - index)] = true;
    }
    std::uint8_t slice_edge = 8;
    std::uint8_t other_edge = 0;
    for (std::size_t position = 0; position < core::kEdgeCount; ++position) {
        cube.ep[position] = is_slice_position[position] ? slice_edge++ : other_edge++;
    }
}

std::uint16_t get_corner_perm(const core::CubieCube& cube) noexcept {
    return static_cast<std::uint16_t>(rank_permutation<core::kCornerCount>(cube.cp));
}

void set_corner_perm(core::CubieCube& cube, std::uint16_t rank) noexcept {
    cube.cp = unrank_permutation<core::kCornerCount>(rank);
}

std::uint16_t get_edge_perm(const core::CubieCube& cube) noexcept {
    std::array<std::uint8_t, 8> permutation{};
    for (std::size_t i = 0; i < 8; ++i) {
        permutation[i] = cube.ep[i];
    }
    return static_cast<std::uint16_t>(rank_permutation<8>(permutation));
}

void set_edge_perm(core::CubieCube& cube, std::uint16_t rank) noexcept {
    const auto permutation = unrank_permutation<8>(rank);
    for (std::size_t i = 0; i < 8; ++i) {
        cube.ep[i] = permutation[i];
    }
    for (std::size_t i = 8; i < core::kEdgeCount; ++i) {
        cube.ep[i] = static_cast<std::uint8_t>(i);
    }
}

std::uint8_t get_slice_perm(const core::CubieCube& cube) noexcept {
    std::array<std::uint8_t, 4> permutation{};
    for (std::size_t i = 0; i < 4; ++i) {
        permutation[i] = static_cast<std::uint8_t>(cube.ep[8 + i] - 8);
    }
    return static_cast<std::uint8_t>(rank_permutation<4>(permutation));
}

void set_slice_perm(core::CubieCube& cube, std::uint8_t rank) noexcept {
    const auto permutation = unrank_permutation<4>(rank);
    for (std::size_t i = 0; i < 4; ++i) {
        cube.ep[8 + i] = static_cast<std::uint8_t>(8 + permutation[i]);
    }
}

bool in_phase2_subgroup(const core::CubieCube& cube) noexcept {
    if (get_twist(cube) != 0 || get_flip(cube) != 0 || get_slice(cube) != 0) {
        return false;
    }
    return true;
}

}  // namespace abyss::algorithms::kociemba
