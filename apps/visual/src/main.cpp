// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// abyss-visual: interactive viewer, or a headless frame exporter.
//
//   abyss-visual --render frame.ppm [--state <spec>] [--scramble "R U"] [--size 1024x768]
//   abyss-visual                                   (interactive window)

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "abyss/core/facelet.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/visual/renderer.hpp"
#include "abyss/visual/session.hpp"

namespace {

struct Options {
    std::string render_path;
    std::string state;
    std::string scramble;
    std::string seed;
    int width = 900;
    int height = 680;
    double yaw = 0.62;
    double pitch = -0.42;
    double distance = 8.4;
};

std::optional<abyss::core::CubieCube> parse_state(const std::string& text, std::string* error) {
    if (text == "solved") {
        return abyss::core::CubieCube::solved();
    }
    if (text.rfind("cx1:", 0) == 0) {
        return abyss::core::from_hex(text, error);
    }
    if (text.size() == 54) {
        const auto facelets = abyss::core::parse_facelet_string(text, error);
        if (!facelets.has_value()) {
            return std::nullopt;
        }
        return abyss::core::to_cubie(*facelets, error);
    }
    if (error != nullptr) {
        *error = "expected 'solved', a 54-letter facelet string or a cx1: hex state";
    }
    return std::nullopt;
}

std::string take_value(const std::vector<std::string>& args, std::size_t& index) {
    if (index + 1 >= args.size()) {
        return {};
    }
    return args[++index];
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--render") {
            options.render_path = take_value(args, i);
        } else if (arg == "--state") {
            options.state = take_value(args, i);
        } else if (arg == "--scramble") {
            options.scramble = take_value(args, i);
        } else if (arg == "--seed") {
            options.seed = take_value(args, i);
        } else if (arg == "--size") {
            const std::string value = take_value(args, i);
            const auto separator = value.find('x');
            if (separator != std::string::npos) {
                options.width = std::max(64, std::atoi(value.substr(0, separator).c_str()));
                options.height = std::max(64, std::atoi(value.substr(separator + 1).c_str()));
            }
        } else if (arg == "--yaw") {
            options.yaw = std::atof(take_value(args, i).c_str());
        } else if (arg == "--pitch") {
            options.pitch = std::atof(take_value(args, i).c_str());
        } else if (arg == "--distance") {
            options.distance = std::atof(take_value(args, i).c_str());
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "usage: abyss-visual [--render out.ppm] [--state spec] [--scramble \"R U\"]\n"
                         "                    [--size 900x680] [--yaw r] [--pitch r] [--distance d]\n"
                         "without --render the interactive window is opened (Windows)\n";
            return 0;
        } else {
            std::cerr << "abyss-visual: unknown option '" << arg << "'\n";
            return 2;
        }
    }

    abyss::visual::Session session;
    session.camera().yaw = options.yaw;
    session.camera().pitch = options.pitch;
    session.camera().distance = options.distance;

    std::string error;
    if (!options.state.empty()) {
        const auto cube = parse_state(options.state, &error);
        if (!cube.has_value()) {
            std::cerr << "abyss-visual: " << error << '\n';
            return 2;
        }
        session.set_state(*cube);
    }
    if (!options.scramble.empty()) {
        const auto moves = abyss::core::parse_move_sequence(options.scramble, &error);
        if (!moves.has_value()) {
            std::cerr << "abyss-visual: " << error << '\n';
            return 2;
        }
        for (const auto move : moves->moves()) {
            session.apply(move);
        }
    } else if (!options.seed.empty()) {
        abyss::core::Random rng = abyss::core::Random::from_string(options.seed);
        session.set_state(abyss::core::random_state(rng));
    }

    if (options.render_path.empty()) {
        return abyss::visual::run_application(session, options.width, options.height);
    }

    abyss::visual::Image image(options.width, options.height);
    session.render(image);
    if (!image.save_ppm(options.render_path)) {
        std::cerr << "abyss-visual: cannot write '" << options.render_path << "'\n";
        return 1;
    }
    std::cout << "wrote " << image.width << "x" << image.height << " frame to " << options.render_path << '\n';
    return 0;
}
