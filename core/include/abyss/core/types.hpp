// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Fundamental vocabulary of the cube model: faces, colours, moves, metrics.
//
// Conventions (see docs/mathematical_foundations/conventions.md):
//   * Faces are indexed U=0 R=1 F=2 D=3 L=4 B=5, matching the facelet string
//     order "UUUUUUUUURRRRRRRRRFFFFFFFFFDDDDDDDDDLLLLLLLLLBBBBBBBBB".
//   * A facelet is indexed as face * 9 + row * 3 + col, where rows run from the
//     top of the face as seen from outside and columns from the left.
//   * Move ids are face-major: id / 3 is the face, id % 3 + 1 the turn amount.
//     Amount 1 is a clockwise quarter turn as seen from outside the face.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace abyss::core {

inline constexpr std::size_t kFaceCount = 6;
inline constexpr std::size_t kFaceletCount = 54;
inline constexpr std::size_t kFaceletPerFace = 9;
inline constexpr std::size_t kCornerCount = 8;
inline constexpr std::size_t kEdgeCount = 12;
inline constexpr std::size_t kMoveCount = 18;

enum class Face : std::uint8_t { U = 0, R = 1, F = 2, D = 3, L = 4, B = 5 };

constexpr std::uint8_t to_index(Face face) noexcept {
    return static_cast<std::uint8_t>(face);
}

enum class Color : std::uint8_t { U = 0, R = 1, F = 2, D = 3, L = 4, B = 5 };

constexpr std::uint8_t to_index(Color color) noexcept {
    return static_cast<std::uint8_t>(color);
}

//! Letter used in human-readable facelet strings ('U', 'R', 'F', 'D', 'L', 'B').
char face_letter(Face face) noexcept;
//! Letter used for a sticker colour; identical to face_letter for the solved palette.
char color_letter(Color color) noexcept;
//! Parses a single face letter; returns std::nullopt for unknown input.
std::optional<Face> parse_face(char letter) noexcept;
std::optional<Color> parse_color(char letter) noexcept;

//! The 18 face turns of the half-turn metric move set.
enum class Move : std::uint8_t {
    U = 0,
    U2,
    U3,
    R,
    R2,
    R3,
    F,
    F2,
    F3,
    D,
    D2,
    D3,
    L,
    L2,
    L3,
    B,
    B2,
    B3,
};

constexpr Face move_face(Move move) noexcept {
    return static_cast<Face>(static_cast<std::uint8_t>(move) / 3);
}

//! Turn amount in quarter turns: 1, 2 or 3.
constexpr int move_amount(Move move) noexcept {
    return static_cast<int>(static_cast<std::uint8_t>(move) % 3) + 1;
}

//! True for half turns (U2, R2, ...).
constexpr bool is_half_turn(Move move) noexcept {
    return move_amount(move) == 2;
}

//! Inverse of a move: U <-> U3, R2 -> R2, ...
constexpr Move inverse(Move move) noexcept {
    const auto face = static_cast<std::uint8_t>(move) / 3;
    const auto amount = static_cast<std::uint8_t>(move) % 3;  // 0,1,2 -> 1,2,3 quarters
    // Invert within the three-turn cycle: 0 -> 2, 1 -> 1, 2 -> 0.
    const auto inverted = static_cast<std::uint8_t>((2 - amount) % 3);
    return static_cast<Move>(face * 3 + inverted);
}

//! Canonical name ("U", "R2", "F3" -> "F'").
std::string move_name(Move move);
//! Parses "U", "U2", "U'", "u", "u2", "u'" (wrapping turns included).
std::optional<Move> parse_move(std::string_view token);

//! Cost metrics used to evaluate solution length.
enum class Metric : std::uint8_t {
    HTM,  //!< Half-turn metric: every face turn costs 1.
    QTM,  //!< Quarter-turn metric: half turns cost 2.
    STM,  //!< Slice-turn metric: identical to HTM for face-turn-only algebra.
};

std::string metric_name(Metric metric);
std::optional<Metric> parse_metric(std::string_view name);

//! Cost of one move under a metric.
constexpr int move_cost(Move move, Metric metric) noexcept {
    if (metric == Metric::QTM && is_half_turn(move)) {
        return 2;
    }
    return 1;
}

int sequence_cost(std::span<const Move> moves, Metric metric) noexcept;

//! A move sequence with canonical helpers.
class MoveSequence {
public:
    MoveSequence() = default;
    explicit MoveSequence(std::span<const Move> moves) : moves_(moves.begin(), moves.end()) {}

    void push_back(Move move) { moves_.push_back(move); }
    void append(std::span<const Move> moves) { moves_.insert(moves_.end(), moves.begin(), moves.end()); }
    void append(const MoveSequence& other) { append(other.span()); }

    [[nodiscard]] std::span<const Move> span() const noexcept { return moves_; }
    //! Implicit view so sequences can be passed to span-taking APIs.
    operator std::span<const Move>() const noexcept { return moves_; }
    [[nodiscard]] const std::vector<Move>& moves() const noexcept { return moves_; }
    [[nodiscard]] std::size_t size() const noexcept { return moves_.size(); }
    [[nodiscard]] bool empty() const noexcept { return moves_.empty(); }
    [[nodiscard]] const Move& operator[](std::size_t index) const { return moves_[index]; }

    [[nodiscard]] MoveSequence inverse() const;
    //! Removes adjacent commuting/cancelling noise, e.g. "U U2" -> "U'".
    //! The result denotes the same group element. Turns of the same face are
    //! merged; adjacent same-axis-face pairs are never reordered.
    [[nodiscard]] MoveSequence simplified() const;
    [[nodiscard]] int cost(Metric metric) const noexcept { return sequence_cost(span(), metric); }
    [[nodiscard]] std::string to_string() const;

private:
    std::vector<Move> moves_;
};

//! Parses a whitespace separated move sequence; fails on unknown tokens.
std::optional<MoveSequence> parse_move_sequence(std::string_view text, std::string* error = nullptr);

}  // namespace abyss::core
