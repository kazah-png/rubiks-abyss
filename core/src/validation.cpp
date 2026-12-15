// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/core/validation.hpp"

#include <sstream>

#include "abyss/core/invariants.hpp"

namespace abyss::core {

std::string to_string(StateStatus status) {
    switch (status) {
        case StateStatus::Invalid:
            return "invalid";
        case StateStatus::Unreachable:
            return "unreachable";
        case StateStatus::Reachable:
            return "reachable";
        case StateStatus::Solved:
            return "solved";
    }
    return "invalid";
}

ValidationReport validate(const CubieCube& cube) {
    ValidationReport report;

    if (!is_permutation(cube.cp)) {
        report.issues.emplace_back("corner permutation is not a bijection of 0..7");
    }
    if (!is_permutation(cube.ep)) {
        report.issues.emplace_back("edge permutation is not a bijection of 0..11");
    }
    for (std::size_t i = 0; i < kCornerCount; ++i) {
        if (cube.co[i] > 2) {
            std::ostringstream message;
            message << "corner orientation out of range at position " << i;
            report.issues.emplace_back(message.str());
        }
    }
    for (std::size_t i = 0; i < kEdgeCount; ++i) {
        if (cube.eo[i] > 1) {
            std::ostringstream message;
            message << "edge orientation out of range at position " << i;
            report.issues.emplace_back(message.str());
        }
    }

    report.corner_twist_sum = twist_sum(cube.co);
    report.edge_flip_sum = flip_sum(cube.eo);
    if (!report.issues.empty()) {
        report.status = StateStatus::Invalid;
        return report;
    }

    report.corner_permutation_parity = permutation_parity(cube.cp);
    report.edge_permutation_parity = permutation_parity(cube.ep);

    if (report.corner_twist_sum != 0) {
        report.issues.emplace_back("corner twist sum is not 0 mod 3");
    }
    if (report.edge_flip_sum != 0) {
        report.issues.emplace_back("edge flip sum is not 0 mod 2");
    }
    if (report.corner_permutation_parity != report.edge_permutation_parity) {
        report.issues.emplace_back("corner and edge permutation parities differ");
    }

    if (!report.issues.empty()) {
        report.status = StateStatus::Unreachable;
        return report;
    }

    report.status = cube.is_solved() ? StateStatus::Solved : StateStatus::Reachable;
    return report;
}

bool is_valid(const CubieCube& cube) {
    return validate(cube).valid();
}

bool is_reachable(const CubieCube& cube) {
    return validate(cube).reachable();
}

ValidationReport validate(const FaceletCube& cube) {
    std::string error;
    const auto converted = to_cubie(cube, &error);
    if (!converted.has_value()) {
        ValidationReport report;
        report.status = StateStatus::Invalid;
        report.issues.push_back(std::move(error));
        return report;
    }
    return validate(*converted);
}

}  // namespace abyss::core
