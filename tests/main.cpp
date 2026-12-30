// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test.hpp"
#include <iostream>

int main(int argc, char** argv) {
    int run = 0, failed = 0, skipped = 0;
    for (const auto& test : all_tests()) {
        if (argc > 1 && test.name != argv[1]) continue;
        ++run;
        try {
            test.run();
        } catch (const SkipTest& e) {
            ++skipped;
            std::cout << "SKIP " << test.name << "\n     " << e.why << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cerr << "FAIL " << test.name << "\n     " << e.what() << '\n';
        }
    }
    if (!run) { std::cerr << "no such test\n"; return 1; }
    std::cout << run - failed - skipped << " of " << run << " tests passed";
    if (skipped) std::cout << ", " << skipped << " skipped";
    std::cout << '\n';
    if (failed) return 1;
    return skipped == run ? 77 : 0;  // all of them skipped: tell CTest, which runs one per process
}
