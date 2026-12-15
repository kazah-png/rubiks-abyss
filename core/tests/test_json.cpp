// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// JSON: parsing, printing, escaping and error reporting.

#include <string>

#include "abyss/json.hpp"
#include "abyss_test.hpp"

using namespace abyss::json;

ABYSS_TEST(json_round_trips_scalars_and_containers) {
    Value value = Value::object();
    value["name"] = std::string("abyss");
    value["version"] = 1;
    value["ratio"] = 0.125;
    value["enabled"] = true;
    value["missing"] = nullptr;
    value["list"] = Value::array();
    value["list"].push(1);
    value["list"].push(std::string("two"));

    const std::string text = value.dump(0);
    std::string error;
    const auto parsed = Value::parse(text, &error);
    REQUIRE(parsed.has_value());
    CHECK(error.empty());
    CHECK_EQ(parsed->string_at("name"), std::string("abyss"));
    CHECK_EQ(parsed->int_at("version"), 1);
    CHECK_NEAR(parsed->number_at("ratio"), 0.125, 1e-12);
    CHECK(parsed->bool_at("enabled"));
    CHECK(parsed->find("missing")->is_null());
    CHECK_EQ(parsed->find("list")->size(), static_cast<std::size_t>(2));
    CHECK_EQ(parsed->find("list")->items()[1].as_string(), std::string("two"));
}

ABYSS_TEST(json_escapes_control_characters_and_quotes) {
    Value value = Value::object();
    value["text"] = std::string("line\nbreak\t\"quoted\"\\");
    const std::string text = value.dump(0);
    CHECK(text.find("\\n") != std::string::npos);
    CHECK(text.find("\\t") != std::string::npos);
    CHECK(text.find("\\\"") != std::string::npos);
    const auto parsed = Value::parse(text);
    REQUIRE(parsed.has_value());
    CHECK_EQ(parsed->string_at("text"), std::string("line\nbreak\t\"quoted\"\\"));
}

ABYSS_TEST(json_pretty_print_is_reindented_and_still_valid) {
    const auto parsed = Value::parse(R"({"a":[1,2,{"b":null}],"c":true})");
    REQUIRE(parsed.has_value());
    const std::string pretty = parsed->dump(2);
    CHECK(pretty.find("\n  \"a\"") != std::string::npos);
    const auto reparsed = Value::parse(pretty);
    REQUIRE(reparsed.has_value());
    CHECK_EQ(reparsed->find("a")->size(), static_cast<std::size_t>(3));
}

ABYSS_TEST(json_reports_syntax_errors) {
    std::string error;
    CHECK(!Value::parse("{", &error).has_value());
    CHECK(!error.empty());
    std::string trailing;
    CHECK(!Value::parse("{} extra", &trailing).has_value());
    std::string bad_number;
    CHECK(!Value::parse("1.2.3", &bad_number).has_value());
    std::string bad_key;
    CHECK(!Value::parse("{1:2}", &bad_key).has_value());
}

ABYSS_TEST(json_unicode_escape_decodes_to_utf8) {
    const auto parsed = Value::parse("\"\\u00e9\\u0041\"");
    REQUIRE(parsed.has_value());
    CHECK_EQ(parsed->as_string(),
             std::string("\xC3\xA9"
                         "A"));
}

ABYSS_TEST(json_integers_print_without_decimal_point) {
    CHECK_EQ(Value(42).dump(0), std::string("42"));
    CHECK_EQ(Value(-7).dump(0), std::string("-7"));
    CHECK_EQ(Value(2.5).dump(0), std::string("2.5"));
}
