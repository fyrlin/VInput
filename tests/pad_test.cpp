// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The virtual controller and its test program against a simulated system.
#include "../src/json.hpp"
#include "outbox.hpp"
#include "pad_guard.hpp"
#include "pad_test.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include "test.hpp"
#include <sys/wait.h>
#include <unistd.h>

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;
using kbm::console::HidPad;
using kbm::console::HidReport;
using Hid = kbm::console::SimulatedHid;

namespace {
struct Rig {
    SimulatedBus bus;
    HidPad pad{Hid::call, Hid::clock};
    std::vector<Json> lines;
    std::unique_ptr<PadTest> test;
    bool reader_there = true, live_fits = true;
    std::string from_pc;
    Rig() { Hid::reset(); Hid::now = 1s; }
    void start(PadTestOptions::Mode mode, Time limit = 20s, Config config = default_config()) {
        PadTestOptions o;
        o.mode = mode; o.limit = limit; o.config = std::move(config);
        o.live = [this](const std::string& l) {
            const auto j = parse_json(l);
            CHECK(j && l.back() == '\n');
            if (live_fits) lines.push_back(*j);
            return live_fits;
        };
        o.read = [this] { return std::exchange(from_pc, {}); };
        test = std::make_unique<PadTest>(pad, bus, o, [this](const std::string& l) {
            const auto j = parse_json(l);
            CHECK(j && l.back() == '\n');
            lines.push_back(*j);
            return reader_there;
        }, [this](Time t) { return run_clock(t); });
        test->start(Hid::now);
    }
    Time run_clock(Time t) {  // while the program waits, the timer goes on
        for (const auto end = Hid::now + t; Hid::now < end;) { Hid::now += 50ms; pad.watch(); }
        return Hid::now;
    }
    bool run(Time t) {
        for (const auto end = Hid::now + t; Hid::now < end;) if (!test->step(Hid::now += 1ms)) return false;
        return true;
    }
    const Json* last(std::string_view type) const {
        for (auto l = lines.rbegin(); l != lines.rend(); ++l) if (l->find("type")->text == type) return &*l;
        return nullptr;
    }
    std::string ended() const { return last("pad_end") ? last("pad_end")->find("reason")->text : ""; }
    SimulatedDevice& keyboard() { return bus.devices["/dev/ugen0.3"]; }
    void press(std::uint8_t usage) { keyboard().waiting[0x81].push_back({0, 0, usage, 0, 0, 0, 0, 0}); run(50ms); }
};
}  // namespace

