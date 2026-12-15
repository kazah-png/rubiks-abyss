// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include <chrono>
#include <cstring>
#include <iostream>

#include "abyss_test.hpp"

namespace abyss::test {

int run_all(int argc, char** argv) {
    const char* filter = nullptr;
    bool list_only = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--filter") == 0 && i + 1 < argc) {
            filter = argv[++i];
        } else if (std::strcmp(argv[i], "--list") == 0) {
            list_only = true;
        }
    }

    std::size_t passed = 0;
    std::size_t failed = 0;
    std::vector<std::string> failures;
    const auto start = std::chrono::steady_clock::now();

    for (const Case& test_case : registry()) {
        if (filter != nullptr && test_case.name.find(filter) == std::string::npos) {
            continue;
        }
        if (list_only) {
            std::cout << test_case.name << '\n';
            continue;
        }
        try {
            test_case.function();
            ++passed;
        } catch (const Failure& failure) {
            ++failed;
            failures.push_back(test_case.name + "\n    " + failure.message);
            std::cout << "[ FAIL ] " << test_case.name << '\n';
        } catch (const std::exception& error) {
            ++failed;
            failures.push_back(test_case.name + "\n    unexpected exception: " + error.what());
            std::cout << "[ FAIL ] " << test_case.name << " (exception)\n";
        }
    }

    if (list_only) {
        return 0;
    }

    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    for (const auto& failure : failures) {
        std::cout << "------------------------------------------------------------\n" << failure << '\n';
    }
    std::cout << (failed == 0 ? "[  OK  ] " : "[ FAIL ] ") << passed << " passed, " << failed << " failed, "
              << elapsed.count() << " ms\n";
    return failed == 0 ? 0 : 1;
}

}  // namespace abyss::test

int main(int argc, char** argv) {
    return ::abyss::test::run_all(argc, argv);
}
