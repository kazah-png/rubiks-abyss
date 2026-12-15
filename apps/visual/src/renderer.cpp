// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Rasteriser: fills convex screen-space quads with a z-buffer test.
// Kept separate from scene.cpp so a GPU backend can replace it wholesale.

#include "abyss/visual/renderer.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <vector>

namespace abyss::visual {

void Image::fill(std::uint32_t argb) {
    std::fill(pixels.begin(), pixels.end(), argb);
}

void Image::set(int x, int y, std::uint32_t argb) {
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return;
    }
    pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = argb;
}

std::uint32_t Image::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return 0;
    }
    return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
}

bool Image::save_ppm(const std::string& path) const {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    file << "P6\n" << width << ' ' << height << "\n255\n";
    for (const std::uint32_t pixel : pixels) {
        char rgb[3] = {static_cast<char>((pixel >> 16) & 0xFF),
                       static_cast<char>((pixel >> 8) & 0xFF),
                       static_cast<char>(pixel & 0xFF)};
        file.write(rgb, 3);
    }
    return static_cast<bool>(file);
}

void Renderer::render(Image& image, const abyss::core::CubieCube& cube, const Camera& camera) {
    image.fill(0xFF101216U);
    const auto quads = project_quads(cube, camera, image.width, image.height);
    std::vector<double> depth_buffer(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height),
                                     std::numeric_limits<double>::infinity());

    for (const auto& quad : quads) {
        double min_x = quad.x[0];
        double max_x = quad.x[0];
        double min_y = quad.y[0];
        double max_y = quad.y[0];
        for (int k = 1; k < 4; ++k) {
            min_x = std::min(min_x, quad.x[k]);
            max_x = std::max(max_x, quad.x[k]);
            min_y = std::min(min_y, quad.y[k]);
            max_y = std::max(max_y, quad.y[k]);
        }
        if (max_x < 0.0 || max_y < 0.0 || min_x >= static_cast<double>(image.width) ||
            min_y >= static_cast<double>(image.height)) {
            continue;
        }
        const int x0 = std::max(0, static_cast<int>(std::floor(min_x)));
        const int x1 = std::min(image.width - 1, static_cast<int>(std::ceil(max_x)));
        const int y0 = std::max(0, static_cast<int>(std::floor(min_y)));
        const int y1 = std::min(image.height - 1, static_cast<int>(std::ceil(max_y)));

        for (int y = y0; y <= y1; ++y) {
            const double py = static_cast<double>(y) + 0.5;
            for (int x = x0; x <= x1; ++x) {
                const double px = static_cast<double>(x) + 0.5;
                // Convex-quad test: the point must stay on one side of every edge.
                bool inside = true;
                double sign = 0.0;
                for (int k = 0; k < 4 && inside; ++k) {
                    const int next = (k + 1) % 4;
                    const double ex = quad.x[next] - quad.x[k];
                    const double ey = quad.y[next] - quad.y[k];
                    const double cross = ex * (py - quad.y[k]) - ey * (px - quad.x[k]);
                    if (std::fabs(cross) < 1e-12) {
                        continue;
                    }
                    const double side = cross > 0.0 ? 1.0 : -1.0;
                    if (sign == 0.0) {
                        sign = side;
                    } else if (side != sign) {
                        inside = false;
                    }
                }
                if (!inside) {
                    continue;
                }
                // Depth: inverse-distance weighted average of the corner depths.
                double weight_sum = 0.0;
                double depth = 0.0;
                for (int k = 0; k < 4; ++k) {
                    const double distance = std::hypot(px - quad.x[k], py - quad.y[k]) + 1e-3;
                    const double weight = 1.0 / distance;
                    weight_sum += weight;
                    depth += weight * quad.z[k];
                }
                depth /= weight_sum;
                const auto index =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x);
                if (depth < depth_buffer[index]) {
                    depth_buffer[index] = depth;
                    image.pixels[index] = quad.color;
                }
            }
        }
    }
}

}  // namespace abyss::visual
