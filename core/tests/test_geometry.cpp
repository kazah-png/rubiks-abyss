// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Geometry invariants: the sticker model must behave like a real cube before
// any solver is allowed to trust it.

#include <array>
#include <cstdint>
#include <cstdlib>
#include <set>
#include <tuple>

#include "abyss/core/facelet.hpp"
#include "abyss/core/geometry.hpp"
#include "abyss_test.hpp"

using namespace abyss::core;

namespace {

bool is_bijection(const std::array<std::uint8_t, kFaceletCount>& permutation) {
    std::array<bool, kFaceletCount> seen{};
    for (const std::uint8_t value : permutation) {
        if (value >= kFaceletCount || seen[value]) {
            return false;
        }
        seen[value] = true;
    }
    return true;
}

}  // namespace

ABYSS_TEST(geometry_places_every_facelet_uniquely) {
    const auto& geometry = Geometry::instance();
    std::set<std::tuple<int, int, int, int, int, int>> keys;
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        const Vec3i p = geometry.positions()[i];
        const Vec3i n = geometry.normals()[i];
        CHECK(std::abs(p.x) <= 1 && std::abs(p.y) <= 1 && std::abs(p.z) <= 1);
        CHECK(dot(p, n) == 1);  // every sticker sits on the surface of its face
        keys.emplace(p.x, p.y, p.z, n.x, n.y, n.z);
    }
    CHECK_EQ(keys.size(), kFaceletCount);
}

ABYSS_TEST(geometry_move_permutations_are_bijections) {
    const auto& geometry = Geometry::instance();
    for (std::size_t m = 0; m < kMoveCount; ++m) {
        const auto move = static_cast<Move>(m);
        CHECK(is_bijection(geometry.sticker_permutation(move)));
    }
}

ABYSS_TEST(geometry_inverse_moves_compose_to_identity) {
    const auto& geometry = Geometry::instance();
    for (std::size_t m = 0; m < kMoveCount; ++m) {
        const auto move = static_cast<Move>(m);
        const auto& forward = geometry.sticker_permutation(move);
        const auto& backward = geometry.sticker_permutation(inverse(move));
        for (std::size_t i = 0; i < kFaceletCount; ++i) {
            CHECK_EQ(backward[forward[i]], static_cast<std::uint8_t>(i));
        }
    }
}

ABYSS_TEST(geometry_quarter_turns_have_order_four) {
    FaceletCube cube = FaceletCube::solved();
    for (const Face face : {Face::U, Face::R, Face::F, Face::D, Face::L, Face::B}) {
        cube = FaceletCube::solved();
        const auto quarter = static_cast<Move>(to_index(face) * 3);
        for (int i = 0; i < 4; ++i) {
            cube.apply(quarter);
        }
        CHECK(cube.is_solved());
        cube = FaceletCube::solved();
        cube.apply(quarter);
        cube.apply(quarter);
        CHECK(!cube.is_solved());
        CHECK_EQ(cube.stickers[to_index(face) * 9 + 4], to_index(face));  // centre never moves
    }
}

ABYSS_TEST(geometry_u_turn_cycles_top_rows_correctly) {
    // U (clockwise from above) sends the F top row to L, L to B, B to R, R to F.
    FaceletCube cube = FaceletCube::solved();
    cube.apply(Move::U);
    const auto sticker = [&](Face face, int index) { return cube.stickers[to_index(face) * 9 + index]; };
    for (int col = 0; col < 3; ++col) {
        CHECK_EQ(sticker(Face::L, col), static_cast<std::uint8_t>(to_index(Face::F)));
        CHECK_EQ(sticker(Face::B, col), static_cast<std::uint8_t>(to_index(Face::L)));
        CHECK_EQ(sticker(Face::R, col), static_cast<std::uint8_t>(to_index(Face::B)));
        CHECK_EQ(sticker(Face::F, col), static_cast<std::uint8_t>(to_index(Face::R)));
        CHECK_EQ(sticker(Face::U, col), static_cast<std::uint8_t>(to_index(Face::U)));
    }
    // The U face itself rotates: U0 <- U6 (left column becomes the top row).
    CHECK_EQ(sticker(Face::U, 0), static_cast<std::uint8_t>(to_index(Face::U)));
}

ABYSS_TEST(geometry_r_turn_sends_front_right_column_to_up) {
    // R (clockwise from the right) lifts the front-right column onto the U face.
    FaceletCube cube = FaceletCube::solved();
    cube.apply(Move::R);
    const auto sticker = [&](Face face, int index) { return cube.stickers[to_index(face) * 9 + index]; };
    CHECK_EQ(sticker(Face::U, 2), static_cast<std::uint8_t>(to_index(Face::F)));
    CHECK_EQ(sticker(Face::U, 5), static_cast<std::uint8_t>(to_index(Face::F)));
    CHECK_EQ(sticker(Face::U, 8), static_cast<std::uint8_t>(to_index(Face::F)));
    CHECK_EQ(sticker(Face::B, 6), static_cast<std::uint8_t>(to_index(Face::U)));
}

ABYSS_TEST(geometry_corner_and_edge_layouts_are_consistent) {
    const auto& geometry = Geometry::instance();
    const auto& corners = geometry.corners();
    const auto& edges = geometry.edges();

    for (std::size_t c = 0; c < kCornerCount; ++c) {
        // Primary facelet must belong to a U or D face for every corner.
        const auto primary_face = static_cast<Face>(corners.facelets[c][0] / 9);
        CHECK(primary_face == Face::U || primary_face == Face::D);
        // Colours must be three distinct faces.
        CHECK(corners.colors[c][0] != corners.colors[c][1]);
        CHECK(corners.colors[c][1] != corners.colors[c][2]);
        CHECK(corners.colors[c][0] != corners.colors[c][2]);
    }

    for (std::size_t e = 0; e < kEdgeCount; ++e) {
        const auto primary_face = static_cast<Face>(edges.facelets[e][0] / 9);
        const bool middle = e >= 8;
        if (middle) {
            CHECK(primary_face == Face::F || primary_face == Face::B);
        } else {
            CHECK(primary_face == Face::U || primary_face == Face::D);
        }
        CHECK(edges.colors[e][0] != edges.colors[e][1]);
    }
}
