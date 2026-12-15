// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// A small software rasteriser used by the graphical environment.
//
// There is no Vulkan SDK in the reference build environment, so the cube view is
// rendered by a self-contained z-buffered rasteriser that produces an ARGB image
// the window blits with GDI. The renderer is pure C++ (no OS headers), which
// means it can be exercised headlessly in tests and reused by any future
// backend: a Vulkan renderer would consume the same scene description
// (vertices + colours) that this module produces.
//
// The renderer never contains cube logic: it receives a scene built from a
// core::CubieCube through core geometry.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "abyss/core/cubie.hpp"

namespace abyss::visual {

struct Color3 {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

//! Brand palette, one colour per face.
constexpr Color3 face_color(abyss::core::Face face) {
    switch (face) {
        case abyss::core::Face::U:
            return {238, 238, 232};
        case abyss::core::Face::R:
            return {196, 48, 48};
        case abyss::core::Face::F:
            return {44, 148, 92};
        case abyss::core::Face::D:
            return {232, 198, 66};
        case abyss::core::Face::L:
            return {226, 118, 40};
        case abyss::core::Face::B:
            return {52, 96, 186};
    }
    return {128, 128, 128};
}

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;  //!< 0xAARRGGBB

    Image() = default;
    Image(int w, int h)
        : width(w), height(h), pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0xFF000000U) {}

    void fill(std::uint32_t argb);
    void set(int x, int y, std::uint32_t argb);
    [[nodiscard]] std::uint32_t at(int x, int y) const;
    //! Writes a binary PPM (P6); returns false when the file cannot be created.
    bool save_ppm(const std::string& path) const;
};

struct Camera {
    double yaw = 0.62;      //!< radians around the vertical axis
    double pitch = -0.42;   //!< radians above the horizon
    double distance = 8.4;  //!< world units from the cube centre
    double fov_degrees = 40.0;
};

//! A triangle after projection into screen space.
struct ScreenTriangle {
    double x[3]{};
    double y[3]{};
    double z[3]{};  //!< view-space depth for the z-buffer
    std::uint32_t color = 0xFF000000U;
};

//! A projected sticker: a convex quad in screen space with a depth per corner.
struct ScreenQuad {
    double x[4]{};
    double y[4]{};
    double z[4]{};
    std::uint32_t color = 0xFF000000U;
};

//! Builds the sticker quads of a cube state and rasterises them.
class Renderer {
public:
    //! Renders the cube into `image` (which must be pre-sized).
    static void render(Image& image, const abyss::core::CubieCube& cube, const Camera& camera);

    //! The visible sticker quads, in paint order (exposed for tests and for
    //! alternative backends such as a future GPU renderer).
    static std::vector<ScreenQuad> project_quads(const abyss::core::CubieCube& cube,
                                                 const Camera& camera,
                                                 int width,
                                                 int height);

    //! The same scene as triangles, for consumers that prefer them.
    static std::vector<ScreenTriangle> project(const abyss::core::CubieCube& cube,
                                               const Camera& camera,
                                               int width,
                                               int height);
};

}  // namespace abyss::visual
