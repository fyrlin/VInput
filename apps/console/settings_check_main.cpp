// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Tries on the console how the mod keeps its settings, with the same code, in a new folder of its own: /data/kbm-check-NUMBER.
// Touches no controller, USB device, game or other program. Ends by itself after 20 seconds at the latest.
// Each step says when it begins, so the last line shows where it stopped. docs/PLAY.md
#include "settings_file.hpp"
#include "kbm/config.hpp"
#include <algorithm>
#include <csignal>
#include <ctime>
#include <fcntl.h>
#include <sys/time.h>
#include <unistd.h>

namespace {
using kbm::Time;
constexpr Time limit = std::chrono::seconds(20);
volatile std::sig_atomic_t step = 0;
Time begun{0};  // set before the timer
Time now() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return std::chrono::duration_cast<Time>(std::chrono::seconds(t.tv_sec) + std::chrono::nanoseconds(t.tv_nsec));
}
void out(const std::string& line) {
    for (std::size_t at = 0; at < line.size();) {
        const auto n = ::write(STDOUT_FILENO, line.data() + at, line.size() - at);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        at += static_cast<std::size_t>(n);
    }
}
std::string json_text(std::string_view v) {
    std::string text = "\"";
    for (const char c : v) text += c == '"' || c == '\\' || c < 0x20 || c > 0x7e ? '?' : c;
    return text + '"';
}
// Only what a signal handler may do.
void last_words(const char* what, int code) {
    char line[] = "{\"settings_check\":1,\"type\":\"stopped\",\"step\":0,\"why\":\"";
    for (char* c = line; *c; ++c) if (*c == '0') *c = static_cast<char>('0' + step);
    if (fcntl(STDOUT_FILENO, F_SETFL, O_NONBLOCK) != 0) _exit(code);  // ending matters more than telling
    std::size_t size = 0;
    while (what[size]) ++size;
    (void)!::write(STDOUT_FILENO, line, sizeof line - 1);
    (void)!::write(STDOUT_FILENO, what, size);
    (void)!::write(STDOUT_FILENO, "\"}\n", 3);
    _exit(code);
}
template <class Work> bool check(const char* name, Work work) {
    step = step + 1;
    const auto number = std::to_string(static_cast<int>(step));
    out("{\"settings_check\":1,\"type\":\"begin\",\"step\":" + number + ",\"name\":" + json_text(name) + "}\n");
    const auto start = now();
    std::string note;
    bool ok = false;
    try {
        ok = work(note);
    } catch (const std::exception& e) {
        note = e.what();
    }
    out("{\"settings_check\":1,\"type\":\"result\",\"step\":" + number + ",\"name\":" + json_text(name) + ",\"ok\":" + (ok ? "true" : "false") +
        ",\"us\":" + std::to_string((now() - start).count()) + ",\"note\":" + json_text(note) + "}\n");
    return ok;
}
std::string reason() { return std::generic_category().message(errno); }
}  // namespace

int main() {
    // The same timer as the mod has, every 20 ms.
    struct sigaction a{};
    a.sa_flags = SA_RESTART;
    a.sa_handler = [](int) { if (now() - begun >= limit) last_words("no answer for too long", 3); };
    if (sigaction(SIGALRM, &a, nullptr) != 0) return 2;
    sigset_t alarm;
    sigemptyset(&alarm);
    sigaddset(&alarm, SIGALRM);
    if (sigprocmask(SIG_UNBLOCK, &alarm, nullptr) != 0) return 2;  // whoever started this may have blocked it
    a.sa_handler = [](int s) { last_words(s == SIGSEGV ? "SIGSEGV" : s == SIGBUS ? "SIGBUS" : "another signal", 4); };
    for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGSYS}) sigaction(s, &a, nullptr);
    a.sa_handler = SIG_IGN;
    sigaction(SIGPIPE, &a, nullptr);
    const itimerval every{{0, 20'000}, {0, 20'000}};
    begun = now();
    if (setitimer(ITIMER_REAL, &every, nullptr) != 0) return 2;  // nothing without a limit

    const std::string folder = "/data/kbm-check-" + std::to_string(begun.count()), file = folder + "/plain.txt", moved = folder + "/moved.txt", settings = folder + "/settings.cfg";
    out("{\"settings_check\":1,\"type\":\"hello\",\"version\":\"" KBM_VERSION "\"}\n");
    const bool made = check("make a new folder", [&](std::string& note) {
        const bool made = ::mkdir(folder.c_str(), 0700) == 0;
        if (!made) note = reason();
        return made;
    });
    bool ok = made && check("write a file without a thread", [&](std::string& note) {
        const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
        if (fd < 0) { note = "open: " + reason(); return false; }
        const bool wrote = ::write(fd, "test\n", 5) == 5, kept = ::fsync(fd) == 0;
        if (!wrote || !kept) note = "write: " + reason();
        ::close(fd);
        const bool renamed = std::rename(file.c_str(), moved.c_str()) == 0;
        if (!renamed) note = "rename: " + reason();
        return wrote && kept && renamed;
    });
    ok = check("how much room the system gives a thread", [&](std::string& note) {
        pthread_attr_t with;
        std::size_t size = 0;
        if (pthread_attr_init(&with) != 0) return false;
        const bool known = pthread_attr_getstacksize(&with, &size) == 0;
        pthread_attr_destroy(&with);
        note = std::to_string(size / 1024) + " KB";
        return known;
    }) && ok;
    ok = check("a thread that does nothing", [](std::string& note) {
        pthread_t thread;
        const int error = pthread_create(&thread, nullptr, [](void*) -> void* { return nullptr; }, nullptr);
        if (error) note = std::generic_category().message(error);
        return error == 0 && pthread_join(thread, nullptr) == 0;
    }) && ok;
    auto config = kbm::default_config();
    config.mouse.sensitivity = 2.5;
    config.mouse.ads_sensitivity = 0.4;
    config.edit(kbm::Context::Gameplay, kbm::Action::Interact) = {kbm::Key::T};
    ok = ok && check("save as the mod does", [&](std::string& note) {
        kbm::diag::SettingsFile kept(folder, std::chrono::milliseconds(100));
        auto before = kbm::default_config();
        kept.load(before);
        int saved = 0;
        Time longest{0};
        for (int i = 0; i < 5; ++i) {
            kept.save(config);
            // The mod's loop: a look every millisecond, and never a wait for the disk.
            for (auto start = now(), last = start; now() - start < std::chrono::milliseconds(400);) {
                if (const auto why = kept.result()) {
                    if (!why->empty()) { note = *why; return false; }
                    ++saved;
                }
                const auto t = now();
                longest = std::max(longest, t - last);
                last = t;
                usleep(1000);
            }
        }
        const auto last = kept.finish();
        if (last && last->empty()) ++saved;
        note = std::to_string(saved) + " of 5 saved, longest pause " + std::to_string(longest.count()) + " us";
        return saved == 5 && (!last || last->empty());
    });
    ok = ok && check("read it again", [&](std::string& note) {
        kbm::diag::SettingsFile kept(folder);
        auto again = kbm::default_config();
        note = kept.load(again);
        return note == "console" && again == config;
    });
    step = 7;
    if (made) {  // then everything in it is ours
        for (const auto& name : {file, moved, settings}) ::unlink(name.c_str());
        ::rmdir(folder.c_str());
    }
    out(std::string("{\"settings_check\":1,\"type\":\"end\",\"ok\":") + (ok ? "true" : "false") + "}\n");
    return ok ? 0 : 1;
}
