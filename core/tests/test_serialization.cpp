// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Canonical state serialisation: JSON documents, hex strings, structural reports.

#include <limits>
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

ABYSS_TEST(serialization_rejects_fractional_cubie_bytes) {
    for (const char* field : {"cp", "co", "ep", "eo"}) {
        for (const double number : {0.5, -0.5, 255.5}) {
            auto document = to_json(CubieCube::solved());
            document[field].items()[0] = number;
            std::string error;
            CHECK(!from_json(document, &error).has_value());
            CHECK(error.find(field) != std::string::npos);
        }
    }
}

ABYSS_TEST(serialization_rejects_nonfinite_and_out_of_range_bytes) {
    for (const double number : {-1.0,
                                256.0,
                                1e100,
                                std::numeric_limits<double>::infinity(),
                                -std::numeric_limits<double>::infinity(),
                                std::numeric_limits<double>::quiet_NaN()}) {
        auto document = to_json(CubieCube::solved());
        document["eo"].items()[0] = number;
        std::string error;
        CHECK(!from_json(document, &error).has_value());
        CHECK(error.find("eo") != std::string::npos);
    }
    auto document = to_json(CubieCube::solved());
    document["eo"].items()[0] = false;
    CHECK(!from_json(document).has_value());
}

ABYSS_TEST(serialization_rejects_invalid_format_when_present) {
    for (const auto& invalid : {abyss::json::Value(""),
                                abyss::json::Value(1),
                                abyss::json::Value(nullptr),
                                abyss::json::Value("another.format")}) {
        auto document = to_json(CubieCube::solved());
        document["format"] = invalid;
        std::string error;
        CHECK(!from_json(document, &error).has_value());
        CHECK(error.find("format") != std::string::npos);
    }
}

ABYSS_TEST(serialization_rejects_invalid_version_when_present) {
    for (const auto& invalid : {abyss::json::Value(1.5),
                                abyss::json::Value(true),
                                abyss::json::Value("1"),
                                abyss::json::Value(nullptr),
                                abyss::json::Value(2),
                                abyss::json::Value(1e100),
                                abyss::json::Value(std::numeric_limits<double>::quiet_NaN())}) {
        auto document = to_json(CubieCube::solved());
        document["version"] = invalid;
        std::string error;
        CHECK(!from_json(document, &error).has_value());
        CHECK(error.find("version") != std::string::npos);
    }
}

ABYSS_TEST(serialization_preserves_unversioned_and_structurally_invalid_states) {
    // Metadata can be omitted; reachability is checked separately from decoding.
    auto document = abyss::json::Value::parse(R"({"cp":[255,1,2,3,4,5,6,7],"co":[0,0,0,0,0,0,0,0],
                                                "ep":[0,1,2,3,4,5,6,7,8,9,10,11],"eo":[0,0,0,0,0,0,0,0,0,0,0,0]})");
    REQUIRE(document.has_value());
    const auto restored = from_json(*document);
    REQUIRE(restored.has_value());
    CHECK_EQ(restored->cp[0], 255);
    CHECK(!validate(*restored).reachable());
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

ABYSS_TEST(serialization_describe_does_not_normalize_malformed_bytes) {
    // Every out-of-range orientation/identity byte and duplicate piece must
    // remain visible in the raw state, without a fabricated facelet string.
    for (const char* field : {"cp", "co", "ep", "eo"}) {
        const int limit = std::string_view(field) == "cp"   ? 8
                          : std::string_view(field) == "co" ? 3
                          : std::string_view(field) == "ep" ? 12
                                                            : 2;
        for (int value = limit; value < 256; ++value) {
            auto raw = to_json(CubieCube::solved());
            raw[field].items()[0] = value;
            const auto state = from_json(raw);
            REQUIRE(state.has_value());
            const auto report = describe(*state);
            CHECK_EQ(report.string_at("status"), std::string("invalid"));
            REQUIRE(report.find("facelets") != nullptr);
            CHECK(report.find("facelets")->is_null());
            CHECK_EQ(report.find(field)->items()[0].as_int(), value);
            CHECK_EQ(report.string_at("hex"), to_hex(*state));
            CHECK(report.find("issues")->size() > 0);
        }
    }
    auto duplicate = CubieCube::solved();
    duplicate.cp[0] = duplicate.cp[1];
    CHECK(describe(duplicate).find("facelets")->is_null());
}

ABYSS_TEST(serialization_describe_preserves_unreachable_facelets) {
    auto state = CubieCube::solved();
    state.co[0] = 1;
    const auto report = describe(state);
    CHECK_EQ(report.string_at("status"), std::string("unreachable"));
    CHECK_EQ(report.string_at("facelets"), to_facelet_string(to_facelet(state)));
    const auto restored = to_cubie(to_facelet(state));
    REQUIRE(restored.has_value());
    CHECK_EQ(*restored, state);
}
