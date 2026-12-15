// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/cubie.hpp"

#include <stdexcept>

#include "abyss/core/geometry.hpp"

namespace abyss::core {
namespace {

CubieMoveTables derive_move_tables() {
    const Geometry& geometry = Geometry::instance();
    const auto& corners = geometry.corners();
    const auto& edges = geometry.edges();

    std::array<std::uint8_t, kFaceletCount> solved_colors{};
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        solved_colors[i] = static_cast<std::uint8_t>(i / kFaceletPerFace);
    }

    CubieMoveTables tables{};
    for (std::size_t m = 0; m < kMoveCount; ++m) {
        const auto move = static_cast<Move>(m);
        // moved[destination] = colour of the sticker that arrived there.
        const auto moved = permute_stickers(solved_colors, move);

        for (std::size_t position = 0; position < kCornerCount; ++position) {
            const auto& facelets = corners.facelets[position];
            std::uint8_t cubie = 0xFF;
            for (std::size_t candidate = 0; candidate < kCornerCount; ++candidate) {
                const auto& colors = corners.colors[candidate];
                bool all_present = true;
                for (std::size_t k = 0; k < 3 && all_present; ++k) {
                    bool found = false;
                    for (std::size_t j = 0; j < 3; ++j) {
                        found = found || moved[facelets[j]] == colors[k];
                    }
                    all_present = found;
                }
                if (all_present) {
                    cubie = static_cast<std::uint8_t>(candidate);
                    break;
                }
            }
            if (cubie == 0xFF) {
                throw std::logic_error("cubie: move table derivation failed for a corner");
            }
            std::uint8_t twist = 0;
            const auto& colors = corners.colors[cubie];
            for (std::uint8_t k = 0; k < 3; ++k) {
                if (moved[facelets[k]] == colors[0]) {
                    twist = k;  // facelet k hosts cubie colour (k - twist) mod 3
                }
            }
            tables.corner_perm[m][position] = cubie;
            tables.corner_ori[m][position] = twist;
        }

        for (std::size_t position = 0; position < kEdgeCount; ++position) {
            const auto& facelets = edges.facelets[position];
            std::uint8_t edge = 0xFF;
            for (std::size_t candidate = 0; candidate < kEdgeCount; ++candidate) {
                const auto& colors = edges.colors[candidate];
                const bool straight = moved[facelets[0]] == colors[0] && moved[facelets[1]] == colors[1];
                const bool flipped = moved[facelets[0]] == colors[1] && moved[facelets[1]] == colors[0];
                if (straight || flipped) {
                    edge = static_cast<std::uint8_t>(candidate);
                    tables.edge_perm[m][position] = edge;
                    tables.edge_ori[m][position] = straight ? 0 : 1;
                    break;
                }
            }
            if (edge == 0xFF) {
                throw std::logic_error("cubie: move table derivation failed for an edge");
            }
        }
    }
    return tables;
}

}  // namespace

const CubieMoveTables& CubieMoveTables::instance() noexcept {
    static const CubieMoveTables tables = derive_move_tables();
    return tables;
}

CubieCube CubieCube::applied(Move move) const noexcept {
    CubieCube result = *this;
    result.apply(move);
    return result;
}

void CubieCube::apply(Move move) noexcept {
    const auto& tables = CubieMoveTables::instance();
    const auto m = static_cast<std::size_t>(move);

    std::array<std::uint8_t, kCornerCount> new_cp{};
    std::array<std::uint8_t, kCornerCount> new_co{};
    for (std::size_t p = 0; p < kCornerCount; ++p) {
        const std::uint8_t source = tables.corner_perm[m][p];
        new_cp[p] = cp[source];
        new_co[p] = static_cast<std::uint8_t>((co[source] + tables.corner_ori[m][p]) % 3);
    }
    std::array<std::uint8_t, kEdgeCount> new_ep{};
    std::array<std::uint8_t, kEdgeCount> new_eo{};
    for (std::size_t p = 0; p < kEdgeCount; ++p) {
        const std::uint8_t source = tables.edge_perm[m][p];
        new_ep[p] = ep[source];
        new_eo[p] = static_cast<std::uint8_t>((eo[source] + tables.edge_ori[m][p]) % 2);
    }
    cp = new_cp;
    co = new_co;
    ep = new_ep;
    eo = new_eo;
}

