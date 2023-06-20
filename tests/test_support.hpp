// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace mrtest {

struct Failure {
    std::string test;
    std::string expr;
    std::string file;
    int line = 0;
};

struct State {
    std::vector<std::pair<std::string, std::function<void()>>> tests;
    std::string current;
    int checks = 0;
    int failures = 0;
    std::vector<Failure> failureList;
};

inline State& state() {
    static State s;
    return s;
}

struct Registrar {
    Registrar(std::string name, std::function<void()> fn) {
        state().tests.push_back({std::move(name), std::move(fn)});
    }
};

inline void reportFailure(const char* expr, const char* file, int line) {
    State& s = state();
    ++s.failures;
    s.failureList.push_back({s.current, expr, file, line});
    std::cerr << "  FAIL: " << file << ":" << line << "  (" << expr << ")\n";
}

inline bool check(bool ok, const char* expr, const char* file, int line, bool required) {
    State& s = state();
    ++s.checks;
    if (!ok) {
        reportFailure(expr, file, line);
        if (required) throw std::runtime_error("required check failed");
        return false;
    }
    return true;
}

inline int runAll() {
    State& s = state();
    int passedTests = 0;
    int failedTests = 0;
    for (const auto& [name, fn] : s.tests) {
        s.current = name;
        std::cout << "[ RUN ] " << name << "\n";
        std::size_t before = s.failureList.size();
        try {
            fn();
        } catch (const std::exception& ex) {
            ++s.failures;
            s.failureList.push_back({name, std::string("unexpected exception: ") + ex.what(), "", 0});
            std::cerr << "  EXCEPTION: " << ex.what() << "\n";
        } catch (...) {
            ++s.failures;
            s.failureList.push_back({name, "unknown exception", "", 0});
            std::cerr << "  EXCEPTION: unknown\n";
        }
        if (s.failureList.size() == before) {
            ++passedTests;
            std::cout << "[  OK ] " << name << "\n";
        } else {
            ++failedTests;
            std::cout << "[FAIL] " << name << "\n";
        }
    }
    std::cout << "\nTests: " << passedTests << " passed, " << failedTests << " failed, "
              << (passedTests + failedTests) << " total\n";
    std::cout << "Checks: " << (s.checks - s.failures) << " passed, " << s.failures << " failed, "
              << s.checks << " total\n";
    return failedTests == 0 ? 0 : 1;
}

} // namespace mrtest

#define MR_CONCAT_INNER(a, b) a##b
#define MR_CONCAT(a, b) MR_CONCAT_INNER(a, b)

#define TEST(name)                                                                            \
    static void MR_CONCAT(test_fn_, __LINE__)();                                              \
    static ::mrtest::Registrar MR_CONCAT(test_reg_, __LINE__)(name,                           \
                                                              &MR_CONCAT(test_fn_, __LINE__)); \
    static void MR_CONCAT(test_fn_, __LINE__)()

#define CHECK(expr) ::mrtest::check(static_cast<bool>(expr), #expr, __FILE__, __LINE__, false)
#define CHECK_FALSE(expr) \
    ::mrtest::check(!(static_cast<bool>(expr)), "!(" #expr ")", __FILE__, __LINE__, false)
#define REQUIRE(expr) ::mrtest::check(static_cast<bool>(expr), #expr, __FILE__, __LINE__, true)
#define REQUIRE_FALSE(expr) \
    ::mrtest::check(!(static_cast<bool>(expr)), "!(" #expr ")", __FILE__, __LINE__, true)

#define CHECK_EQ(a, b) ::mrtest::check((a) == (b), #a " == " #b, __FILE__, __LINE__, false)
#define REQUIRE_EQ(a, b) ::mrtest::check((a) == (b), #a " == " #b, __FILE__, __LINE__, true)
#define CHECK_NE(a, b) ::mrtest::check((a) != (b), #a " != " #b, __FILE__, __LINE__, false)
#define CHECK_NEAR(a, b, eps)                                                             \
    ::mrtest::check(std::abs(static_cast<double>(a) - static_cast<double>(b)) <= (eps), \
                    #a " ~= " #b, __FILE__, __LINE__, false)