TEST(hid_report_has_the_systems_layout) {
    PadState s;
    CHECK(Hid::is_neutral(console::hid_report(s)));
    s.buttons.set(index(PadOutput::Cross)); s.buttons.set(index(PadOutput::Left)); s.buttons.set(index(PadOutput::R2));
    s.left = {1, 1}; s.right = {-1, -1}; s.r2 = 0.001;
    const auto r = console::hid_report(s);
    CHECK(r.buttons == (0x4000u | 0x80u | 0x200u));
    CHECK(r.left_x == 255 && r.left_y == 0 && r.right_x == 0 && r.right_y == 255 && r.r2 == 1 && r.l2 == 0 && r.active == 1);
    // The table's order against the names in mkb-global's pad.h, kept in third_party.
    constexpr std::pair<PadOutput, std::uint32_t> bits[] = {
        {PadOutput::Circle, 0x2000}, {PadOutput::Square, 0x8000}, {PadOutput::Triangle, 0x1000}, {PadOutput::L1, 0x400}, {PadOutput::R1, 0x800},
        {PadOutput::L2, 0x100}, {PadOutput::L3, 2}, {PadOutput::R3, 4}, {PadOutput::Up, 0x10}, {PadOutput::Down, 0x40}, {PadOutput::Right, 0x20},
        {PadOutput::Options, 8}, {PadOutput::Create, 0x200000}, {PadOutput::Touchpad, 0x100000}};
    for (const auto& [button, bit] : bits) {
        PadState one;
        one.buttons.set(index(button));
        CHECK(console::hid_report(one).buttons == bit);
    }
}
TEST(hid_pad_goes_neutral_when_its_program_hangs_and_is_removed_later) {
    Hid::reset();
    HidPad pad(Hid::call, Hid::clock);
    CHECK(pad.add(1) && Hid::user == 1);
    PadState s;
    s.buttons.set(index(PadOutput::Cross));
    CHECK(pad.send(s, Hid::now) && !Hid::neutral());
    Hid::now += 60ms; pad.watch();
    CHECK(!Hid::neutral());
    Hid::now += 60ms; pad.watch();
    CHECK(Hid::neutral() && Hid::handle >= 0);
    CHECK(!pad.send(s, Hid::now) && Hid::neutral());  // nothing goes on by itself
    CHECK(pad.send(s, Hid::now) && !Hid::neutral());  // it recovers
    Hid::now += 3s; pad.watch();
    CHECK(Hid::handle < 0 && Hid::removed_neutral && !pad.present() && !pad.send(s, Hid::now));
}
TEST(hid_pad_reports_what_the_system_refuses) {
    Hid::reset();
    HidPad pad(Hid::call, Hid::clock);
    Hid::refuse_add = EPERM;
    CHECK(!pad.add(1) && !pad.present() && pad.counters().last_error == EPERM);
    Hid::refuse_add = 0;
    CHECK(pad.add(1));
    Hid::interrupted = 2;
    CHECK(pad.send({}, Hid::now));
    Hid::refuse_insert = EIO;
    CHECK(!pad.send({}, Hid::now) && pad.counters().failed == 1);
    // Frames that do not arrive must not keep the one before alive.
    Hid::refuse_insert = 0;
    PadState s;
    s.buttons.set(index(PadOutput::Cross));
    CHECK(pad.send(s, Hid::now) && !Hid::neutral());
    for (int i = 0; i < 13; ++i) {
        Hid::now += 8ms;
        Hid::refuse_insert = EIO;
        CHECK(!pad.send(s, Hid::now));
        Hid::refuse_insert = 0;
        pad.watch();
    }
    CHECK(Hid::neutral());
    Hid::refuse_remove = EBUSY;
    CHECK(!pad.remove() && pad.present());
    Hid::refuse_remove = 0;
    CHECK(pad.remove() && Hid::handle < 0);
}
TEST(a_crash_or_a_hang_removes_the_virtual_controller) {
    for (const bool hang : {false, true}) {
        int back[2];
        CHECK(pipe(back) == 0);
        const auto child = fork();
        if (child == 0) {
            static int out;
            out = back[1];
            Hid::reset();
            static HidPad pad([](unsigned long request, void* argument) {
                const int r = Hid::call(request, argument);
                const char c = request == console::hid_remove && r == 0 && Hid::removed_neutral ? 'r' : 'x';
                if (c == 'r' && write(out, &c, 1) != 1) _exit(9);
                return r;
            }, [] { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return Time(t.tv_sec * 1'000'000 + t.tv_nsec / 1000); });
            if (!console::guard(pad) || !pad.add(1)) _exit(8);
            PadState s;
            s.buttons.set(index(PadOutput::R2));
            pad.send(s, {});
            if (!hang) std::raise(SIGSEGV);
            for (;;) { if (Hid::handle < 0) _exit(0); pause(); }
        }
        close(back[1]);
        char c = 0;
        CHECK(read(back[0], &c, 1) == 1 && c == 'r');
        close(back[0]);
        int state = 0;
        CHECK(waitpid(child, &state, 0) == child);
        CHECK(hang ? WIFEXITED(state) && WEXITSTATUS(state) == 0 : WIFSIGNALED(state) || WEXITSTATUS(state) != 0);
    }
}
TEST(pad_steps_press_only_directions_and_clean_up) {
    Rig r;
    r.start(PadTestOptions::Mode::Steps);
    std::uint32_t buttons = 0;
    int most = 0, least = 255;
    for (int i = 0; i < 20'000 && r.run(1ms); ++i) {
        buttons |= Hid::report.buttons;
        most = std::max<int>(most, Hid::report.left_x); least = std::min<int>(least, Hid::report.left_x);
        CHECK(Hid::report.left_y == 128 && Hid::report.right_x == 128 && Hid::report.right_y == 128 && !Hid::report.l2 && !Hid::report.r2);
    }
    CHECK(buttons == (0x20u | 0x80u) && most == 255 && least == 0);
    CHECK(r.ended() == "done" && Hid::added == 1 && Hid::removed == 1 && Hid::removed_neutral && Hid::handle < 0);
    CHECK(r.bus.devices.empty() && r.last("pad_removed")->find("ok")->boolean);
}
TEST(pad_keys_drive_the_controller_and_end_with_escape) {
    Rig r;
    r.keyboard() = simulated_keyboard();
    r.start(PadTestOptions::Mode::Keys);
    r.run(200ms);
    CHECK(Hid::handle >= 0 && Hid::neutral());
    r.press(0x4f);  // Right, in menus
    CHECK(Hid::report.buttons == 0x20u);
    r.press(0);
    CHECK(Hid::neutral());
    r.press(0x3b); r.press(0);  // F2: on foot
    r.press(0x1a);  // W
    CHECK(Hid::report.left_y == 0 && Hid::report.buttons == 0);
    r.press(0); r.press(0x3c); r.press(0);  // F3: in a car
    r.press(0x1a);
    CHECK(Hid::report.r2 > 0 && (Hid::report.buttons & 0x200u) && Hid::report.left_y == 128);
    r.press(0); r.press(0x29);
    CHECK(!r.run(3s));
    CHECK(Hid::handle < 0 && Hid::removed == 1 && Hid::removed_neutral && r.keyboard().given_back == 1);
    CHECK(r.ended() == "usb_ended" && r.last("end")->find("reason")->text == "escape");
    for (const auto& l : r.lines) CHECK(l.find("type")->text != "input");  // no typed keys in the log
}
TEST(pad_keys_let_go_when_the_keyboard_is_unplugged) {
    Rig r;
    r.keyboard() = simulated_keyboard();
    r.start(PadTestOptions::Mode::Keys);
    r.run(100ms);
    r.press(0x3b); r.press(0); r.press(0x1a);
    CHECK(!Hid::neutral());
    r.keyboard().plugged = false;
    r.run(30ms);
    CHECK(Hid::neutral() && Hid::handle >= 0);
}
TEST(pad_test_ends_cleanly_whatever_goes_wrong) {
    using Mode = PadTestOptions::Mode;
    for (const auto mode : {Mode::Steps, Mode::Keys}) {
        { Rig r; Hid::refuse_add = EPERM; r.start(mode); CHECK(!r.run(10ms) && r.ended() == "not_added" && Hid::added == 0); }
        { Rig r; r.start(mode); r.run(1s); Hid::refuse_insert = EIO; CHECK(!r.run(1s) && r.ended() == "send_failed" && Hid::handle < 0); }
        { Rig r; r.start(mode); r.run(1s); r.reader_there = false; CHECK(!r.run(3s) && Hid::handle < 0); }
        { Rig r; r.start(mode); r.run(1s); r.test->stop("signal", Hid::now); CHECK(!r.run(1ms) && Hid::handle < 0 && r.ended() == "signal"); }
        { Rig r; r.start(mode); r.run(1s); r.run_clock(4s); CHECK(Hid::handle < 0 && !r.run(10ms) && r.ended() == "removed_by_guard"); }
    }
    Rig r;
    r.start(Mode::Keys, 2s);
    CHECK(!r.run(3s) && r.last("end")->find("reason")->text == "time" && Hid::handle < 0);
}

