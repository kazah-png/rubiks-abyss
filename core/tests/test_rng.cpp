// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Determinism of the RNG, validity of generated scrambles, and the statistical
// sanity of uniform random-state sampling.

#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "abyss/core/invariants.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/validation.hpp"
#include "abyss_test.hpp"

using namespace abyss::core;

ABYSS_TEST(rng_same_seed_same_stream) {
    Random a(123456789);
    Random b(123456789);
    for (int i = 0; i < 1000; ++i) {
        CHECK_EQ(a.next_u64(), b.next_u64());
    }
}

ABYSS_TEST(rng_different_seeds_diverge) {
    Random a(1);
    Random b(2);
    int equal = 0;
    for (int i = 0; i < 1000; ++i) {
        if (a.next_u64() == b.next_u64()) {
            ++equal;
        }
    }
    CHECK(equal < 3);
}

ABYSS_TEST(rng_string_seeding_is_stable) {
    Random a = Random::from_string("abyss-experiment-1");
    Random b = Random::from_string("abyss-experiment-1");
    CHECK_EQ(a.next_u64(), b.next_u64());
}

ABYSS_TEST(rng_uniform_is_roughly_flat) {
    Random rng(2024);
    std::array<int, 10> buckets{};
    constexpr int kDraws = 200000;
    for (int i = 0; i < kDraws; ++i) {
        ++buckets[rng.uniform(10)];
    }
    for (const int count : buckets) {
        CHECK_NEAR(count, kDraws / 10, 1000);
    }
}

ABYSS_TEST(rng_shuffle_produces_permutations) {
    Random rng(99);
    for (int trial = 0; trial < 50; ++trial) {
        std::array<std::uint8_t, 8> values{0, 1, 2, 3, 4, 5, 6, 7};
        rng.shuffle(values);
        CHECK(is_permutation(values));
    }
}

ABYSS_TEST(scramble_never_repeats_a_face) {
    Random rng(7);
    for (int trial = 0; trial < 100; ++trial) {
        const auto moves = random_move_scramble(rng, 25);
        CHECK_EQ(moves.size(), static_cast<std::size_t>(25));
        CHECK(has_no_consecutive_face_repeat(moves));
    }
}

ABYSS_TEST(scramble_produces_reachable_states) {
    Random rng(1234);
    for (int trial = 0; trial < 200; ++trial) {
        const auto moves = random_move_scramble(rng, 20);
        const CubieCube state = from_moves(moves);
        CHECK(is_reachable(state));
    }
}

ABYSS_TEST(random_state_is_uniform_over_corner_permutations) {
    // 8! = 40320 corner permutations; a few thousand samples must produce many
    // distinct permutations and a roughly flat first-position distribution.
    Random rng(20260101);
    std::map<std::array<std::uint8_t, 8>, int> seen;
    std::array<int, 8> first{};
    constexpr int kSamples = 4032;
    for (int i = 0; i < kSamples; ++i) {
        const CubieCube state = random_state(rng);
        ++seen[state.cp];
        ++first[state.cp[0]];
    }
    CHECK(seen.size() > 3500);  // 4032 draws over 40320 permutations
    for (const int count : first) {
        CHECK_NEAR(count, kSamples / 8, 60);
    }
}

ABYSS_TEST(random_state_is_always_reachable_and_well_formed) {
    Random rng(555);
    for (int i = 0; i < 500; ++i) {
        const CubieCube state = random_state(rng);
        const ValidationReport report = validate(state);
        CHECK(report.reachable());
        CHECK(is_permutation(state.cp));
        CHECK(is_permutation(state.ep));
    }
}
