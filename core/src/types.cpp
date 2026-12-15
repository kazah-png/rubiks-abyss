// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/types.hpp"

#include <cctype>
#include <sstream>

namespace abyss::core {
namespace {

constexpr char kFaceLetters[kFaceCount] = {'U', 'R', 'F', 'D', 'L', 'B'};

std::optional<Face> face_from_letter(char letter) noexcept {
    const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    for (std::size_t i = 0; i < kFaceCount; ++i) {
        if (kFaceLetters[i] == upper) {
            return static_cast<Face>(i);
        }
    }
    return std::nullopt;
}

std::string_view metric_text(Metric metric) noexcept {
    switch (metric) {
        case Metric::HTM:
            return "HTM";
        case Metric::QTM:
            return "QTM";
        case Metric::STM:
            return "STM";
    }
    return "HTM";
}

}  // namespace

char face_letter(Face face) noexcept {
    return kFaceLetters[to_index(face)];
}
char color_letter(Color color) noexcept {
    return kFaceLetters[to_index(color)];
}

std::optional<Face> parse_face(char letter) noexcept {
    return face_from_letter(letter);
}

std::optional<Color> parse_color(char letter) noexcept {
    const auto face = face_from_letter(letter);
    if (!face.has_value()) {
        return std::nullopt;
    }
    return static_cast<Color>(to_index(*face));
}

std::string move_name(Move move) {
    std::string name(1, face_letter(move_face(move)));
    switch (move_amount(move)) {
        case 1:
            break;
        case 2:
            name += '2';
            break;
        default:
            name += '\'';
            break;
    }
    return name;
}

std::optional<Move> parse_move(std::string_view token) {
    if (token.empty()) {
        return std::nullopt;
    }
    const auto face = face_from_letter(token.front());
    if (!face.has_value()) {
        return std::nullopt;
    }
    int amount = 1;
    if (token.size() == 2) {
        const char suffix = token[1];
        if (suffix == '2') {
            amount = 2;
        } else if (suffix == '\'') {
            amount = 3;
        } else {
            return std::nullopt;
        }
    } else if (token.size() != 1) {
        return std::nullopt;
    }
    return static_cast<Move>(to_index(*face) * 3 + (amount - 1));
}

std::string metric_name(Metric metric) {
    return std::string(metric_text(metric));
}

std::optional<Metric> parse_metric(std::string_view name) {
    std::string upper;
    upper.reserve(name.size());
    for (const char c : name) {
        upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    if (upper == "HTM") {
        return Metric::HTM;
    }
    if (upper == "QTM") {
        return Metric::QTM;
    }
    if (upper == "STM") {
        return Metric::STM;
    }
    return std::nullopt;
}

int sequence_cost(std::span<const Move> moves, Metric metric) noexcept {
    int cost = 0;
    for (const Move move : moves) {
        cost += move_cost(move, metric);
    }
    return cost;
}

MoveSequence MoveSequence::inverse() const {
    MoveSequence result;
    for (auto it = moves_.rbegin(); it != moves_.rend(); ++it) {
        result.moves_.push_back(core::inverse(*it));
    }
    return result;
}

MoveSequence MoveSequence::simplified() const {
    MoveSequence result;
    for (const Move move : moves_) {
        if (!result.moves_.empty() && move_face(result.moves_.back()) == move_face(move)) {
            const int combined = (move_amount(result.moves_.back()) + move_amount(move)) % 4;
            result.moves_.pop_back();
            if (combined != 0) {
                result.moves_.push_back(static_cast<Move>(to_index(move_face(move)) * 3 + (combined - 1)));
            }
            continue;
        }
        result.moves_.push_back(move);
    }
    return result;
}

std::string MoveSequence::to_string() const {
    std::string text;
    for (const Move move : moves_) {
        if (!text.empty()) {
            text += ' ';
        }
        text += move_name(move);
    }
    return text;
}

std::optional<MoveSequence> parse_move_sequence(std::string_view text, std::string* error) {
    MoveSequence sequence;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) {
            ++i;
        }
        if (i >= text.size()) {
            break;
        }
        std::size_t start = i;
        while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) {
            ++i;
        }
        const std::string_view token = text.substr(start, i - start);
        const auto move = parse_move(token);
        if (!move.has_value()) {
            if (error != nullptr) {
                std::ostringstream message;
                message << "invalid move token '" << token << "' at offset " << start
                        << " (expected U, R, F, D, L or B with optional '2' or \"'\")";
                *error = message.str();
            }
            return std::nullopt;
        }
        sequence.push_back(*move);
    }
    return sequence;
}

}  // namespace abyss::core
