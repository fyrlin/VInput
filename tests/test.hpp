// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A minimal harness: each TEST is independent and builds its own state.
#include <cmath>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct TestCase { std::string name; void (*run)(); };
inline std::vector<TestCase>& all_tests() {
    static std::vector<TestCase> tests;
    return tests;
}
struct RegisterTest {
    RegisterTest(const char* name, void (*run)()) { all_tests().push_back({name, run}); }
};
// CMake finds these with a regular expression: keep TEST( at the start of a line.
#define TEST(name) \
    static void test_##name(); \
    static const RegisterTest register_##name{#name, test_##name}; \
    static void test_##name()

[[noreturn]] inline void fail_check(const char* file, int line, const std::string& what) {
    throw std::runtime_error(std::string(file) + ":" + std::to_string(line) + ": " + what);
}
// A test that cannot run here (no executable memory, say) is skipped, never silently passed.
struct SkipTest { std::string why; };
[[noreturn]] inline void skip_test(const std::string& why) { throw SkipTest{why}; }
#define SKIP(why) skip_test(why)
#define CHECK(...) do { if (!(__VA_ARGS__)) fail_check(__FILE__, __LINE__, #__VA_ARGS__); } while (false)
#define CHECK_NEAR(a, b) do { \
    const double left_ = (a), right_ = (b); \
    if (!(std::abs(left_ - right_) < 1e-9)) { \
        std::ostringstream out_; \
        out_ << #a << " = " << left_ << ", expected " << right_; \
        fail_check(__FILE__, __LINE__, out_.str()); \
    } } while (false)
