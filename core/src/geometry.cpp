// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/geometry.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>

namespace abyss::core {
namespace {

//! face * 27 + encoded position, for the 3x3x3 lattice.
constexpr std::uint8_t facelet_key(Face face, Vec3i position) noexcept {
    return static_cast<std::uint8_t>(to_index(face) * 27 + (position.x + 1) * 9 + (position.y + 1) * 3 +
                                     (position.z + 1));
}

Face face_of_normal(Vec3i normal) {
    for (std::size_t f = 0; f < kFaceCount; ++f) {
        if (kFaceNormals[f] == normal) {
            return static_cast<Face>(f);
        }
    }
    throw std::logic_error("geometry: rotated sticker normal is not axis aligned");
}

//! Corner positions as face triples, in cubie indexing order (URF, UFL, ULB, UBR, DFR, DLF, DBL, DRB).
constexpr std::array<std::array<Face, 3>, kCornerCount> kCornerFaces{{
    {Face::U, Face::R, Face::F},
    {Face::U, Face::F, Face::L},
    {Face::U, Face::L, Face::B},
    {Face::U, Face::B, Face::R},
    {Face::D, Face::F, Face::R},
    {Face::D, Face::L, Face::F},
    {Face::D, Face::B, Face::L},
    {Face::D, Face::R, Face::B},
}};

//! Edge positions as face pairs, in cubie indexing order (UR, UF, UL, UB, DR, DF, DL, DB, FR, FL, BL, BR).
constexpr std::array<std::array<Face, 2>, kEdgeCount> kEdgeFaces{{
    {Face::U, Face::R},
    {Face::U, Face::F},
    {Face::U, Face::L},
    {Face::U, Face::B},
    {Face::D, Face::R},
    {Face::D, Face::F},
    {Face::D, Face::L},
    {Face::D, Face::B},
    {Face::F, Face::R},
    {Face::F, Face::L},
    {Face::B, Face::L},
    {Face::B, Face::R},
}};

constexpr std::uint8_t kInvalidFacelet = 0xFF;

}  // namespace

Geometry::Geometry() {
    // 1. Place every facelet in 3D.
    for (std::size_t f = 0; f < kFaceCount; ++f) {
        const Vec3i normal = kFaceNormals[f];
        const Vec3i right = kFaceRightAxis[f];
        const Vec3i down = kFaceDownAxis[f];
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) {
                const Vec3i position = normal + right * (col - 1) + down * (row - 1);
                const auto index =
                    static_cast<std::size_t>(f) * kFaceletPerFace + static_cast<std::size_t>(row * 3 + col);
                positions_[index] = position;
                normals_[index] = normal;
            }
        }
    }

    std::array<std::uint8_t, kFaceCount * 27> lookup{};
    lookup.fill(kInvalidFacelet);
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        const auto face = static_cast<Face>(i / kFaceletPerFace);
        const std::uint8_t key = facelet_key(face, positions_[i]);
        if (lookup[key] != kInvalidFacelet) {
            throw std::logic_error("geometry: duplicate facelet position");
        }
        lookup[key] = static_cast<std::uint8_t>(i);
    }

    // 2. Derive the sticker permutation of every move by rotating one layer.
    for (std::size_t m = 0; m < kMoveCount; ++m) {
        const auto move = static_cast<Move>(m);
        const Vec3i axis = kFaceNormals[to_index(move_face(move))];
        const int amount = move_amount(move);
        for (std::size_t i = 0; i < kFaceletCount; ++i) {
            if (dot(axis, positions_[i]) <= 0) {
                permutations_[m][i] = static_cast<std::uint8_t>(i);
                continue;
            }
            Vec3i position = positions_[i];
            Vec3i normal = normals_[i];
            for (int turn = 0; turn < amount; ++turn) {
                position = rotate_clockwise(position, axis);
                normal = rotate_clockwise(normal, axis);
            }
            const std::uint8_t key = facelet_key(face_of_normal(normal), position);
            const std::uint8_t destination = lookup[key];
            if (destination == kInvalidFacelet) {
                throw std::logic_error("geometry: move maps a sticker out of the cube");
            }
            permutations_[m][i] = destination;
        }
    }

    // 3. Canonical corner layout: U/D facelet first, then the pair ordered so that the
    //    triple of normals is left-handed. This fixes the twist convention.
    for (std::size_t c = 0; c < kCornerCount; ++c) {
        std::array<Face, 3> faces = kCornerFaces[c];
        Vec3i a = kFaceNormals[to_index(faces[0])];
        Vec3i b = kFaceNormals[to_index(faces[1])];
        Vec3i c3 = kFaceNormals[to_index(faces[2])];
        if (dot(a, cross(b, c3)) > 0) {
            std::swap(faces[1], faces[2]);
        }
        const Vec3i corner_position =
            kFaceNormals[to_index(faces[0])] + kFaceNormals[to_index(faces[1])] + kFaceNormals[to_index(faces[2])];
        for (std::size_t k = 0; k < 3; ++k) {
            corners_.facelets[c][k] = facelet_at(faces[k], corner_position);
            corners_.colors[c][k] = to_index(faces[k]);
        }
    }

    // 4. Canonical edge layout: primary (U/D or F/B) facelet first.
    for (std::size_t e = 0; e < kEdgeCount; ++e) {
        const std::array<Face, 2> faces = kEdgeFaces[e];
        const Vec3i edge_position = kFaceNormals[to_index(faces[0])] + kFaceNormals[to_index(faces[1])];
        for (std::size_t k = 0; k < 2; ++k) {
            edges_.facelets[e][k] = facelet_at(faces[k], edge_position);
            edges_.colors[e][k] = to_index(faces[k]);
        }
    }
}

std::uint8_t Geometry::facelet_at(Face face, Vec3i position) const noexcept {
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        if (positions_[i] == position && normals_[i] == kFaceNormals[to_index(face)]) {
            return static_cast<std::uint8_t>(i);
        }
    }
    return kInvalidFacelet;
}

const Geometry& Geometry::instance() {
    static const Geometry geometry;
    return geometry;
}

}  // namespace abyss::core
