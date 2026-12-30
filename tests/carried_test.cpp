// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The mod gives the program it carries to the loader of the console. Here the loader is this test.
#include "../apps/console/carried.hpp"
#include "test.hpp"
#include <vector>

using namespace std::chrono_literals;
using kbm::diag::CarriedProgram;
using State = CarriedProgram::State;

namespace {
struct Loader {
    int door = socket(AF_INET, SOCK_STREAM, 0), guest = -1;
    std::uint16_t port = 0;
    std::vector<std::byte> program = std::vector<std::byte>(700'000);
    std::vector<std::byte> got;
    std::vector<std::string> lines;
    bool eof = false;
    kbm::Time t{1s};
    explicit Loader(bool opens = true) {
        for (std::size_t i = 0; i < program.size(); ++i) program[i] = static_cast<std::byte>(i * 31 >> 3);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        CHECK(bind(door, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0);
        socklen_t size = sizeof a;
        CHECK(getsockname(door, reinterpret_cast<sockaddr*>(&a), &size) == 0);
        port = ntohs(a.sin_port);
        if (opens) {
            CHECK(listen(door, 4) == 0);
            fcntl(door, F_SETFL, O_NONBLOCK);
        } else hang_up(door);
    }
    ~Loader() { hang_up(guest); hang_up(door); }
    static void hang_up(int& s) { if (s >= 0) close(s); s = -1; }
    void step(CarriedProgram& c, kbm::Time by = 1ms) {
        c.step(t += by, [&](const std::string& l) { lines.push_back(l); });
        if (guest < 0 && door >= 0 && (guest = accept(door, nullptr, nullptr)) >= 0) { fcntl(guest, F_SETFL, O_NONBLOCK); got.clear(); eof = false; }
        std::byte data[65536];
        for (ssize_t n; guest >= 0 && !eof && (n = recv(guest, data, sizeof data, 0)) >= 0;) {
            if (!n) eof = true;
            got.insert(got.end(), data, data + n);
        }
    }
    void until(CarriedProgram& c, State s) { for (int i = 0; i < 2000 && c.state() != s; ++i) { step(c); usleep(20); } CHECK(c.state() == s); }
    void whole(CarriedProgram& c) { for (int i = 0; i < 2000 && got.size() < program.size(); ++i) { step(c); usleep(20); } CHECK(got == program); }
    void say(const std::string& s) { CHECK(send(guest, s.data(), s.size(), 0) == static_cast<ssize_t>(s.size())); }
};
}  // namespace

TEST(carried_program_reaches_the_loader_whole_and_its_lines_come_back) {
    Loader l;
    CarriedProgram c(l.program, l.port);
    l.step(c);
    CHECK(c.state() == State::Idle && l.guest < 0);  // nothing before start()
    c.start(l.t);
    l.until(c, State::Running);
    l.whole(c);
    l.say("loader: hello\n{\"prompts\":1,\"type\":\"hel");
    l.step(c);
    CHECK(l.lines.empty());
    l.say("lo\"}\n{\"prompts\":1,\"type\":\"end\",\"back\":true}\n");
    l.step(c); usleep(1000); l.step(c);
    CHECK(l.lines.size() == 2 && l.lines[0] == "{\"prompts\":1,\"type\":\"hello\"}\n");
    l.step(c, 60s);
    CHECK(c.state() == State::Running && !l.eof);  // it spoke: the line stays open for as long as it runs
    Loader::hang_up(l.guest);
    l.until(c, State::Ended);
    c.start(l.t);
    CHECK(c.state() == State::Ended);  // once
}
TEST(carried_program_never_waits_and_says_when_there_is_no_loader) {
    Loader l(false);
    CarriedProgram c(l.program, l.port);
    c.start(l.t);
    for (int i = 0; i < 100 && c.state() != State::Failed; ++i) { l.step(c); usleep(100); }
    CHECK(c.state() == State::Failed && c.error() == ECONNREFUSED);
}
TEST(carried_program_ends_the_sending_for_an_older_loader_and_gives_up_on_a_silent_one) {
    Loader l;
    CarriedProgram c(l.program, l.port);
    c.start(l.t);
    l.until(c, State::Running);
    l.whole(c);
    CHECK(!l.eof);
    l.step(c, 2s); usleep(1000); l.step(c);
    CHECK(l.eof && c.state() == State::Running);
    l.step(c, 14s);
    CHECK(c.state() == State::Failed && c.error() == ETIMEDOUT);
}
TEST(carried_program_tries_again_when_the_game_was_not_ready_and_not_otherwise) {
    for (const auto& [why, again] : {std::pair{"no_game", true}, {"not_playing", true}, {"in_use", false}, {"other_version", false}}) {
        Loader l;
        CarriedProgram c(l.program, l.port);
        c.start(l.t);
        l.until(c, State::Running);
        l.whole(c);
        l.say(std::string("{\"prompts\":1,\"type\":\"refused\",\"why\":\"") + why + "\"}\n");
        Loader::hang_up(l.guest);
        l.until(c, again ? State::Pausing : State::Failed);
        l.step(c, 9s);
        CHECK(c.state() == (again ? State::Pausing : State::Failed));
        if (!again) continue;
        l.step(c, 2s);
        l.until(c, State::Running);
        l.whole(c);
        CHECK(l.lines.size() == 1);
    }
}
TEST(carried_program_that_goes_on_without_the_pictures_has_not_failed) {
    Loader l;
    CarriedProgram c(l.program, l.port);
    c.start(l.t);
    l.until(c, State::Running);
    l.whole(c);
    l.say("{\"prompts\":1,\"type\":\"refused\",\"why\":\"no_room\"}\n{\"prompts\":1,\"type\":\"tab_only\"}\n");
    for (int i = 0; i < 100; ++i) { l.step(c); usleep(100); }
    CHECK(c.state() == State::Running && l.lines.size() == 2);
    Loader::hang_up(l.guest);
    l.until(c, State::Ended);
}
TEST(carried_program_that_is_cut_off_has_failed) {
    Loader l;
    CarriedProgram c(l.program, l.port);
    c.start(l.t);
    l.until(c, State::Running);
    l.whole(c);
    l.say("{\"prompts\":1,\"type\":\"hello\"}\n");
    Loader::hang_up(l.guest);
    l.until(c, State::Failed);
}
