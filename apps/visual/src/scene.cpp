// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Scene construction for the visual environment.
//
// The viewer draws the classic isometric cube: three visible faces (U on top,
// L to the left, F to the right), each a parallelogram subdivided into nine
// stickers by bilinear interpolation. The construction is done directly in
// screen space, so the geometry is exact by construction and can be checked
// pixel-by-pixel in tests.
//
// Arbitrary camera rotation needs a full 3D pipeline; the renderer/scene split in
// this module is what a future Vulkan backend would replace. See
// docs/development/visual.md for the rationale and the roadmap.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "abyss/core/facelet.hpp"
#include "abyss/visual/renderer.hpp"

namespace abyss::visual {
namespace {

struct P2 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

P2 mix(const P2& a, const P2& b, double t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

//! Point inside the parallelogram with corners (0,0)->(1,0)->(1,1)->(0,1).
P2 interpolate(const std::array<P2, 4>& corners, double u, double v) {
    return mix(mix(corners[0], corners[1], u), mix(corners[3], corners[2], u), v);
}

}  // namespace

std::vector<ScreenQuad> Renderer::project_quads(const abyss::core::CubieCube& cube,
                                                const Camera& camera,
                                                int width,
                                                int height) {
    const abyss::core::FaceletCube facelets = abyss::core::to_facelet(cube);

    const double radius =
        0.5 * static_cast<double>(std::min(width, height)) / 1.45 * (8.4 / std::max(0.5, camera.distance));
    const double cx = static_cast<double>(width) * 0.5;
    const double cy = static_cast<double>(height) * 0.5;
    const double half_vertical = radius * 0.866;  // cos(30 degrees)

    // Hexagon vertices of the isometric cube, relative to the centre.
    const P2 top{0.0, -radius, 0.0};
    const P2 left_top{-half_vertical, -radius * 0.5, 0.0};
    const P2 right_top{half_vertical, -radius * 0.5, 0.0};
    const P2 middle{0.0, 0.0, 0.0};
    const P2 left_bottom{-half_vertical, radius * 0.5, 0.0};
    const P2 right_bottom{half_vertical, radius * 0.5, 0.0};
    const P2 bottom{0.0, radius, 0.0};

    struct Visible {
        abyss::core::Face face;
        std::array<P2, 4> corners;  // (top-left, top-right, bottom-right, bottom-left)
        double light;
    };
    const std::array<Visible, 3> faces = {{
        // U: rhombus between left_top, top, right_top and the centre.
        {abyss::core::Face::U, {left_top, top, right_top, middle}, 1.0},
        // L: parallelogram hanging off the left edge.
        {abyss::core::Face::L, {left_top, middle, bottom, left_bottom}, 0.74},
        // F: parallelogram hanging off the right edge.
        {abyss::core::Face::F, {middle, right_top, right_bottom, bottom}, 0.88},
    }};

    std::vector<ScreenQuad> quads;
    quads.reserve(27);
    for (const auto& visible : faces) {
        std::array<P2, 4> absolute{};
        for (std::size_t k = 0; k < 4; ++k) {
            absolute[k] = P2{cx + visible.corners[k].x,
                             cy + visible.corners[k].y,
                             static_cast<double>(k) * 0.01};  // depth only breaks ties deterministically
        }
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) {
                const std::uint8_t color_index =
                    facelets.stickers[abyss::core::to_index(visible.face) * abyss::core::kFaceletPerFace +
                                      static_cast<std::size_t>(row * 3 + col)];
                const Color3 base = face_color(static_cast<abyss::core::Face>(color_index == 0xFF ? 0 : color_index));
                const auto channel = [&](std::uint8_t value) {
                    return static_cast<std::uint32_t>(
                        std::clamp(static_cast<double>(value) * visible.light, 0.0, 255.0));
                };
                const std::uint32_t packed =
                    0xFF000000U | (channel(base.r) << 16) | (channel(base.g) << 8) | channel(base.b);

                const double u0 = (static_cast<double>(col) + 0.04) / 3.0;
                const double u1 = (static_cast<double>(col) + 0.96) / 3.0;
                const double v0 = (static_cast<double>(row) + 0.04) / 3.0;
                const double v1 = (static_cast<double>(row) + 0.96) / 3.0;

                ScreenQuad quad;
                const std::array<P2, 4> cell = {
                    interpolate(absolute, u0, v0),
                    interpolate(absolute, u1, v0),
                    interpolate(absolute, u1, v1),
                    interpolate(absolute, u0, v1),
                };
                for (int k = 0; k < 4; ++k) {
                    quad.x[k] = cell[static_cast<std::size_t>(k)].x;
                    quad.y[k] = cell[static_cast<std::size_t>(k)].y;
                    quad.z[k] = cell[static_cast<std::size_t>(k)].z;
                }
                quad.color = packed;
                quads.push_back(quad);
            }
        }
    }
    return quads;
}

std::vector<ScreenTriangle> Renderer::project(const abyss::core::CubieCube& cube,
                                              const Camera& camera,
                                              int width,
                                              int height) {
    const auto quads = project_quads(cube, camera, width, height);
    std::vector<ScreenTriangle> triangles;
    triangles.reserve(quads.size() * 2);
    for (const auto& quad : quads) {
        const int first_indices[3] = {0, 1, 2};
        const int second_indices[3] = {0, 2, 3};
        ScreenTriangle first;
        ScreenTriangle second;
        for (int k = 0; k < 3; ++k) {
            first.x[k] = quad.x[first_indices[k]];
            first.y[k] = quad.y[first_indices[k]];
            first.z[k] = quad.z[first_indices[k]];
            second.x[k] = quad.x[second_indices[k]];
            second.y[k] = quad.y[second_indices[k]];
            second.z[k] = quad.z[second_indices[k]];
        }
        first.color = quad.color;
        second.color = quad.color;
        triangles.push_back(first);
        triangles.push_back(second);
    }
    return triangles;
}

}  // namespace abyss::visual
