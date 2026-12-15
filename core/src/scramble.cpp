// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/scramble.hpp"

#include <array>

#include "abyss/core/invariants.hpp"

namespace abyss::core {

CubieCube random_state(Random& rng) noexcept {
    CubieCube cube{};

    for (std::size_t i = 0; i < kCornerCount; ++i) {
        cube.cp[i] = static_cast<std::uint8_t>(i);
        cube.ep[i] = static_cast<std::uint8_t>(i);
    }
    for (std::size_t i = 0; i < kEdgeCount; ++i) {
        cube.ep[i] = static_cast<std::uint8_t>(i);
    }
    rng.shuffle(cube.cp);
    rng.shuffle(cube.ep);

    int twist = 0;
    for (std::size_t i = 0; i + 1 < kCornerCount; ++i) {
        cube.co[i] = static_cast<std::uint8_t>(rng.uniform(3));
        twist += cube.co[i];
    }
    cube.co[kCornerCount - 1] = static_cast<std::uint8_t>((3 - twist % 3) % 3);

    int flip = 0;
    for (std::size_t i = 0; i + 1 < kEdgeCount; ++i) {
        cube.eo[i] = static_cast<std::uint8_t>(rng.uniform(2));
        flip += cube.eo[i];
    }
    cube.eo[kEdgeCount - 1] = static_cast<std::uint8_t>(flip % 2);

    if (permutation_parity(cube.cp) != permutation_parity(cube.ep)) {
        std::swap(cube.ep[0], cube.ep[1]);
    }
    return cube;
}

std::vector<Move> random_move_scramble(Random& rng, std::size_t length) {
    std::vector<Move> moves;
    moves.reserve(length);
    while (moves.size() < length) {
        const auto face = static_cast<Face>(rng.uniform(static_cast<std::uint32_t>(kFaceCount)));
        if (!moves.empty() && move_face(moves.back()) == face) {
            continue;
        }
        const int amount = 1 + static_cast<int>(rng.uniform(3));
        moves.push_back(static_cast<Move>(to_index(face) * 3 + (amount - 1)));
    }
    return moves;
}

bool has_no_consecutive_face_repeat(std::span<const Move> moves) noexcept {
    for (std::size_t i = 1; i < moves.size(); ++i) {
        if (move_face(moves[i]) == move_face(moves[i - 1])) {
            return false;
        }
    }
    return true;
}

}  // namespace abyss::core