// ---- For playing ----------------------------------------------------------------

namespace {
std::string config_command(int id, const std::string& config) {
    std::string out = R"({"play":1,"id":)" + std::to_string(id) + R"(,"op":"config","text":")";
    for (const char c : config) out += c == '\n' ? "\\n" : c == '"' ? "\\\"" : std::string(1, c);
    return out + "\"}\n";
}
Config moved_forward_to_up() {
    return rebind(default_config(), Context::Gameplay, Action::MoveForward, 0, Binding{Key::Up}).config;
}
}  // namespace
TEST(playing_takes_settings_from_the_pc_and_refuses_bad_ones) {
    Rig r;
    r.keyboard() = simulated_keyboard();
    r.start(PadTestOptions::Mode::Play, 60s);
    r.run(50ms);
    r.press(0x3b); r.press(0);
    r.press(0x1a);
    CHECK(Hid::report.left_y == 0);
    // Applied while W is held: W means nothing any more, and nothing stays pressed.
    r.from_pc = config_command(5, serialize_config(moved_forward_to_up()));
    r.run(60ms);
    CHECK(r.last("pad_config")->find("ok")->boolean && r.last("pad_config")->find("id")->number == 5 && Hid::neutral());
    r.press(0); r.press(0x52);
    CHECK(Hid::report.left_y == 0);
    for (const auto& bad : {std::string("version = 9\n"), std::string(""), std::string("version = 2\n[mouse]\nsensitivity = 0\n")}) {
        r.from_pc = config_command(6, bad);
        r.run(60ms);
        CHECK(!r.last("pad_config")->find("ok")->boolean && !r.last("pad_config")->find("text")->text.empty());
        CHECK(Hid::report.left_y == 0);  // still the settings from before
    }
    const auto count = r.lines.size();
    r.live_fits = false;
    for (const auto& junk : {std::string("\n\n{}\n[]\nnull\n"), std::string("\0\xff\x01\n", 4), std::string(R"({"play":2,"id":1,"op":"stop"})") + "\n",
                             std::string(R"({"play":1,"op":"stop"})") + "\n", std::string(R"({"play":1,"id":-1,"op":"stop"})") + "\n",
                             std::string(300'000, 'x') + R"({"play":1,"id":1,"op":"stop"})" + "\n"}) {
        r.from_pc = junk;
        CHECK(r.run(50ms) && Hid::report.left_y == 0);
    }
    for (auto i = count; i < r.lines.size(); ++i) CHECK(r.lines[i].find("type")->text != "pad_config");
    r.from_pc = R"({"play":1,"id":7,"op":)";
    CHECK(r.run(20ms));
    r.from_pc = "\"stop\"}\n";
    CHECK(!r.run(20ms) && r.ended() == "pc" && Hid::handle < 0 && Hid::removed_neutral && r.keyboard().given_back == 1);
}
TEST(playing_ends_at_once_with_f10_in_every_context) {
    for (const auto context : std::initializer_list<std::uint8_t>{0x3a, 0x3b, 0x3c}) {
        Rig r;
        r.keyboard() = simulated_keyboard();
        r.start(PadTestOptions::Mode::Play, 60s);
        r.run(50ms);
        r.press(context); r.press(0); r.press(0x1a);
        CHECK(!Hid::neutral());
        r.keyboard().waiting[0x81].push_back({0, 0, 0x1a, 0x43, 0, 0, 0, 0});
        CHECK(!r.run(5ms) && Hid::handle < 0 && Hid::removed_neutral && r.ended() == "f10");
    }
}
TEST(rejecting_the_first_neutral_never_shows_a_fictitious_release) {
    using Mode = PadTestOptions::Mode;
    for (const auto mode : {Mode::Keys, Mode::Play}) {
        Rig r;
        r.keyboard() = simulated_keyboard();
        Hid::refuse_insert = EIO;
        r.start(mode);
        const auto* failed = r.last("pad");
        CHECK(failed && failed->find("confirmed") && failed->find("confirmed")->is(Json::Type::Boolean));
        CHECK(!failed->find("confirmed")->boolean && failed->find("confirmed_time_us")->is(Json::Type::Null));
        CHECK(!failed->find("context") && !failed->find("buttons") && !failed->find("r2"));
        Hid::refuse_insert = 0;
        CHECK(r.run(8ms) && Hid::neutral());
        const auto* accepted = r.last("pad");
        CHECK(accepted && accepted->find("confirmed")->boolean && accepted->find("confirmed_time_us")->number == 1'008'000);
        CHECK(accepted->find("context")->text == "menu" && accepted->find("r2")->number == 0);
    }
}
TEST(rejected_mode_change_preserves_the_last_accepted_frame_between_live_samples) {
    Rig r;
    r.keyboard() = simulated_keyboard();
    r.start(PadTestOptions::Mode::Play);
    r.run(80ms);
    r.press(0x3c); r.press(0); r.press(0x1a);  // F3, then W
    CHECK(Hid::report.r2 == 255);
    Hid::refuse_insert = EIO;
    r.keyboard().waiting[0x81].push_back({0, 0, 0x1a, 0x3b, 0, 0, 0, 0});  // W + F2
    CHECK(r.run(2ms) && Hid::report.r2 == 255);
    CHECK(r.last("pad_context")->find("context")->text == "gameplay");
    for (const auto* record : {r.last("pad"), r.last("pad_live")}) {
        CHECK(record && record->find("confirmed") && !record->find("confirmed")->boolean);
        CHECK(record->find("time_us")->number == 1'232'000 && record->find("confirmed_time_us")->number == 1'224'000);
        CHECK(record->find("context")->text == "vehicle" && record->find("r2")->number == 255);
        CHECK(!record->find("keys") && !record->find("actions"));
    }
    Hid::refuse_insert = 0;
    CHECK(r.run(8ms) && Hid::neutral());
    const auto* recovered = r.last("pad");  // Don't wait 100 ms to publish recovery.
    CHECK(recovered && recovered->find("confirmed")->boolean && recovered->find("confirmed_time_us")->number == 1'240'000);
    CHECK(recovered->find("context")->text == "gameplay" && recovered->find("r2")->number == 0);
}
TEST(playing_shows_its_state_and_counts_what_it_leaves_out) {
    Rig r;
    r.keyboard() = simulated_keyboard();
    r.start(PadTestOptions::Mode::Play, 60s);
    CHECK(r.last("pad_hello")->find("mode")->text == "play" && r.last("pad_hello")->find("seconds")->number == 60);
    r.run(50ms); r.press(0x3b); r.press(0); r.press(0x1a); r.run(60ms);
    const auto* live = r.last("pad_live");
    CHECK(live->find("context")->text == "gameplay" && live->find("keys")->items.at(0).text == "W");
    CHECK(live->find("actions")->items.at(0).text == "move_forward" && live->find("left")->items.at(1).number == 0);
    r.live_fits = false; r.run(500ms); r.live_fits = true; r.run(60ms);
    const auto dropped = r.last("pad_live")->find("dropped")->number;
    CHECK(dropped >= 9 && dropped <= 11);
}
TEST(live_state_never_shows_another_context_than_the_one_chosen) {
    for (int delay = 0; delay < 60; ++delay) {
        Rig r;
        r.keyboard() = simulated_keyboard();
        r.start(PadTestOptions::Mode::Play, 60s);
        r.run(100ms + delay * 1ms);
        r.press(0x3b); r.run(120ms); r.press(0); r.press(0x3c); r.run(120ms);
        std::string chosen;
        for (const auto& l : r.lines) {
            if (l.find("type")->text == "pad_context") chosen = l.find("context")->text;
            if (l.find("type")->text == "pad_live") CHECK(l.find("context")->text == chosen);
        }
        CHECK(chosen == "vehicle");
    }
}
TEST(a_late_controller_frame_does_not_delay_the_next_ones) {
    Rig r;
    r.start(PadTestOptions::Mode::Play, 60s);
    const auto before = Hid::inserted;
    for (const auto end = Hid::now + 10s; Hid::now < end;) CHECK(r.test->step(Hid::now += 1100us));
    CHECK(std::abs(Hid::inserted - before - 1250) <= 2);
}
TEST(outbox_never_waits_and_notices_when_nobody_reads) {
    Hid::reset();
    std::string arrived;
    std::size_t room = 10;
    int error = EAGAIN;
    Outbox out([&](const char* d, std::size_t n) -> ssize_t {
        n = std::min(n, room);
        if (!n) { errno = error; return -1; }
        arrived.append(d, n); room -= n;
        return static_cast<ssize_t>(n);
    }, Hid::clock);
    CHECK(out.write("0123456789abc\n") && arrived == "0123456789" && !out.empty());
    while (out.live(std::string(100, 'l'))) {}
    CHECK(!out.closed() && out.write("important\n"));
    room = 1'000'000;
    CHECK(out.flush() && out.empty() && arrived.starts_with("0123456789abc\n") && arrived.ends_with("important\n"));
    room = 0;
    CHECK(out.write("x"));
    Hid::now += 4900ms; CHECK(out.flush());
    Hid::now += 200ms; CHECK(!out.flush() && !out.write("y"));
}
TEST(outbox_makes_few_attempts_and_gives_up_on_endless_interruptions) {
    Hid::reset();
    int calls = 0;
    bool interrupt = false;
    Outbox out([&](const char*, std::size_t) -> ssize_t {
        ++calls;
        if (interrupt) { errno = EINTR; return -1; }
        return 1;
    }, Hid::clock);
    CHECK(out.write(std::string(100, 'x')) && calls <= 4);
    interrupt = true;
    calls = 0;
    CHECK(out.flush() && calls <= 4);
    Hid::now += 5s;
    CHECK(!out.flush() && out.closed());
}
TEST(opposite_directions_on_the_pad_cancel_out) {
    Rig r;
    r.keyboard() = simulated_keyboard();
    r.start(PadTestOptions::Mode::Keys);
    r.run(50ms);
    r.press(0x4f);
    CHECK(Hid::report.buttons == 0x20u);
    r.keyboard().waiting[0x81].push_back({0, 0, 0x4f, 0x50, 0, 0, 0, 0}); r.run(50ms);
    CHECK(Hid::report.buttons == 0);
    r.press(0x50);
    CHECK(Hid::report.buttons == 0x80u);
}

// The guard runs in a signal handler, so it can come at any point of a send. After vito's probe.
namespace {
enum class At { Nowhere, StartClock, BeforeInsert, Retry, AfterInsert, EndClock, Failure };
At guard_at = At::Nowhere;
int guard_clocks = 0;
Time guard_gap{0};
HidPad* guarded = nullptr;
void guard_comes() {
    guard_at = At::Nowhere;
    Hid::now += guard_gap;
    guarded->watch();
}
Time interrupted_clock() {
    const auto at = Hid::now;
    if ((guard_at == At::StartClock || guard_at == At::EndClock) && --guard_clocks == 0) guard_comes();
    return at;
}
int interrupted_call(unsigned long request, void* argument) {
    const auto at = request == console::hid_insert ? guard_at : At::Nowhere;
    if (at == At::BeforeInsert || at == At::Retry || at == At::Failure) guard_comes();
    if (at == At::Retry) return Hid::fail(EINTR);
    if (at == At::Failure) return Hid::fail(EIO);
    const int result = Hid::call(request, argument);
    if (at == At::AfterInsert) guard_comes();
    return result;
}
}  // namespace
TEST(hid_pad_stays_neutral_wherever_the_guard_interrupts_a_send) {
    for (const int refused : {0, EBUSY})  // whether it can be removed after 3 seconds
    for (const auto gap : {100ms, 250ms, 3000ms})
        for (const auto at : {At::StartClock, At::BeforeInsert, At::Retry, At::AfterInsert, At::EndClock, At::Failure}) {
            Hid::reset();
            Hid::now = 1s;
            Hid::refuse_remove = refused;
            HidPad pad(interrupted_call, interrupted_clock);
            guarded = &pad;
            CHECK(pad.add(1));
            PadState shot;
            shot.r2 = 1;
            shot.buttons.set(index(PadOutput::R2));
            CHECK(pad.send(shot, Hid::now) && Hid::report.r2 == 255);
            Hid::now += 8ms;
            guard_at = at;
            guard_gap = gap;
            guard_clocks = at == At::EndClock ? 2 : 1;
            const bool sent = pad.send(shot, Hid::now);
            CHECK(guard_at == At::Nowhere && Hid::neutral());
            CHECK(!sent && !pad.overtaken());  // known at once, so nobody shows the shot as sent
            Hid::refuse_remove = 0;
        }
}
