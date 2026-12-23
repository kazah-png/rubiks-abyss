// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Facelet layer: conversion, parsing, formatting, and agreement with the
// cubie engine on every move.

#include <algorithm>
#include <string>

#include "abyss/core/facelet.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/validation.hpp"
#include "abyss_test.hpp"

using namespace abyss::core;

ABYSS_TEST(facelet_solved_string_is_standard_urfdlb) {
    CHECK_EQ(to_facelet_string(FaceletCube::solved()),
             std::string("UUUUUUUUURRRRRRRRRFFFFFFFFFDDDDDDDDDLLLLLLLLLBBBBBBBBB"));
}

ABYSS_TEST(facelet_parse_round_trips_with_whitespace) {
    const std::string text = "UUUUUUUUU\nRRRRRRRRR\nFFFFFFFFF\nDDDDDDDDD\nLLLLLLLLL\nBBBBBBBBB\n";
    std::string error;
    const auto parsed = parse_facelet_string(text, &error);
    REQUIRE(parsed.has_value());
    CHECK(error.empty());
    CHECK(parsed->is_solved());
}

ABYSS_TEST(facelet_parse_rejects_bad_length_and_characters) {
    std::string error;
    CHECK(!parse_facelet_string("UUU", &error).has_value());
    CHECK(!error.empty());
    std::string long_error;
    CHECK(!parse_facelet_string(std::string(54, 'X'), &long_error).has_value());
    CHECK(!long_error.empty());
}

ABYSS_TEST(facelet_conversion_is_inverse_of_cubie_representation) {
    Random rng(31337);
    for (int trial = 0; trial < 200; ++trial) {
        const CubieCube state = random_state(rng);
        const FaceletCube facelets = to_facelet(state);
        std::string error;
        const auto restored = to_cubie(facelets, &error);
        REQUIRE(restored.has_value());
        CHECK_EQ(*restored, state);
    }
}

ABYSS_TEST(facelet_and_cubie_apply_the_same_moves) {
    Random rng(8080);
    for (int trial = 0; trial < 100; ++trial) {
        const CubieCube state = random_state(rng);
        const auto moves = random_move_scramble(rng, 15);
        CubieCube cubie = state;
        FaceletCube facelet = to_facelet(state);
        for (const Move move : moves) {
            cubie.apply(move);
            facelet.apply(move);
        }
        CHECK_EQ(to_facelet(cubie), facelet);
        const auto round_trip = to_cubie(facelet);
        REQUIRE(round_trip.has_value());
        CHECK_EQ(*round_trip, cubie);
    }
}

ABYSS_TEST(facelet_detects_impossible_corner_layout) {
    FaceletCube cube = FaceletCube::solved();
    // Swap two stickers on one corner: no cubie matches that triple.
    std::swap(cube.stickers[8], cube.stickers[9]);
    std::string error;
    CHECK(!to_cubie(cube, &error).has_value());
    CHECK(!error.empty());
}

ABYSS_TEST(facelet_render_net_has_expected_shape) {
    const std::string net = render_net(FaceletCube::solved());
    // Three rows of U, three rows of L F R B, three rows of D.
    std::size_t lines = 0;
    for (const char c : net) {
        if (c == '\n') {
            ++lines;
        }
    }
    CHECK_EQ(lines, static_cast<std::size_t>(9));
    CHECK(net.find("LLL FFF RRR BBB") != std::string::npos);
}

ABYSS_TEST(facelet_centres_must_match_the_fixed_palette) {
    std::array<std::uint8_t, kFaceCount> centres{0, 1, 2, 3, 4, 5};
    const auto solved = FaceletCube::solved();
    const auto scrambled = solved.applied(Move::R).applied(Move::U);
    int tried = 0;
    do {
        for (const auto& source : {solved, scrambled}) {
            auto altered = source;
            for (std::size_t face = 0; face < kFaceCount; ++face) {
                altered.stickers[face * kFaceletPerFace + 4] = centres[face];
            }
            std::string error;
            const auto converted = to_cubie(altered, &error);
            if (tried == 0) {
                REQUIRE(converted.has_value());
                CHECK(error.empty());
                CHECK_EQ(to_facelet(*converted), source);
                CHECK(validate(altered).reachable());
            } else {
                CHECK(!converted.has_value());
                CHECK(error.find("centre") != std::string::npos);
                CHECK_EQ(validate(altered).status, StateStatus::Invalid);
            }
        }
        ++tried;
    } while (std::next_permutation(centres.begin(), centres.end()));
    CHECK_EQ(tried, 720);
}

ABYSS_TEST(facelet_duplicate_pieces_with_balanced_colour_counts_are_structural_errors) {
    auto corners = CubieCube::solved();
    // Replace URF and DLF by UFL and DFR. Every colour still occurs nine times.
    corners.cp[0] = 1;
    corners.cp[5] = 4;
    auto edges = CubieCube::solved();
    // Replace UR and DL by UL and DR, preserving the colour totals.
    edges.ep[0] = 2;
    edges.ep[6] = 4;
    for (const auto& state : {corners, edges}) {
        const auto facelets = to_facelet(state);
        for (std::uint8_t colour = 0; colour < kFaceCount; ++colour) {
            CHECK_EQ(std::count(facelets.stickers.begin(), facelets.stickers.end(), colour), 9);
        }
        std::string error;
        CHECK(!to_cubie(facelets, &error).has_value());
        CHECK(error.find("duplicate") != std::string::npos);
        CHECK_EQ(validate(facelets).status, StateStatus::Invalid);
    }
}

ABYSS_TEST(facelet_conversion_preserves_structural_but_unreachable_states) {
    auto twist = CubieCube::solved();
    twist.co[0] = 1;
    auto flip = CubieCube::solved();
    flip.eo[0] = 1;
    auto parity = CubieCube::solved();
    std::swap(parity.ep[0], parity.ep[1]);
    for (const auto& state : {twist, flip, parity}) {
        const auto facelets = to_facelet(state);
        std::string error;
        const auto parsed = to_cubie(facelets, &error);
        REQUIRE(parsed.has_value());
        CHECK_EQ(*parsed, state);
        CHECK(error.empty());
        CHECK_EQ(validate(facelets).status, StateStatus::Unreachable);
    }
}
