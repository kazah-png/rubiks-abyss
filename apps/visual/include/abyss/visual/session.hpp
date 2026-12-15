// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// ABYSS-Visual: interactive research environment.
//
// Architecture: the window only owns a camera, a cube state and an image
// buffer. Math lives in abyss::core, rendering in abyss::visual. The
// interaction layer below translates keys and mouse drags into engine calls, so
// a different front end (Vulkan, Qt, web) can reuse everything underneath.
//
// On non-Windows targets the interactive shell is compiled out; the headless
// renderer in main.cpp still works everywhere.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "abyss/core/cubie.hpp"
#include "abyss/core/types.hpp"
#include "abyss/visual/renderer.hpp"

namespace abyss::visual {

//! Camera, cube state and playback state plus the commands the UI can issue.
class Session {
public:
    Session();

    void apply(core::Move move);
    void scramble(std::uint64_t seed, std::size_t length);
    bool solve();
    void undo();
    void reset();
    //! Installs an explicit state (clears history and any loaded solution).
    void set_state(const core::CubieCube& cube);

    void start_playback();
    void stop_playback();
    bool step_playback();
    [[nodiscard]] bool playing() const noexcept { return playing_; }
    [[nodiscard]] std::size_t playback_position() const noexcept { return playback_index_; }
    [[nodiscard]] std::size_t solution_length() const noexcept { return solution_.size(); }

    void orbit(double delta_yaw, double delta_pitch);
    void zoom(double delta);

    [[nodiscard]] const core::CubieCube& cube() const noexcept { return cube_; }
    [[nodiscard]] Camera& camera() noexcept { return camera_; }
    [[nodiscard]] const Camera& camera() const noexcept { return camera_; }
    [[nodiscard]] const std::string& status() const noexcept { return status_; }
    [[nodiscard]] const std::vector<core::Move>& history() const noexcept { return history_; }
    [[nodiscard]] const std::vector<core::Move>& solution() const noexcept { return solution_; }

    void render(Image& image) const;

private:
    void refresh_status();

    core::CubieCube cube_;
    Camera camera_{};
    std::vector<core::Move> history_;
    std::vector<core::Move> solution_;
    std::size_t playback_index_ = 0;
    bool playing_ = false;
    std::string status_;
    double last_solve_seconds_ = 0.0;
};

//! Runs the interactive application; returns the process exit code.
int run_application(Session& session, int width, int height);

}  // namespace abyss::visual
