// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Deterministic, portable pseudo-random number generation.
//
// Reproducibility of experiments is a hard requirement, so the platform does
// not use <random>'s distributions (their algorithms are implementation
// defined). Instead xoshiro256** is seeded through splitmix64 and all derived
// draws are written in terms of unbiased integer reduction that is identical on
// every platform.

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace abyss::core {

class Random {
public:
    explicit Random(std::uint64_t seed = 0x2545F4914F6CDD1DULL) noexcept;

    //! Re-seeds from an arbitrary string (FNV-1a, then splitmix64).
    static Random from_string(std::string_view seed_text) noexcept;

    [[nodiscard]] std::uint64_t next_u64() noexcept;
    [[nodiscard]] std::uint32_t next_u32() noexcept;
    //! Uniform integer in [0, bound); bound must be > 0.
    [[nodiscard]] std::uint32_t uniform(std::uint32_t bound) noexcept;
    //! Uniform double in [0, 1).
    [[nodiscard]] double next_double() noexcept;
    //! In-place Fisher-Yates shuffle.
    template <typename T>
    void shuffle(std::span<T> values) noexcept {
        for (std::size_t i = values.size(); i > 1; --i) {
            const std::size_t j = uniform(static_cast<std::uint32_t>(i));
            std::swap(values[i - 1], values[j]);
        }
    }
    //! In-place permutation draw: returns a uniformly random permutation of [0, n).
    template <std::size_t N>
    void shuffle(std::array<std::uint8_t, N>& values) noexcept {
        shuffle(std::span<std::uint8_t>(values));
    }

    [[nodiscard]] std::uint64_t seed() const noexcept { return seed_; }

private:
    std::uint64_t state_[4]{};
    std::uint64_t seed_ = 0;
};

}  // namespace abyss::core
