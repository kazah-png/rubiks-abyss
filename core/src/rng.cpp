// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/rng.hpp"

#include <bit>
#include <cstdint>

namespace abyss::core {
namespace {

constexpr std::uint64_t rotl(std::uint64_t x, int k) noexcept {
    return (x << k) | (x >> (64 - k));
}

std::uint64_t splitmix64(std::uint64_t& state) noexcept {
    std::uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

}  // namespace

Random::Random(std::uint64_t seed) noexcept : seed_(seed) {
    std::uint64_t state = seed;
    for (auto& word : state_) {
        word = splitmix64(state);
    }
    // Guard against an all-zero state, which xoshiro cannot leave.
    if ((state_[0] | state_[1] | state_[2] | state_[3]) == 0) {
        state_[0] = 0x9E3779B97F4A7C15ULL;
    }
}

Random Random::from_string(std::string_view seed_text) noexcept {
    constexpr std::uint64_t kOffset = 0xCBF29CE484222325ULL;
    constexpr std::uint64_t kPrime = 0x100000001B3ULL;
    std::uint64_t hash = kOffset;
    for (const char c : seed_text) {
        hash ^= static_cast<std::uint8_t>(c);
        hash *= kPrime;
    }
    return Random(hash);
}

std::uint64_t Random::next_u64() noexcept {
    const std::uint64_t result = rotl(state_[1] * 5, 7) * 9;
    const std::uint64_t t = state_[1] << 17;
    state_[2] ^= state_[0];
    state_[3] ^= state_[1];
    state_[1] ^= state_[2];
    state_[0] ^= state_[3];
    state_[2] ^= t;
    state_[3] = rotl(state_[3], 45);
    return result;
}

std::uint32_t Random::next_u32() noexcept {
    return static_cast<std::uint32_t>(next_u64() >> 32);
}

std::uint32_t Random::uniform(std::uint32_t bound) noexcept {
    if (bound <= 1) {
        return 0;
    }
    // Lemire's unbiased multiply-shift reduction.
    const std::uint64_t product = static_cast<std::uint64_t>(next_u32()) * bound;
    auto low = static_cast<std::uint32_t>(product);
    if (low < bound) {
        const std::uint32_t threshold = static_cast<std::uint32_t>(0u - bound) % bound;
        while (low < threshold) {
            const std::uint64_t retry = static_cast<std::uint64_t>(next_u32()) * bound;
            low = static_cast<std::uint32_t>(retry);
        }
    }
    return static_cast<std::uint32_t>(product >> 32);
}

double Random::next_double() noexcept {
    return static_cast<double>(next_u64() >> 11) * 0x1.0p-53;
}

}  // namespace abyss::core