void CubieCube::apply(std::span<const Move> moves) noexcept {
    for (const Move move : moves) {
        apply(move);
    }
}

CubieCube CubieCube::applied(std::span<const Move> moves) const noexcept {
    CubieCube result = *this;
    result.apply(moves);
    return result;
}

CubieCube CubieCube::inverse() const noexcept {
    CubieCube result{};
    for (std::size_t p = 0; p < kCornerCount; ++p) {
        const std::uint8_t cubie = cp[p];
        result.cp[cubie] = static_cast<std::uint8_t>(p);
        result.co[cubie] = static_cast<std::uint8_t>((3 - co[p]) % 3);
    }
    for (std::size_t p = 0; p < kEdgeCount; ++p) {
        const std::uint8_t edge = ep[p];
        result.ep[edge] = static_cast<std::uint8_t>(p);
        result.eo[edge] = eo[p];
    }
    return result;
}

std::array<std::uint8_t, 40> CubieCube::bytes() const noexcept {
    std::array<std::uint8_t, 40> out{};
    for (std::size_t i = 0; i < kCornerCount; ++i) {
        out[i] = cp[i];
        out[8 + i] = co[i];
    }
    for (std::size_t i = 0; i < kEdgeCount; ++i) {
        out[16 + i] = ep[i];
        out[28 + i] = eo[i];
    }
    return out;
}

std::uint64_t CubieCube::hash() const noexcept {
    // Two 64-bit words: corners (3+2 bits each = 40 bits) and edges (4+1 bits
    // each = 60 bits). Every shift stays below 64 - the earlier packing shifted
    // edge permutations by up to 68 bits, which is undefined behaviour.
    std::uint64_t corner_bits = 0;
    std::uint64_t edge_bits = 0;
    for (std::size_t i = 0; i < kCornerCount; ++i) {
        corner_bits |= static_cast<std::uint64_t>(cp[i]) << (3 * i);
        corner_bits |= static_cast<std::uint64_t>(co[i]) << (24 + 2 * i);
    }
    for (std::size_t i = 0; i < kEdgeCount; ++i) {
        edge_bits |= static_cast<std::uint64_t>(ep[i]) << (4 * i);
        edge_bits |= static_cast<std::uint64_t>(eo[i]) << (48 + i);
    }
    const auto mix = [](std::uint64_t x) {
        x += 0x9E3779B97F4A7C15ULL;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
        return x ^ (x >> 31);
    };
    return mix(corner_bits ^ mix(edge_bits));
}

CubieCube compose(const CubieCube& a, const CubieCube& b) noexcept {
    CubieCube result{};
    for (std::size_t p = 0; p < kCornerCount; ++p) {
        const std::uint8_t mid = b.cp[p];
        result.cp[p] = a.cp[mid];
        result.co[p] = static_cast<std::uint8_t>((a.co[mid] + b.co[p]) % 3);
    }
    for (std::size_t p = 0; p < kEdgeCount; ++p) {
        const std::uint8_t mid = b.ep[p];
        result.ep[p] = a.ep[mid];
        result.eo[p] = static_cast<std::uint8_t>((a.eo[mid] + b.eo[p]) % 2);
    }
    return result;
}

CubieCube operator*(const CubieCube& a, const CubieCube& b) noexcept {
    return compose(a, b);
}

CubieCube power(const CubieCube& cube, int exponent) noexcept {
    CubieCube result = CubieCube::solved();
    CubieCube base = cube;
    int e = exponent;
    if (e < 0) {
        base = cube.inverse();
        e = -e;
    }
    while (e > 0) {
        if ((e & 1) != 0) {
            result = compose(result, base);
        }
        base = compose(base, base);
        e >>= 1;
    }
    return result;
}

CubieCube conjugate(const CubieCube& a, const CubieCube& b) noexcept {
    return compose(compose(b, a), b.inverse());
}

CubieCube from_moves(std::span<const Move> moves) noexcept {
    CubieCube cube = CubieCube::solved();
    cube.apply(moves);
    return cube;
}

}  // namespace abyss::core
