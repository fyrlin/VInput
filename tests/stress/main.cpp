// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scenarios.hpp"
#include <algorithm>
#include <charconv>
#include <iostream>
#include <iterator>
#include <utility>

namespace stress {
namespace {
template<class T> bool number(std::string_view s, T& out) {
    const auto end = s.data() + s.size();
    const auto result = std::from_chars(s.data(), end, out);
    return result.ec == std::errc{} && result.ptr == end;
}

int usage() {
    std::cerr << "kbm_stress [--quick] [--suite buttons|devices|mixed|rate|shared|limits] "
                 "[--seed UINT32] [--runs N] [--steps N]\n";
    return 2;
}

// Remove contiguous chunks, down to individual events. Recompute the oracle on every replay.
Trace shrink(const Suite& suite, Trace trace, Failure& error) {
    trace.resize(error.step + 1);
    int attempts = 0;
    for (auto width = trace.size() / 2; width; width /= 2) {
        for (std::size_t first = 0; first + width <= trace.size();) {
            if (++attempts > 512) return trace;
            Trace candidate;
            candidate.reserve(trace.size() - width);
            std::copy_n(trace.begin(), first, std::back_inserter(candidate));
            std::copy(trace.begin() + static_cast<std::ptrdiff_t>(first + width), trace.end(), std::back_inserter(candidate));
            try {
                suite.run(candidate);
            } catch (const Failure& f) {
                if (f.what == error.what) {
                    candidate.resize(f.step + 1);
                    trace = std::move(candidate);
                    error = f;
                    continue;
                }
            }
            first += width;
        }
    }
    return trace;
}
}  // namespace
}  // namespace stress

int main(int argc, char** argv) {
    using namespace stress;
    std::uint32_t seed = 960;
    int runs = 3, steps = 400;
    std::string_view select;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--quick") continue;  // the default
        if (++i == argc) return usage();
        const std::string_view arg = argv[i];
        if (option == "--suite") select = arg;
        else if (option == "--seed" && number(arg, seed)) continue;
        else if (option == "--runs" && number(arg, runs) && runs > 0) continue;
        else if (option == "--steps" && number(arg, steps) && steps > 0 && steps <= 1'000'000) continue;
        else return usage();
    }
    bool ran = false;
    for (const auto& suite : suites) {
        if (!select.empty() && select != suite.name) continue;
        ran = true;
        for (int run = 0; run < runs; ++run) {
            const auto current = seed + static_cast<std::uint32_t>(run);
            std::mt19937 random(current);
            auto trace = suite.generate(random, steps);
            try {
                suite.run(trace);
            } catch (Failure& f) {
                std::cerr << "FAIL " << f.what << " at event " << f.step << "\n"
                          << argv[0] << " --suite " << suite.name << " --seed " << current
                          << " --runs 1 --steps " << steps << '\n';
                const auto reduced = shrink(suite, std::move(trace), f);
                for (auto e : reduced) std::cerr << "  " << describe(e) << '\n';
                std::cerr << f.what << " " << f.detail << '\n';
                return 1;
            }
        }
        std::cout << suite.name << " OK, first seed " << seed << ", " << runs << " runs x " << steps << " steps\n";
    }
    return ran ? 0 : usage();
}
