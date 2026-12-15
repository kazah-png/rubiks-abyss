// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Minimal self-contained test harness: registration by static initialisation,
// one process per test binary, failures reported with file:line and message.
// Deliberately dependency-free so a build never needs the network.

#pragma once

#include <exception>
#include <sstream>
#include <string>
#include <vector>

namespace abyss::test {

struct Case {
    std::string name;
    void (*function)();
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

struct Registrar {
    Registrar(std::string name, void (*function)()) { registry().push_back({std::move(name), function}); }
};

struct Failure : std::exception {
    std::string message;
    explicit Failure(std::string text) : message(std::move(text)) {}
    [[nodiscard]] const char* what() const noexcept override { return message.c_str(); }
};

//! Runs every registered case; returns 0 when all pass.
int run_all(int argc, char** argv);

//! Formats a value for failure messages; falls back to a placeholder.
template <typename T>
std::string show(const T& value) {
    std::ostringstream stream;
    if constexpr (requires { stream << value; }) {
        stream << value;
    } else {
        stream << "<unprintable>";
    }
    return stream.str();
}

inline std::string show(const std::string& value) {
    return value;
}
inline std::string show(const char* value) {
    return value == nullptr ? "<null>" : std::string(value);
}
inline std::string show(bool value) {
    return value ? "true" : "false";
}

}  // namespace abyss::test

#define ABYSS_CONCAT_INNER(a, b) a##b
#define ABYSS_CONCAT(a, b) ABYSS_CONCAT_INNER(a, b)

#define ABYSS_TEST(name)                                                                \
    static void name();                                                                 \
    static const ::abyss::test::Registrar ABYSS_CONCAT(name, _registrar){#name, &name}; \
    static void name()

#define ABYSS_FAIL(message)                                             \
    do {                                                                \
        std::ostringstream abyss_detail;                                \
        abyss_detail << __FILE__ << ':' << __LINE__ << ": " << message; \
        throw ::abyss::test::Failure(abyss_detail.str());               \
    } while (false)

#define CHECK(condition)                             \
    do {                                             \
        if (!(condition)) {                          \
            ABYSS_FAIL("CHECK failed: " #condition); \
        }                                            \
    } while (false)

#define CHECK_EQ(actual, expected)                                                     \
    do {                                                                               \
        const auto abyss_actual = (actual);                                            \
        const auto abyss_expected = (expected);                                        \
        if (!(abyss_actual == abyss_expected)) {                                       \
            ABYSS_FAIL("CHECK_EQ failed: " #actual " == " #expected "\n    actual:   " \
                       << ::abyss::test::show(abyss_actual)                            \
                       << "\n    expected: " << ::abyss::test::show(abyss_expected));  \
        }                                                                              \
    } while (false)

#define CHECK_NEAR(actual, expected, tolerance)                                                            \
    do {                                                                                                   \
        const double abyss_actual = static_cast<double>(actual);                                           \
        const double abyss_expected = static_cast<double>(expected);                                       \
        const double abyss_tolerance = static_cast<double>(tolerance);                                     \
        const double abyss_delta =                                                                         \
            abyss_actual > abyss_expected ? abyss_actual - abyss_expected : abyss_expected - abyss_actual; \
        if (!(abyss_delta <= abyss_tolerance)) {                                                           \
            ABYSS_FAIL("CHECK_NEAR failed: " #actual " ~ " #expected "\n    actual:   "                    \
                       << abyss_actual << "\n    expected: " << abyss_expected);                           \
        }                                                                                                  \
    } while (false)

#define REQUIRE(condition)                             \
    do {                                               \
        if (!(condition)) {                            \
            ABYSS_FAIL("REQUIRE failed: " #condition); \
        }                                              \
    } while (false)
