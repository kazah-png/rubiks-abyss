// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Sticker geometry: the single source of truth for every move permutation.
//
// The engine does not transcribe magic move tables. Instead it places the 54
// stickers of the cube in 3D integer space, defines a face turn as a rotation
// of the stickers of one layer, and *derives* the cubie-level move tables from
// the resulting sticker permutation. This makes U U' = I, U^4 = I and the
// orientation/parity invariants consequences of the geometry rather than
// assumptions, and it lets tests re-derive everything independently.

#pragma once

#include <array>
#include <cstdint>

#include "abyss/core/types.hpp"

namespace abyss::core {

//! Integer lattice vector with components in {-1, 0, 1}.
struct Vec3i {
    int x = 0;
    int y = 0;
    int z = 0;

    friend constexpr bool operator==(const Vec3i&, const Vec3i&) = default;
};

constexpr Vec3i operator+(Vec3i a, Vec3i b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
constexpr Vec3i operator-(Vec3i a, Vec3i b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
constexpr Vec3i operator*(Vec3i a, int scalar) noexcept {
    return {a.x * scalar, a.y * scalar, a.z * scalar};
}
constexpr int dot(Vec3i a, Vec3i b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
constexpr Vec3i cross(Vec3i a, Vec3i b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

//! Outward normal of each face in the fixed face order U R F D L B.
constexpr std::array<Vec3i, kFaceCount> kFaceNormals{{
    {0, 1, 0},
    {1, 0, 0},
    {0, 0, 1},
    {0, -1, 0},
    {-1, 0, 0},
    {0, 0, -1},
}};

//! In-plane "right" axis of each face when viewed from outside the cube.
constexpr std::array<Vec3i, kFaceCount> kFaceRightAxis{{
    {1, 0, 0},
    {0, 0, -1},
    {1, 0, 0},
    {1, 0, 0},
    {0, 0, 1},
    {-1, 0, 0},
}};

//! In-plane "down" axis of each face when viewed from outside the cube.
constexpr std::array<Vec3i, kFaceCount> kFaceDownAxis{{
    {0, 0, 1},
    {0, -1, 0},
    {0, -1, 0},
    {0, 0, -1},
    {0, -1, 0},
    {0, -1, 0},
}};

//! Clockwise quarter turn about the outward axis `axis` (right-hand rule runs counter-clockwise).
constexpr Vec3i rotate_clockwise(Vec3i point, Vec3i axis) noexcept {
    return axis * dot(axis, point) - cross(axis, point);
}

//! The corner positions, in cubie indexing order, described by the faces that meet there.
//!
//! `corner_facelets` lists, for each position, the three facelet indices in an order whose
//! normal triple is left-handed (det = -1) with the U/D facelet first. `corner_colors` is the
//! colour triple of the matching cubie in the same canonical order.
struct CornerLayout {
    std::array<std::array<std::uint8_t, 3>, kCornerCount> facelets{};
    std::array<std::array<std::uint8_t, 3>, kCornerCount> colors{};
};

//! The edge positions, in cubie indexing order, with the "primary" face first
//! (U/D for the outer rings, F/B for the middle slice).
struct EdgeLayout {
    std::array<std::array<std::uint8_t, 2>, kEdgeCount> facelets{};
    std::array<std::array<std::uint8_t, 2>, kEdgeCount> colors{};
};

//! Fully derived sticker geometry, computed once on first use.
class Geometry {
public:
    static const Geometry& instance();

    //! Facelet index -> sticker position in 3D.
    [[nodiscard]] const std::array<Vec3i, kFaceletCount>& positions() const noexcept { return positions_; }
    //! Facelet index -> outward normal of the sticker.
    [[nodiscard]] const std::array<Vec3i, kFaceletCount>& normals() const noexcept { return normals_; }

    //! Sticker permutation of a move: source facelet -> destination facelet.
    [[nodiscard]] const std::array<std::uint8_t, kFaceletCount>& sticker_permutation(Move move) const noexcept {
        return permutations_[static_cast<std::size_t>(move)];
    }

    [[nodiscard]] const CornerLayout& corners() const noexcept { return corners_; }
    [[nodiscard]] const EdgeLayout& edges() const noexcept { return edges_; }

    //! Facelet index of the sticker at `face` located at 3D position `position`.
    [[nodiscard]] std::uint8_t facelet_at(Face face, Vec3i position) const noexcept;

private:
    Geometry();

    std::array<Vec3i, kFaceletCount> positions_{};
    std::array<Vec3i, kFaceletCount> normals_{};
    //! permutations_[move][source] = destination.
    std::array<std::array<std::uint8_t, kFaceletCount>, kMoveCount> permutations_{};
    CornerLayout corners_{};
    EdgeLayout edges_{};
};

//! Applies the sticker permutation of a move to a 54-entry array.
template <typename T>
std::array<T, kFaceletCount> permute_stickers(const std::array<T, kFaceletCount>& input, Move move) {
    std::array<T, kFaceletCount> output{};
    const auto& permutation = Geometry::instance().sticker_permutation(move);
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        output[permutation[i]] = input[i];
    }
    return output;
}

}  // namespace abyss::core
