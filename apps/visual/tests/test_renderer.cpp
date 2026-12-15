// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// The renderer is exercised headlessly: geometry, palette and determinism can
// all be checked on the pixel buffer without a window.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>

#include "abyss/core/scramble.hpp"
#include "abyss/visual/renderer.hpp"
#include "abyss/visual/session.hpp"
#include "abyss_test.hpp"

using namespace abyss;

namespace {

std::size_t count_background(const visual::Image& image) {
    return static_cast<std::size_t>(std::count(image.pixels.begin(), image.pixels.end(), 0xFF101216U));
}

}  // namespace

ABYSS_TEST(visual_solved_cube_fills_a_third_of_the_frame) {
    visual::Image image(320, 320);
    visual::Renderer::render(image, core::CubieCube::solved(), visual::Camera{});
    const std::size_t background = count_background(image);
    const std::size_t painted = image.pixels.size() - background;
    // The isometric hexagon covers roughly a third of a square frame.
    CHECK(painted > image.pixels.size() / 4);
    CHECK(painted < image.pixels.size() * 3 / 4);
    CHECK(painted < image.pixels.size());
}

ABYSS_TEST(visual_rendering_is_deterministic) {
    visual::Image first(200, 200);
    visual::Image second(200, 200);
    const core::CubieCube state = core::from_moves(*core::parse_move_sequence("R U F2"));
    visual::Renderer::render(first, state, visual::Camera{});
    visual::Renderer::render(second, state, visual::Camera{});
    CHECK(first.pixels == second.pixels);
}

ABYSS_TEST(visual_state_changes_change_the_image) {
    visual::Image solved(200, 200);
    visual::Image scrambled(200, 200);
    visual::Renderer::render(solved, core::CubieCube::solved(), visual::Camera{});
    visual::Renderer::render(scrambled, core::from_moves(*core::parse_move_sequence("R U")), visual::Camera{});
    CHECK(solved.pixels != scrambled.pixels);
}

ABYSS_TEST(visual_scene_uses_only_the_palette_and_background) {
    visual::Image image(240, 240);
    visual::Renderer::render(image, core::from_moves(*core::parse_move_sequence("R U F")), visual::Camera{});
    std::set<std::uint32_t> colors(image.pixels.begin(), image.pixels.end());
    // Background plus at most the six stickers in a few shading levels.
    CHECK(colors.size() <= 1 + 6 * 3);
    CHECK(colors.count(0xFF101216U) == 1);
}

ABYSS_TEST(visual_projection_produces_twenty_seven_stickers) {
    const auto quads = visual::Renderer::project_quads(core::CubieCube::solved(), visual::Camera{}, 320, 240);
    CHECK_EQ(quads.size(), static_cast<std::size_t>(27));
    const auto triangles = visual::Renderer::project(core::CubieCube::solved(), visual::Camera{}, 320, 240);
    CHECK_EQ(triangles.size(), static_cast<std::size_t>(54));
}

ABYSS_TEST(visual_ppm_export_writes_a_p6_file) {
    visual::Image image(64, 48);
    image.fill(0xFF102030U);
    const auto path = std::filesystem::temp_directory_path() / "abyss-render-test.ppm";
    CHECK(image.save_ppm(path.string()));
    std::ifstream stream(path, std::ios::binary);
    std::string header;
    std::getline(stream, header);
    CHECK_EQ(header, std::string("P6"));
    std::error_code error;
    std::filesystem::remove(path, error);
}

ABYSS_TEST(visual_session_tracks_history_and_playback) {
    visual::Session session;
    CHECK(session.status().find("solved") != std::string::npos);
    session.apply(core::Move::U);
    CHECK(!session.cube().is_solved());
    CHECK_EQ(session.history().size(), static_cast<std::size_t>(1));
    session.undo();
    CHECK(session.cube().is_solved());
    session.scramble(1234, 12);
    CHECK(!session.cube().is_solved());
    CHECK(session.solve());
    CHECK(!session.solution().empty());
    session.start_playback();
    std::size_t steps = 0;
    while (session.step_playback()) {
        ++steps;
    }
    CHECK_EQ(steps, session.solution_length());
    CHECK(session.cube().is_solved());
}
