// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/visual/session.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

#include "abyss/algorithms/kociemba/solver.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/validation.hpp"

namespace abyss::visual {

Session::Session() : cube_(core::CubieCube::solved()) {
    refresh_status();
}

void Session::apply(core::Move move) {
    cube_.apply(move);
    history_.push_back(move);
    if (cube_.is_solved()) {
        solution_.clear();
        playback_index_ = 0;
        playing_ = false;
    }
    refresh_status();
}

void Session::scramble(std::uint64_t seed, std::size_t length) {
    core::Random rng(seed);
    const auto moves = core::random_move_scramble(rng, length);
    cube_ = core::from_moves(moves);
    history_.assign(moves.begin(), moves.end());
    solution_.clear();
    playback_index_ = 0;
    playing_ = false;
    std::ostringstream text;
    text << "scrambled with " << moves.size() << " moves (seed " << seed << ")";
    status_ = text.str();
}

bool Session::solve() {
    algorithms::KociembaSolver solver;
    const auto start = std::chrono::steady_clock::now();
    const algorithms::Solution solution = solver.solve(cube_, algorithms::SolveOptions{.max_depth = 24});
    last_solve_seconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (!solution.solved()) {
        status_ = std::string("no solution: ") + std::string(algorithms::to_string(solution.status));
        return false;
    }
    solution_ = solution.moves;
    playback_index_ = 0;
    playing_ = false;
    std::ostringstream text;
    text << "solution: " << solution_.size() << " moves, " << solution.stats.nodes_expanded << " nodes ("
         << last_solve_seconds_ << " s) - press P to play";
    status_ = text.str();
    return true;
}

void Session::undo() {
    if (history_.empty()) {
        return;
    }
    const core::Move last = history_.back();
    history_.pop_back();
    cube_.apply(core::inverse(last));
    refresh_status();
}

void Session::reset() {
    cube_ = core::CubieCube::solved();
    history_.clear();
    solution_.clear();
    playback_index_ = 0;
    playing_ = false;
    refresh_status();
}

void Session::set_state(const core::CubieCube& cube) {
    cube_ = cube;
    history_.clear();
    solution_.clear();
    playback_index_ = 0;
    playing_ = false;
    refresh_status();
}

void Session::start_playback() {
    if (solution_.empty()) {
        return;
    }
    playing_ = true;
    playback_index_ = 0;
}

void Session::stop_playback() {
    playing_ = false;
}

bool Session::step_playback() {
    if (!playing_ || playback_index_ >= solution_.size()) {
        playing_ = false;
        return false;
    }
    cube_.apply(solution_[playback_index_]);
    ++playback_index_;
    if (playback_index_ >= solution_.size()) {
        playing_ = false;
        refresh_status();
    }
    return true;
}

void Session::orbit(double delta_yaw, double delta_pitch) {
    camera_.yaw += delta_yaw;
    camera_.pitch = std::clamp(camera_.pitch + delta_pitch, -1.45, 1.45);
}

void Session::zoom(double delta) {
    camera_.distance = std::clamp(camera_.distance + delta, 5.0, 20.0);
}

void Session::render(Image& image) const {
    Renderer::render(image, cube_, camera_);
}

void Session::refresh_status() {
    if (cube_.is_solved()) {
        status_ = "solved - keys: U R F D L B (+Shift = counter-clockwise), Z undo, C scramble, S solve, P play";
        return;
    }
    const auto report = core::validate(cube_);
    std::ostringstream text;
    text << core::to_string(report.status) << " - " << history_.size() << " moves applied";
    if (!solution_.empty()) {
        text << " - solution loaded (" << solution_.size() << " moves)";
    }
    status_ = text.str();
}

}  // namespace abyss::visual
