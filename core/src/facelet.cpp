// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/facelet.hpp"

#include <sstream>

#include "abyss/core/geometry.hpp"
#include "abyss/core/invariants.hpp"

namespace abyss::core {
namespace {

bool colors_match_cycle(const std::array<std::uint8_t, 3>& observed,
                        const std::array<std::uint8_t, 3>& reference,
                        std::uint8_t* rotation) {
    for (std::uint8_t r = 0; r < 3; ++r) {
        bool ok = true;
        for (std::uint8_t k = 0; k < 3; ++k) {
            ok = ok && observed[(k + r) % 3] == reference[k];
        }
        if (ok) {
            *rotation = r;
            return true;
        }
    }
    return false;
}

bool colors_match_pair(const std::array<std::uint8_t, 2>& observed,
                       const std::array<std::uint8_t, 2>& reference,
                       std::uint8_t* flipped) {
    if (observed[0] == reference[0] && observed[1] == reference[1]) {
        *flipped = 0;
        return true;
    }
    if (observed[0] == reference[1] && observed[1] == reference[0]) {
        *flipped = 1;
        return true;
    }
    return false;
}

void set_failure(std::string* error, std::string message) {
    if (error != nullptr) {
        *error = std::move(message);
    }
}

}  // namespace

FaceletCube FaceletCube::solved() noexcept {
    FaceletCube cube{};
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        cube.stickers[i] = static_cast<std::uint8_t>(i / kFaceletPerFace);
    }
    return cube;
}

void FaceletCube::apply(Move move) noexcept {
    stickers = permute_stickers(stickers, move);
}

FaceletCube FaceletCube::applied(Move move) const noexcept {
    FaceletCube result = *this;
    result.apply(move);
    return result;
}

void FaceletCube::apply(std::span<const Move> moves) noexcept {
    for (const Move move : moves) {
        apply(move);
    }
}

std::string to_facelet_string(const FaceletCube& cube) {
    std::string text;
    text.reserve(kFaceletCount);
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        text.push_back(face_letter(static_cast<Face>(cube.stickers[i])));
    }
    return text;
}

std::optional<FaceletCube> parse_facelet_string(std::string_view text, std::string* error) {
    std::string compact;
    compact.reserve(kFaceletCount);
    for (const char c : text) {
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
            continue;
        }
        compact.push_back(c);
    }
    if (compact.size() != kFaceletCount) {
        std::ostringstream message;
        message << "facelet string must contain exactly 54 stickers, found " << compact.size();
        set_failure(error, message.str());
        return std::nullopt;
    }
    FaceletCube cube{};
    for (std::size_t i = 0; i < kFaceletCount; ++i) {
        const auto color = parse_color(compact[i]);
        if (!color.has_value()) {
            std::ostringstream message;
            message << "invalid sticker '" << compact[i] << "' at index " << i;
            set_failure(error, message.str());
            return std::nullopt;
        }
        cube.stickers[i] = to_index(*color);
    }
    return cube;
}

FaceletCube to_facelet(const CubieCube& cube) {
    const auto& geometry = Geometry::instance();
    const auto& corners = geometry.corners();
    const auto& edges = geometry.edges();

    FaceletCube result{};
    result.stickers.fill(0xFF);
    // Centres are fixed stickers that never take part in a move.
    for (std::size_t face = 0; face < kFaceCount; ++face) {
        result.stickers[face * kFaceletPerFace + 4] = static_cast<std::uint8_t>(face);
    }
    for (std::size_t position = 0; position < kCornerCount; ++position) {
        const std::uint8_t cubie = cube.cp[position] % kCornerCount;
        const std::uint8_t orientation = cube.co[position] % 3;
        for (std::size_t k = 0; k < 3; ++k) {
            result.stickers[corners.facelets[position][k]] = corners.colors[cubie][(k + 3 - orientation) % 3];
        }
    }
    for (std::size_t position = 0; position < kEdgeCount; ++position) {
        const std::uint8_t cubie = cube.ep[position] % kEdgeCount;
        const std::uint8_t orientation = cube.eo[position] % 2;
        for (std::size_t k = 0; k < 2; ++k) {
            result.stickers[edges.facelets[position][k]] = edges.colors[cubie][(k + orientation) % 2];
        }
    }
    return result;
}

