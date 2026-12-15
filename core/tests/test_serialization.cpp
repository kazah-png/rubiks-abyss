// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Canonical state serialisation: JSON documents, hex strings, structural reports.

#include <string>

#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/core/validation.hpp"
#include "abyss_test.hpp"

using namespace abyss::core;

ABYSS_TEST(serialization_json_round_trips) {
    Random rng(11);
    for (int trial = 0; trial < 50; ++trial) {
        const CubieCube state = random_state(rng);
        const abyss::json::Value document = to_json(state);
        const auto text = document.dump(0);
        const auto parsed = abyss::json::Value::parse(text);
        REQUIRE(parsed.has_value());
        const auto restored = from_json(*parsed);
        REQUIRE(restored.has_value());
        CHECK_EQ(*restored, state);
    }
}

ABYSS_TEST(serialization_is_canonical) {
    Random rng(12);
    const CubieCube state = random_state(rng);
    CHECK_EQ(to_json(state).dump(0), to_json(state).dump(0));
    CHECK_EQ(to_hex(state), to_hex(state));
}

ABYSS_TEST(serialization_hex_round_trips) {
    Random rng(13);
    for (int trial = 0; trial < 50; ++trial) {
        const CubieCube state = random_state(rng);
        const std::string text = to_hex(state);
        CHECK_EQ(text.size(), static_cast<std::size_t>(84));
        const auto restored = from_hex(text);
        REQUIRE(restored.has_value());
        CHECK_EQ(*restored, state);
    }
}

ABYSS_TEST(serialization_rejects_malformed_documents) {
    std::string error;
    CHECK(!from_hex("nope", &error).has_value());
    CHECK(!error.empty());
    CHECK(!from_hex("cx1:zz", &error).has_value());

    abyss::json::Value broken = to_json(CubieCube::solved());
    broken["cp"] = abyss::json::Value::array();
    std::string json_error;
    CHECK(!from_json(broken, &json_error).has_value());
    CHECK(!json_error.empty());

    abyss::json::Value future = to_json(CubieCube::solved());
    future["version"] = 99;
    CHECK(!from_json(future, &json_error).has_value());
}

ABYSS_TEST(serialization_describe_reports_structure) {
    const CubieCube state = from_moves(*parse_move_sequence("R U R'"));
    const abyss::json::Value report = describe(state);
    CHECK_EQ(report.string_at("status"), std::string("reachable"));
    CHECK_EQ(report.int_at("twist_sum"), 0);
    CHECK_EQ(report.int_at("flip_sum"), 0);
    CHECK_EQ(report.find("issues")->size(), static_cast<std::size_t>(0));
    CHECK_EQ(report.string_at("facelets").size(), static_cast<std::size_t>(54));
    CHECK_EQ(report.string_at("hex").substr(0, 4), std::string("cx1:"));
}

ABYSS_TEST(serialization_describe_flags_invalid_state) {
    CubieCube broken = CubieCube::solved();
    std::swap(broken.cp[0], broken.cp[1]);
    const abyss::json::Value report = describe(broken);
    CHECK_EQ(report.string_at("status"), std::string("unreachable"));
    CHECK(report.find("issues")->size() > 0);
}
