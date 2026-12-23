// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Facelet representation: 54 stickers in the canonical order
//
//   U0..U8  R0..R8  F0..F8  D0..D8  L0..L8  B0..B8
//
// Rows run top-to-bottom and columns left-to-right *as seen from outside the
// face*, so the U face's first row borders the B face and the D face's first
// row borders the F face. This matches the widely used "URFDLB" facelet string
// format, which makes states exchangeable with other tools.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "abyss/core/cubie.hpp"
#include "abyss/core/types.hpp"

namespace abyss::core {

struct FaceletCube {
    std::array<std::uint8_t, kFaceletCount> stickers{};  //!< Colour index per facelet.

    //! Cube with every sticker showing its own face colour.
    static FaceletCube solved() noexcept;

    [[nodiscard]] bool is_solved() const noexcept { return *this == solved(); }
    [[nodiscard]] Color at(std::size_t facelet) const noexcept { return static_cast<Color>(stickers[facelet]); }

    void apply(Move move) noexcept;
    [[nodiscard]] FaceletCube applied(Move move) const noexcept;
    void apply(std::span<const Move> moves) noexcept;

    friend bool operator==(const FaceletCube&, const FaceletCube&) = default;
};

//! 54-character URFDLB string ("UUUUUUUUURRR...").
std::string to_facelet_string(const FaceletCube& cube);

//! Parses a URFDLB facelet string. Whitespace is ignored; unknown characters fail.
std::optional<FaceletCube> parse_facelet_string(std::string_view text, std::string* error = nullptr);

//! Converts a cubie state to facelets. Only meaningful for structurally valid states;
//! invalid permutations produce a best-effort sticker layout.
FaceletCube to_facelet(const CubieCube& cube);

//! Converts canonical facelets to a cubie state, rejecting wrong centres and
//! duplicate/missing pieces as structural problems. Unreachable but structurally
//! valid states are preserved for a separate reachability check.
std::optional<CubieCube> to_cubie(const FaceletCube& cube, std::string* error = nullptr);

//! Multi-line "net" rendering used by the CLI inspector and the visual app.
std::string render_net(const FaceletCube& cube, char empty = ' ');

}  // namespace abyss::core