std::optional<CubieCube> to_cubie(const FaceletCube& cube, std::string* error) {
    const auto& geometry = Geometry::instance();
    const auto& corners = geometry.corners();
    const auto& edges = geometry.edges();

    std::array<int, kFaceCount> color_counts{};
    for (const std::uint8_t color : cube.stickers) {
        if (color >= kFaceCount) {
            set_failure(error, "sticker colour out of range");
            return std::nullopt;
        }
        ++color_counts[color];
    }
    for (std::size_t color = 0; color < kFaceCount; ++color) {
        if (color_counts[color] != static_cast<int>(kFaceletPerFace)) {
            std::ostringstream message;
            message << "colour '" << face_letter(static_cast<Face>(color)) << "' appears " << color_counts[color]
                    << " times (expected 9)";
            set_failure(error, message.str());
            return std::nullopt;
        }
    }

    // A URFDLB state identifies a fixed colour frame, not an arbitrary
    // relabelling of its six centres. Centres are not stored in CubieCube.
    for (std::size_t face = 0; face < kFaceCount; ++face) {
        if (cube.stickers[face * kFaceletPerFace + 4] != face) {
            std::ostringstream message;
            message << "centre colour does not match face '" << face_letter(static_cast<Face>(face)) << "'";
            set_failure(error, message.str());
            return std::nullopt;
        }
    }

    CubieCube result{};
    for (std::size_t position = 0; position < kCornerCount; ++position) {
        std::array<std::uint8_t, 3> observed{};
        for (std::size_t k = 0; k < 3; ++k) {
            observed[k] = cube.stickers[corners.facelets[position][k]];
        }
        bool matched = false;
        for (std::size_t candidate = 0; candidate < kCornerCount; ++candidate) {
            std::uint8_t rotation = 0;
            if (colors_match_cycle(observed, corners.colors[candidate], &rotation)) {
                result.cp[position] = static_cast<std::uint8_t>(candidate);
                // Facelet k hosts cubie colour (k - o), so shifting the
                // reference by r matches the observation exactly when r == o.
                result.co[position] = rotation;
                matched = true;
                break;
            }
        }
        if (!matched) {
            std::ostringstream message;
            message << "corner position " << position << " has no matching corner cubie";
            set_failure(error, message.str());
            return std::nullopt;
        }
    }

    if (!is_permutation(result.cp)) {
        set_failure(error, "duplicate corner cubie in facelet layout");
        return std::nullopt;
    }

    for (std::size_t position = 0; position < kEdgeCount; ++position) {
        std::array<std::uint8_t, 2> observed{};
        for (std::size_t k = 0; k < 2; ++k) {
            observed[k] = cube.stickers[edges.facelets[position][k]];
        }
        bool matched = false;
        for (std::size_t candidate = 0; candidate < kEdgeCount; ++candidate) {
            std::uint8_t flipped = 0;
            if (colors_match_pair(observed, edges.colors[candidate], &flipped)) {
                result.ep[position] = static_cast<std::uint8_t>(candidate);
                result.eo[position] = flipped;
                matched = true;
                break;
            }
        }
        if (!matched) {
            std::ostringstream message;
            message << "edge position " << position << " has no matching edge cubie";
            set_failure(error, message.str());
            return std::nullopt;
        }
    }

    if (!is_permutation(result.ep)) {
        set_failure(error, "duplicate edge cubie in facelet layout");
        return std::nullopt;
    }

    return result;
}

std::string render_net(const FaceletCube& cube, char empty) {
    const auto row = [&](Face face, int r) {
        std::string text;
        for (int c = 0; c < 3; ++c) {
            text.push_back(face_letter(static_cast<Face>(cube.stickers[to_index(face) * 9 + r * 3 + c])));
        }
        return text;
    };
    const std::string indent(4, empty);
    std::ostringstream out;
    for (int r = 0; r < 3; ++r) {
        out << indent << row(Face::U, r) << '\n';
    }
    for (int r = 0; r < 3; ++r) {
        out << row(Face::L, r) << ' ' << row(Face::F, r) << ' ' << row(Face::R, r) << ' ' << row(Face::B, r) << '\n';
    }
    for (int r = 0; r < 3; ++r) {
        out << indent << row(Face::D, r) << '\n';
    }
    return out.str();
}

}  // namespace abyss::core
