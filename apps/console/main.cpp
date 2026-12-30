// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The diagnostic as a program for the console. KBM_DIAG_WATCH: 0 lists, 1 takes and shows.
// docs/DIAGNOSTIC.md
#include "diagnostic.hpp"
#include "only_one.hpp"
#include "output.hpp"
#include "ugen.hpp"
#include <sys/utsname.h>

int main() {
    kbm::diag::catch_signals();
    kbm::diag::Options options;
    options.watch = KBM_DIAG_WATCH;
    options.version = KBM_VERSION;
    if (utsname u{}; uname(&u) == 0) options.system = std::string(u.sysname) + " " + u.release;
    const auto refuse = [](const char* where, const char* text) {
        kbm::diag::write_line("{\"diag\":1,\"type\":\"error\",\"time_us\":" + std::to_string(kbm::diag::now().count()) + ",\"where\":\"" + where +
                              "\",\"errno\":" + std::to_string(errno) + ",\"text\":\"" + text + "\"}\n");
        return 1;
    };
    if (!kbm::diag::bound_output() && options.watch) return refuse("output", "writing could block, so nothing is taken");
    if (options.watch && !kbm::diag::only_one()) return refuse("already_running", "another program of ours is running");
    kbm::diag::UgenBus bus;
    kbm::diag::Diagnostic diagnostic(bus, options, kbm::diag::write_line, kbm::diag::wait);
    kbm::diag::run(diagnostic);
}
