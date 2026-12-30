// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// End-to-end tests with a simulated clock, USB reports and the system side of the pad.
// The expected buttons are independent of candidate_layout and the live viewer.
#include "../src/json.hpp"
#include "outbox.hpp"
#include "pad_test.hpp"
#include "prompt_listener.hpp"
#include "kbm/gfx/key_shapes.hpp"
#include "kbm/hid.hpp"
#include "kbm/layouts.hpp"
#include "settings_file.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include "test.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;

namespace {
using Hid = console::SimulatedHid;
using Byte = std::uint8_t;
constexpr Byte f1 = 0x3a, f2 = 0x3b, f3 = 0x3c, f4 = 0x3d, f5 = 0x3e, f6 = 0x3f, f7 = 0x40, f10 = 0x43, esc = 0x29, tab = 0x2b, q = 0x14, w = 0x1a;
constexpr unsigned up = 0x10, right = 0x20, down = 0x40, left = 0x80, r2 = 0x200, l1 = 0x400, r1 = 0x800;
constexpr unsigned options = 8, cross = 0x4000, l2_button = 0x100;
enum class Activity { Drive, Shoot, Wheel, Radio };
constexpr std::array activities{Activity::Drive, Activity::Shoot, Activity::Wheel, Activity::Radio};
constexpr Time origin = 1s, frame = 8ms;
constexpr auto move_controls = R"({"play":1,"id":27,"op":"config","text":"version = 2\n[bindings.gameplay]\nfire = F8\ninventory = F7:hold\n[bindings.vehicle]\naccelerate = F8\nradio_menu = F7:hold\n"})" "\n";
constexpr auto bad_config = R"({"play":1,"id":28,"op":"config","text":"version = 2\n[mouse]\nsensitivity = 0\n"})" "\n";
constexpr auto stop_line = R"({"play":1,"id":29,"op":"stop"})" "\n";

const Json& field(const Json& obj, std::string_view key, Json::Type type) {
    const auto* v = obj.find(key);
    if (!v || !v->is(type)) fail_check(__FILE__, __LINE__, "missing or wrong type for " + std::string(key));
    return *v;
}
double number(const Json& obj, std::string_view key) { return field(obj, key, Json::Type::Number).number; }
const std::string& str(const Json& obj, std::string_view key) { return field(obj, key, Json::Type::String).text; }
bool has(const Json& obj, std::string_view key, std::string_view word) {
    const auto& values = field(obj, key, Json::Type::Array).items;
    return std::any_of(values.begin(), values.end(), [&](const Json& v) { return v.is(Json::Type::String) && v.text == word; });
}

struct Session {
    SimulatedBus bus;
    SimulatedDevice& keyboard = bus.devices["keyboard"];
    SimulatedDevice& mouse = bus.devices["mouse"];
    console::HidPad pad{Hid::call, Hid::clock};
    std::string input, output;
    std::size_t room = std::numeric_limits<std::size_t>::max();
    int blocked = EAGAIN, attempts = 0;
    Outbox out{[this](const char* data, std::size_t n) -> ssize_t {
        CHECK(++attempts < 100);  // catch an endless EINTR retry without hanging the suite
        if (!room) { errno = blocked; return -1; }
        n = std::min(n, room);
        output.append(data, n);
        room -= n;
        return static_cast<ssize_t>(n);
    }, Hid::clock};
    std::unique_ptr<PadTest> test;
    std::function<void()> during_live;

    explicit Session(Time limit = 600s, Config config = default_config(), FactSource* facts = nullptr, AimSink* aim = nullptr, bool measure = false, std::function<void()> finish = {}) {
        PadTestOptions opt;
        opt.limit = limit;
        opt.config = std::move(config);
        opt.facts = facts;
        opt.aim = aim;
        opt.measure = measure;
        opt.finish = std::move(finish);
        start(std::move(opt));
    }
    explicit Session(PadTestOptions opt) { start(std::move(opt)); }
    void start(PadTestOptions opt) {
        Hid::reset();
        Hid::now = origin;
        keyboard = simulated_keyboard();
        mouse = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
        opt.mode = PadTestOptions::Mode::Play;
        opt.facts_from = "simulated";
        opt.live = [&](const std::string& line) {
            const bool ok = out.live(line);
            if (during_live) during_live();
            return ok;
        };
        opt.read = [&] {
            auto part = input.substr(0, 4096);
            input.erase(0, part.size());
            return part;
        };
        test = std::make_unique<PadTest>(pad, bus, opt,
            [&](const std::string& line) { return out.write(line); },
            [&](Time dt) { return Hid::now += dt; });
        test->start(Hid::now);
        advance(64ms);
        CHECK(Hid::neutral() && Hid::handle >= 0);
        CHECK(keyboard.initialised && mouse.initialised);
    }
    bool step(Time dt = frame) {
        Hid::now += dt;
        attempts = 0;
        if (!out.flush()) test->stop("output_closed", Hid::now);
        return test->step(Hid::now);
    }
    void advance(Time duration, Time tick = frame) {
        const auto until = Hid::now + duration;
        while (Hid::now < until) CHECK(step(std::min(tick, until - Hid::now)));
    }
    void keys(Byte first = 0, Byte second = 0, Byte third = 0) {
        keyboard.waiting[0x81].push_back({0, 0, first, second, third, 0, 0, 0});
    }
    void pointer(Byte buttons = 0, Byte x = 0, Byte y = 0) {
        mouse.waiting[0x81].push_back({buttons, 0, 0, 0, x, 0, y, 0});
    }
    void choose(Byte context) {
        keys(context);
        advance(frame);
        keys();
        advance(frame);
    }
    static Byte held(Activity a) {
        switch (a) {
            case Activity::Drive: return w;
            case Activity::Shoot: return 0;
            case Activity::Wheel: return tab;
            case Activity::Radio: return q;
        }
        return 0;
    }
    static unsigned active_button(Activity a) {
        return a == Activity::Wheel ? l1 : a == Activity::Radio ? left : r2;
    }
    void engage(Activity a) {
        choose(a == Activity::Drive || a == Activity::Radio ? f3 : f2);
        if (a == Activity::Shoot) pointer(1);
        else keys(held(a));
        advance(320ms);
        CHECK(Hid::report.buttons == active_button(a));
        CHECK(Hid::report.r2 == (a == Activity::Drive || a == Activity::Shoot ? 255 : 0));
    }
    std::vector<Json> records(std::string_view type) const {
        std::vector<Json> result;
        std::string_view data(output);
        while (!data.empty()) {
            const auto nl = data.find('\n');
            CHECK(nl != data.npos);
            auto obj = parse_json(data.substr(0, nl));
            CHECK(obj && number(*obj, "diag") == 1);
            if (str(*obj, "type") == type) result.push_back(std::move(*obj));
            data.remove_prefix(nl + 1);
        }
        return result;
    }
    void cleaned() const {
        CHECK(Hid::handle < 0 && Hid::removed == 1 && Hid::removed_neutral);
        for (const auto* d : {&keyboard, &mouse}) {
            CHECK(d->given_back == 1 && !d->initialised && !d->open_files && !d->transfers_running_when_given_back);
            for (const auto& pair : d->drivers) CHECK(pair.second);
        }
    }
};
}  // namespace

TEST(play_held_keys_through_every_context_order) {
    std::array<Byte, 3> order{f1, f2, f3};
    do {
        Session s;
        s.choose(order.front());
        for (auto context : order) {
            if (context != order.front()) {
                s.keys(w, context);
                s.advance(frame);
                CHECK(Hid::neutral());
                s.keys(w);
                // Neither movement nor fire resumes after a manual switch.
                for (int i = 0; i < 10; ++i) {
                    s.advance(frame);
                    CHECK(Hid::neutral());
                }
                s.keys();
                s.pointer();
                s.advance(64ms);
                CHECK(Hid::neutral());
            }
            s.keys(w);
            s.pointer(1);
            s.advance(64ms);
            if (context == f1) CHECK(Hid::report.buttons == (up | cross));
            if (context == f2) CHECK(Hid::report.left_y == 0 && Hid::report.buttons == r2);
            if (context == f3) CHECK(Hid::report.r2 == 255 && Hid::report.buttons == (r2 | r1));
        }
        s.keys();
        s.pointer();
        s.advance(160ms);
        CHECK(Hid::neutral());
        s.test->stop("signal", Hid::now);
        s.cleaned();
    } while (std::next_permutation(order.begin(), order.end()));
}

TEST(play_unplug_and_replug_never_replay_a_held_control) {
    for (auto a : activities) {
        Session s;
        s.engage(a);
        auto& device = a == Activity::Shoot ? s.mouse : s.keyboard;
        device.plugged = false;
        s.advance(frame);
        CHECK(Hid::neutral() && Hid::handle >= 0);
        CHECK(device.initialised == 0 && device.open_files == 0);
        device.plugged = true;
        for (auto& pair : device.drivers) pair.second = true;
        for (int i = 0; i < 140; ++i) {
            s.advance(frame);
            CHECK(Hid::neutral());
        }
        CHECK(device.initialised && s.records("gone").size() == 1);
        // A real mouse moves before it clicks. A click in its very first report could be an old one.
        if (a == Activity::Shoot) s.pointer(0, 1);
        s.engage(a);
        s.test->stop("signal", Hid::now);
        s.cleaned();
    }
}

TEST(play_signal_and_silent_guard_release_active_inputs) {
    for (auto a : activities) {
        for (const bool hang : {false, true}) {
            Session s;
            s.engage(a);
            if (hang) {
                for (int i = 1; i <= 150; ++i) {
                    Hid::now += 20ms;
                    s.pad.watch();
                    if (i >= 5) CHECK(Hid::neutral());
                    if (i < 150) CHECK(Hid::handle >= 0);
                }
                CHECK(Hid::handle < 0);
            } else s.test->stop("signal", Hid::now);
            CHECK(!s.step());
            s.cleaned();
        }
    }
}

TEST(play_esc_holds_options_before_clean_exit) {
    for (auto a : activities) {
        Session s;
        s.engage(a);
        s.keys(Session::held(a), esc);
        s.advance(2s);
        CHECK((Hid::report.buttons & options) != 0);
        CHECK(!s.step());
        s.cleaned();
        const auto ends = s.records("end");
        CHECK(ends.size() == 1 && str(ends.front(), "reason") == "escape");
    }
}

TEST(play_f10_pc_and_time_remove_without_an_extra_action) {
    for (auto a : activities) {
        for (const std::string_view reason : {"f10", "pc", "time"}) {
            Session s(1s);
            s.engage(a);
            if (reason == "f10") s.keys(Session::held(a), f10);
            if (reason == "pc") s.input = stop_line;
            if (reason == "time") s.advance(origin + 1s - Hid::now - 1ms, 1ms);
            const auto sent = Hid::inserted;
            CHECK(!s.step(1ms));
            CHECK(Hid::inserted == sent + 1);  // only the neutral report
            s.cleaned();
            const auto ends = s.records("end");
            CHECK(ends.size() == 1 && str(ends.front(), "reason") == reason);
            CHECK(s.records("pad_end").size() == 1);
        }
    }
}

TEST(play_opposite_directions_cancel_only_their_own_axis) {
    Session s;
    constexpr Byte arrow_r = 0x4f, arrow_l = 0x50, arrow_d = 0x51, arrow_u = 0x52;
    s.keys(arrow_r, arrow_l, arrow_u);
    s.advance(64ms);
    CHECK(Hid::report.buttons == up);
    s.keys(arrow_l, arrow_u, arrow_d);
    s.advance(64ms);
    CHECK(Hid::report.buttons == left);
    s.keys(arrow_d, arrow_r);
    s.advance(64ms);
    CHECK(Hid::report.buttons == (down | right));
    s.keys();
    s.advance(64ms);
    CHECK(Hid::neutral());
}

TEST(play_live_reports_keys_layers_actions_and_accumulated_turn) {
    Session s;
    const auto hello = s.records("pad_hello");
    CHECK(hello.size() == 1 && str(hello[0], "mode") == "play" && number(hello[0], "seconds") == 600);
    s.choose(f2);
    s.keys(w);
    s.pointer(2);
    s.advance(64ms);
    s.pointer(2, 100);
    s.advance(112ms);
    auto live = s.records("pad_live");
    CHECK(!live.empty());
    const auto& shot = live.back();
    CHECK(str(shot, "context") == "gameplay" && has(shot, "keys", "W") && has(shot, "keys", "RMB"));
    CHECK(has(shot, "layers", "aiming") && has(shot, "actions", "move_forward") && has(shot, "actions", "aim"));
    CHECK(has(shot, "buttons", "L2") && number(shot, "l2") == 255 && number(shot, "r2") == 0);
    CHECK(field(shot, "left", Json::Type::Array).items.at(1).number == 0);
    const auto& turn = field(shot, "turned", Json::Type::Array).items;
    CHECK(turn.size() == 2 && turn[0].number == 2.2 && turn[1].number == 0);
    s.pointer();
    s.keys();
    s.advance(320ms);
    s.choose(f3);
    s.advance(120ms);
    const auto later = s.records("pad_live");
    CHECK(str(later.back(), "context") == "vehicle");
    CHECK(field(later.back(), "turned", Json::Type::Array).items == turn);
    CHECK(field(later.back(), "right", Json::Type::Array).items.at(0).number == 128);
    CHECK(number(later.back(), "dropped") == 0 && s.records("input").empty());
}

TEST(play_ten_minutes_on_eight_ms_ticks_without_drift) {
    Session s;
    s.engage(Activity::Drive);
    for (; Hid::now < origin + 600s - frame;) {
        const auto before = Hid::inserted;
        CHECK(s.step());
        CHECK(Hid::inserted == before + 1 && Hid::report.r2 == 255);
    }
    CHECK(Hid::now == origin + 600s - frame && Hid::inserted == 75000);
    CHECK(s.pad.counters().longest_gap <= frame && !s.pad.counters().failed);
    CHECK(!s.step());
    s.cleaned();
    const auto removed = s.records("pad_removed");
    CHECK(removed.size() == 1 && number(removed[0], "time_us") == (origin + 600s).count());
}

TEST(play_rebind_held_controls_and_reject_invalid_updates_atomically) {
    for (auto a : activities) {
        Session s;
        s.engage(a);
        s.input = move_controls;
        for (int i = 0; i < 40; ++i) {
            s.advance(frame);
            CHECK(Hid::neutral());
        }
        s.keys();
        s.pointer();
        s.advance(80ms);
        CHECK(Hid::neutral());
        constexpr Byte f8 = 0x41;
        s.keys(a == Activity::Wheel || a == Activity::Radio ? f7 : f8);
        s.advance(320ms);
        const auto expected = Session::active_button(a);
        CHECK(Hid::report.buttons == expected);
        s.input = bad_config;
        s.advance(frame);
        CHECK(Hid::report.buttons == expected);
        const auto replies = s.records("pad_config");
        CHECK(replies.size() == 2);
        CHECK(number(replies[0], "id") == 27 && field(replies[0], "ok", Json::Type::Boolean).boolean && str(replies[0], "text").empty());
        CHECK(number(replies[1], "id") == 28 && !field(replies[1], "ok", Json::Type::Boolean).boolean && !str(replies[1], "text").empty());
        s.keys();
        s.advance(160ms);
        CHECK(Hid::neutral());
    }
}

TEST(play_r_hits_from_a_vehicle_with_square) {
    Session s;
    s.choose(f3);
    constexpr Byte r = 0x15;
    constexpr unsigned square = 0x8000;
    s.keys(r);
    s.advance(64ms);
    CHECK(Hid::report.buttons == square);
    s.keys(w, r);  // while driving
    s.advance(64ms);
    CHECK(Hid::report.buttons == (r2 | square) && Hid::report.r2 == 255);
    s.keys();
    s.advance(160ms);
    CHECK(Hid::neutral());
}

TEST(play_sensitivity_changes_two_values_and_keeps_every_other_setting) {
    Session s;
    const auto shown = [&](std::size_t i, double normal, double aim) {
        const auto all = s.records("pad_sensitivity");
        CHECK(all.size() == i + 1);
        CHECK(std::abs(number(all[i], "normal") - normal) < 1e-3 && std::abs(number(all[i], "aim") - aim) < 1e-3);
    };
    shown(0, 1, 1);
    s.choose(f2);
    s.input = move_controls;  // fire on F8
    s.advance(frame);
    shown(1, 1, 1);
    s.input = R"({"play":1,"id":30,"op":"sensitivity","normal":2,"aim":0.5})" "\n";
    s.advance(frame);
    shown(2, 2, .5);
    CHECK(str(s.records("pad_config").back(), "text") == "sensitivity");
    s.keys(0x41);
    s.advance(64ms);
    CHECK(Hid::report.buttons == r2);  // still on F8
    s.keys();
    s.advance(64ms);
    // Aiming keeps its own value when only normal changes.
    s.input = R"({"play":1,"id":31,"op":"sensitivity","normal":4,"aim":0.5})" "\n";
    s.advance(frame);
    shown(3, 4, .5);
    for (const auto* bad : {R"("normal":0,"aim":1)", R"("normal":-1,"aim":1)", R"("normal":1,"aim":0)", R"("normal":1000,"aim":1)"}) {
        s.input = std::string(R"({"play":1,"id":32,"op":"sensitivity",)") + bad + "}\n";
        s.advance(frame);
        CHECK(!field(s.records("pad_config").back(), "ok", Json::Type::Boolean).boolean);
    }
    const auto answers = s.records("pad_config").size();
    s.input = R"({"play":1,"id":33,"op":"sensitivity","normal":"2","aim":1})" "\n" R"({"play":1,"id":34,"op":"sensitivity","normal":2})" "\n";
    s.advance(4 * frame);
    CHECK(s.records("pad_config").size() == answers);
    shown(3, 4, .5);
}

TEST(play_starts_with_the_owners_sensitivity_and_no_other_change) {
    Session s(600s, play_defaults());
    const auto shown = s.records("pad_sensitivity");
    CHECK(shown.size() == 1);
    CHECK(std::abs(number(shown[0], "normal") - 1.7) < 1e-3 && std::abs(number(shown[0], "aim") - 1.2) < 1e-3);
    auto config = play_defaults();
    CHECK(!has_errors(validate(config)));
    config.mouse.sensitivity = config.mouse.ads_sensitivity = 1;
    CHECK(config == default_config());
}

TEST(play_partial_binary_and_oversize_lines_resynchronise_at_newline) {
    Session s;
    s.engage(Activity::Shoot);
    // Each line is independent. A suffix resembling a complete command is still part of the bad line.
    s.input = std::string("\0\xff", 2) + stop_line;
    s.input += R"({"play":1,"id":1,"id":2,"op":"stop"})" "\n";
    s.input += R"({"play":1,"id":true,"op":"stop"})" "\n";
    s.input += R"({"play":1,"id":1.0,"op":"stop"})" "\n";
    s.input += R"({"play":1,"id":1e2,"op":"stop"})" "\n";
    s.input += R"({"play":1,"id":1,"op":"config","text":[]})" "\n";
    s.input += R"({"play":1,"id":2,"op":"config","text":"\u0080"})" "\n";
    s.input += std::string(65537, ' ') + stop_line;
    s.input += std::string(70000, 'x');
    s.advance(512ms, 1ms);
    CHECK(s.input.empty() && s.records("pad_config").empty() && Hid::report.r2 == 255);
    s.input = std::string(stop_line) + bad_config;
    s.advance(16ms, 1ms);
    CHECK(s.records("pad_config").size() == 1 && Hid::report.r2 == 255);
    for (const char c : std::string_view(move_controls)) {
        s.input = c;
        s.advance(1ms);
        if (c != '\n') CHECK(Hid::report.r2 == 255);
    }
    s.advance(16ms);
    CHECK(Hid::neutral());
    const auto replies = s.records("pad_config");
    CHECK(replies.size() == 2 && number(replies.back(), "id") == 27 && field(replies.back(), "ok", Json::Type::Boolean).boolean);
}

TEST(play_command_size_limit_and_batched_lines) {
    Session s;
    const std::string line = move_controls;
    // Size excludes the newline. Both boundaries straddle a 4096-byte read.
    s.input = std::string(65537 - (line.size() - 1), ' ') + line;
    s.input += std::string(65536 - (line.size() - 1), ' ') + line;
    s.input += bad_config;
    s.advance(120ms, 1ms);
    const auto replies = s.records("pad_config");
    CHECK(replies.size() == 2 && number(replies.front(), "id") == 27 && number(replies.back(), "id") == 28);
    s.input = std::string(stop_line) + move_controls;
    CHECK(!s.step());
    s.cleaned();
    CHECK(s.records("pad_config").size() == 2);
}

TEST(play_slow_pc_keeps_every_frame_and_preserves_complete_records) {
    Session s;
    s.engage(Activity::Drive);
    const auto sent = Hid::inserted;
    // One byte every 100 ms. Include a non-droppable reply while live lines are being discarded.
    for (int ms = 1; ms <= 8000; ++ms) {
        s.room = ms % 100 == 0 ? 1u : 0u;
        s.blocked = ms % 3 == 0 ? EINTR : EAGAIN;
        if (ms == 6000) s.input = bad_config;
        if (ms == 6100) s.keys();
        if (ms == 6500) s.keys(w);
        CHECK(s.step(1ms));
        CHECK(Hid::inserted == sent + ms / 8);
        if (ms % 8 == 0) CHECK(Hid::report.r2 == (ms >= 6100 && ms < 6500 ? 0 : 255));
    }
    s.room = std::numeric_limits<std::size_t>::max();
    s.advance(160ms, 1ms);
    CHECK(s.out.empty());
    const auto live = s.records("pad_live");
    CHECK(!live.empty() && number(live.back(), "dropped") > 0);
    const auto replies = s.records("pad_config");
    CHECK(replies.size() == 1 && number(replies[0], "id") == 28 && !field(replies[0], "ok", Json::Type::Boolean).boolean);
    s.input = stop_line;
    CHECK(!s.step(1ms));
    s.cleaned();
}

TEST(play_stopped_pc_has_five_seconds_before_neutral_and_removal) {
    for (auto a : activities) {
        Session s;
        s.engage(a);
        s.room = 0;
        const auto sent = Hid::inserted;
        int first_blocked = 0;
        for (int ms = 1; ms <= 5200; ++ms) {
            if (!s.step(1ms)) {
                CHECK(first_blocked && ms - first_blocked == 5000 && s.out.closed());
                break;
            }
            if (!s.out.empty() && !first_blocked) first_blocked = ms;
            CHECK(Hid::inserted == sent + ms / 8);
            CHECK(!Hid::neutral());
        }
        s.cleaned();
    }
}

TEST(play_weapon_wheel_follows_motion_and_radio_steps_use_shoulders) {
    {
        Session s;
        s.engage(Activity::Wheel);
        const auto live = s.records("pad_live");
        CHECK(!live.empty() && has(live.back(), "layers", "weapon_wheel"));
        s.pointer(0, 100);
        s.advance(16ms);
        CHECK(Hid::report.buttons == l1 && Hid::report.right_x > 128);
        s.advance(240ms);
        CHECK(Hid::report.buttons == l1 && Hid::report.right_x == 128);
        s.keys();
        s.advance(80ms);
        CHECK(Hid::neutral());
    }
    {
        Session s;
        s.engage(Activity::Radio);
        const auto live = s.records("pad_live");
        CHECK(!live.empty() && has(live.back(), "layers", "radio"));
        for (const Byte wheel : {Byte{1}, Byte{255}}) {
            s.mouse.waiting[0x81].push_back({0, 0, 0, wheel, 0, 0, 0, 0});
            s.advance(frame);
            CHECK(Hid::report.buttons == (left | (wheel == 1 ? l1 : r1)));
            s.advance(112ms);
            CHECK(Hid::report.buttons == left);
        }
        s.keys();
        s.advance(80ms);
        CHECK(Hid::neutral());
    }
}

TEST(play_a_round_trip_within_one_frame_lets_go) {
    for (const bool drive : {false, true}) {
        Session s;
        s.engage(drive ? Activity::Drive : Activity::Shoot);
        const Byte held = drive ? w : Byte{0};
        s.keys(held, drive ? f2 : f3); s.advance(1ms, 1ms);
        s.keys(held, drive ? f3 : f2); s.advance(1ms, 1ms);
        s.keys(held); s.advance(6ms, 6ms);
        for (int i = 0; i < 20; ++i) { CHECK(Hid::neutral()); s.advance(frame); }
        s.keys(); s.pointer(); s.advance(64ms);
        s.engage(drive ? Activity::Drive : Activity::Shoot);
    }
}

TEST(play_movement_right_after_a_mode_key_counts) {
    Session s;
    s.choose(f2);
    s.keys(0x3d); s.advance(1ms, 1ms);  // F4
    s.keys(); s.pointer(0, 100); s.advance(1ms, 1ms);
    s.advance(80ms);
    CHECK(Hid::report.right_x == 159);
}
TEST(play_a_fresh_key_after_a_mode_key_stays_down_from_the_next_frame) {
    for (const bool drive : {false, true}) {
        Session s;
        s.keys(drive ? f3 : f2); s.advance(1ms, 1ms);
        s.keys(drive ? w : Byte{0}); if (!drive) s.pointer(1);
        s.advance(1ms, 1ms);
        s.advance(16ms);
        for (int i = 0; i < 20; ++i) { CHECK(Hid::report.r2 == 255); s.advance(frame); }
    }
}

TEST(play_nothing_goes_on_after_the_program_stalled) {
    for (const bool drive : {false, true}) {
        Session s;
        s.engage(drive ? Activity::Drive : Activity::Shoot);
        CHECK(s.step(150ms));
        for (int i = 0; i < 20; ++i) { CHECK(Hid::neutral()); s.advance(frame); }
        s.keys(); s.pointer(); s.advance(64ms);
        s.engage(drive ? Activity::Drive : Activity::Shoot);
    }
}

namespace {
constexpr auto change_speed = R"({"play":1,"id":31,"op":"config","text":"version = 2\n[mouse]\nsensitivity = 1.2\n"})" "\n";

void expect_idle(Session& s, int frames) {
    for (int i = 0; i < frames; ++i) {
        s.advance(frame);
        CHECK(Hid::neutral());
    }
}

void reconnect(SimulatedDevice& device) {
    device.plugged = true;
    for (auto& pair : device.drivers) pair.second = true;
}

void boot(SimulatedDevice& device, Byte k = 0) {
    device.waiting[0x81].push_back({0, 0, k, 0, 0, 0, 0, 0});
}
}  // namespace

TEST(play_two_changes_in_one_tick_release_fire_and_require_a_new_click) {
    for (int first = 1; first < 8; ++first) {
        for (int last = first + 1; last <= 8; ++last) {
            Session s;
            s.engage(Activity::Shoot);
            s.keys(f3);
            s.advance(first * 1ms);
            s.keys(f2);
            s.advance((last - first) * 1ms);
            s.advance((8 - last) * 1ms);
            CHECK(Hid::neutral());
            s.keys();
            expect_idle(s, 8);
            s.pointer();
            expect_idle(s, 1);
            s.pointer(1);
            s.advance(frame);
            CHECK(Hid::report.r2 == 255 && Hid::report.buttons == r2);
        }
    }
}

TEST(play_fresh_control_after_mode_selection_works_at_every_offset) {
    for (auto mode : {f2, f3, f4}) {
        for (int offset = 1; offset <= 8; ++offset) {
            Session s;
            s.choose(f1);
            s.keys(mode);
            s.advance(offset * 1ms);
            s.keys(mode == f2 ? 0 : w);
            if (mode == f2) s.pointer(1);
            s.advance(1ms);
            s.advance((16 - offset - 1) * 1ms);
            if (mode == f4) CHECK(Hid::report.left_y == 0 && !Hid::report.r2);
            else CHECK(Hid::report.r2 == 255 && Hid::report.buttons == r2);
            s.keys();
            s.pointer();
            s.advance(80ms);
            CHECK(Hid::neutral());
        }
    }
}

TEST(play_replaced_device_first_held_report_during_and_after_mode_change) {
    for (bool fire : {false, true}) {
        for (int delay : {-1, 0, 1}) {
            Session s;
            auto& selector = s.bus.devices["mode"];
            selector = simulated_keyboard();
            s.advance(1100ms);
            CHECK(selector.initialised);
            s.choose(f4);
            s.keys(w);
            s.pointer(1);
            s.advance(80ms);
            auto& old = fire ? s.mouse : s.keyboard;
            old.plugged = false;
            s.advance(frame);
            auto& replacement = s.bus.devices["replacement"];
            replacement = old;
            reconnect(replacement);
            for (int i = 0; i < 140 && !replacement.initialised; ++i) s.advance(frame);
            CHECK(replacement.initialised);
            s.advance(frame);  // arm the endpoint, then send the report well inside 100 ms
            const auto report = [&](bool held) {
                if (fire) replacement.waiting[0x81].push_back({Byte(held), 0, 0, 0, 0, 0, 0, 0});
                else boot(replacement, held ? w : 0);
            };
            // First held report one tick before, on or after the switch.
            if (delay <= 0) report(true);
            if (delay >= 0) boot(selector, fire ? f2 : f3);
            s.advance(frame);
            if (delay >= 0) CHECK(Hid::neutral());
            if (delay < 0) boot(selector, fire ? f2 : f3);
            if (delay > 0) report(true);
            expect_idle(s, 10);
            boot(selector);
            report(true);
            expect_idle(s, 4);
            report(false);
            expect_idle(s, 1);
            report(true);
            s.advance(frame);
            CHECK(Hid::report.r2 == 255 && Hid::report.buttons == r2);
            report(false);
            s.advance(64ms);
            CHECK(Hid::neutral());
        }
    }
}

TEST(play_replug_suppresses_held_brake_but_keeps_function_keys) {
    constexpr Byte brake = 0x16;
    Session s;
    s.choose(f3);
    s.keys(brake);
    s.advance(64ms);
    CHECK(Hid::report.l2 == 255);
    s.keyboard.plugged = false;
    expect_idle(s, 1);
    reconnect(s.keyboard);
    s.keys(brake);
    expect_idle(s, 140);
    CHECK(s.keyboard.initialised);
    s.keys();
    expect_idle(s, 1);
    s.keys(brake);
    s.advance(64ms);
    CHECK(Hid::report.l2 == 255);
    for (Byte key : {f4, f10}) {
        s.keyboard.plugged = false;
        expect_idle(s, 1);
        reconnect(s.keyboard);
        s.keys(key);
        if (key == f4) {
            expect_idle(s, 140);
            const auto contexts = s.records("pad_context");
            CHECK(!contexts.empty() && str(contexts.back(), "context") == "minigame");
        } else {
            for (int i = 0; i < 140 && s.step(); ++i) CHECK(Hid::neutral());
            const auto ends = s.records("pad_end");
            CHECK(Hid::removed_neutral && Hid::handle < 0 && !ends.empty() && str(ends.back(), "reason") == "f10");
        }
    }
}

TEST(play_another_keyboard_cannot_revive_a_blocked_w_on_profile_change) {
    for (bool unplug : {false, true}) {
        for (bool save_first : {false, true}) {
            Session s;
            auto& other = s.bus.devices["keyboardB"];
            other = simulated_keyboard();
            s.advance(1100ms);
            CHECK(other.initialised);
            boot(other);  // what its first report holds would not count
            s.advance(frame);
            s.choose(f2);
            s.keys(w);
            s.advance(80ms);
            s.keys(w, f3);
            expect_idle(s, 1);
            s.keys(w);
            expect_idle(s, 8);
            boot(other, w);
            s.advance(64ms);
            CHECK(Hid::report.r2 == 255);
            if (save_first) {
                s.input = change_speed;
                s.advance(80ms);
            }
            if (unplug) other.plugged = false;
            else boot(other);
            expect_idle(s, 8);
            if (!save_first) {
                s.input = change_speed;
                expect_idle(s, 8);
            }
            s.keys();
            expect_idle(s, 1);
            s.keys(w);
            s.advance(64ms);
            CHECK(Hid::report.r2 == 255);
        }
    }
}

TEST(play_hotwire_clamps_and_recentres_in_report_order_at_every_offset) {
    constexpr Byte middle = 4;
    for (int offset = 1; offset <= 8; ++offset) {
        Session s;
        s.choose(f4);
        const auto move = [&](int y, Byte buttons, Time dt) {
            const auto v = static_cast<std::uint16_t>(y);
            s.mouse.waiting[0x81].push_back({buttons, 0, 0, 0, 0, 0, Byte(v), Byte(v >> 8)});
            s.advance(dt);
        };
        // Go past the top, then reverse by a quarter radius.
        move(-400, 0, frame);
        CHECK(Hid::report.right_y == 0);
        move(-400, 0, offset * 1ms);
        move(100, 0, 1ms);
        s.advance((16 - offset - 1) * 1ms);
        CHECK(Hid::report.right_y == 32);
        // Ignore motion before and during the reset. Keep only the last
        // motion, even when the entire sequence fits inside one pad tick.
        move(-60, 0, offset * 1ms);
        move(0, middle, 1ms);
        move(240, middle, 1ms);
        move(0, 0, 1ms);
        move(-200, 0, 1ms);
        s.advance(80ms);
        CHECK(Hid::report.right_y == 64 && Hid::report.right_x == 128);
        CHECK(Hid::report.buttons == 0 && !Hid::report.r2 && !Hid::report.l2);
    }
}

TEST(play_hotwire_motion_after_the_mode_key_survives_the_neutral_frame) {
    for (int offset = 1; offset <= 8; ++offset) {
        Session s;
        s.choose(f2);
        s.keys(f4);
        s.advance(offset * 1ms);
        s.keys();
        s.pointer(0, 200);
        s.advance(1ms);
        s.advance(80ms);
        CHECK(Hid::report.right_x == 191 && Hid::report.right_y == 128);
    }
}

TEST(play_hotwire_settings_and_loss_of_one_of_two_mice) {
    for (bool mixed : {false, true}) {
        Session s;
        auto& second = s.bus.devices["mouseB"];
        second = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
        s.advance(1100ms);
        CHECK(second.initialised);
        s.choose(f4);
        s.pointer(0, 200);
        s.advance(frame);
        if (mixed) second.waiting[0x81].push_back({0, 0, 0, 0, 0, 0, 100, 0});
        s.advance(frame);
        CHECK(Hid::report.right_x == 191 && Hid::report.right_y == (mixed ? 159 : 128));
        second.plugged = false;
        s.advance(frame);
        CHECK(Hid::report.right_x == (mixed ? 128 : 191) && Hid::report.right_y == 128);
        s.pointer(0, 0, 200);
        s.advance(frame);
        CHECK(Hid::report.right_y == 191);
        s.input = bad_config;
        s.advance(80ms);
        CHECK(Hid::report.right_y == 191);
        s.input = change_speed;
        expect_idle(s, 10);
        s.pointer(0, 0, 200);
        s.advance(frame);
        CHECK(Hid::report.right_x == 128 && Hid::report.right_y == 191);
    }
}

TEST(play_pedals_need_a_fresh_press_after_failure_or_a_profile_save) {
    for (Byte key : {w, Byte{0x16}}) {  // W and S
        for (bool failed_send : {true, false}) {
            Session s;
            s.choose(f3);
            s.keys(key);
            s.advance(64ms);
            CHECK((key == w ? Hid::report.r2 : Hid::report.l2) == 255);
            if (failed_send) {
                Hid::refuse_insert = EIO;
                s.advance(frame);
                Hid::refuse_insert = 0;
            } else {
                s.input = change_speed;
            }
            expect_idle(s, 12);
            s.keys();
            expect_idle(s, 1);
            s.keys(key);
            s.advance(frame);
            CHECK((key == w ? Hid::report.r2 : Hid::report.l2) == 255);
        }
    }
}

TEST(play_same_service_call_as_a_mode_key_cannot_start_a_new_action) {
    for (auto mode : {f2, f3, f4}) {
        Session s;
        s.choose(f1);
        s.keys(mode, w);
        s.pointer(3, 180);
        expect_idle(s, 10);
        s.keys();
        s.pointer();
        expect_idle(s, 6);
        s.keys(w);
        s.advance(frame);
        if (mode == f3) CHECK(Hid::report.r2 == 255);
        else CHECK(Hid::report.left_y == 0 && !Hid::report.r2);
    }
}

// Taking over another device can take longer than the guard waits, all within one step.
TEST(play_nothing_goes_on_after_a_stall_inside_a_step) {
    for (const auto activity : {Activity::Shoot, Activity::Drive}) {
        Session s;
        s.engage(activity);
        auto& late = s.bus.devices["late"];
        late = simulated_keyboard();
        int tries = 0;
        late.on_detach = [&](Byte) {
            if (++tries == 1) return EBUSY;
            s.pad.watch();
            CHECK(Hid::neutral());
            return 0;
        };
        for (int i = 0; i < 150 && tries < 2; ++i) CHECK(s.step(frame));
        CHECK(tries >= 2 && Hid::neutral());
        expect_idle(s, 12);
    }
}

TEST(play_a_queued_press_ends_when_the_program_stalls) {
    for (const bool drive : {false, true}) {
        Session s;
        s.choose(drive ? f3 : f2);
        for (int i = 0; i < 2; ++i) {
            if (drive) s.keys(w); else s.pointer(1);
            s.advance(frame);
            if (drive) s.keys(); else s.pointer();
            s.advance(frame);
        }
        CHECK(Hid::report.r2 == 255);
        Hid::now += 100ms;
        s.pad.watch();
        CHECK(Hid::neutral());
        expect_idle(s, 16);
    }
}

namespace {
// Use the actual play loop, raw USB fixtures and the accepted virtual pad report.
// Check every tick. Waiting until the menu settles misses a single exposed button.
void review711_radio_during_tab(bool wheel) {
    for (const auto lead : {40ms, 320ms}) {
        Session s;
        s.choose(f3);
        s.keys(q);
        s.advance(lead);
        s.keys(q, tab);
        s.advance(208ms);
        CHECK(Hid::report.buttons == left);
        if (wheel) s.mouse.waiting[0x81].push_back({0, 0, 0, 255, 0, 0, 0, 0});
        else s.pointer(1);
        for (int i = 0; i < 12; ++i) {
            s.advance(frame);
            const auto sent = Hid::report.buttons;
            CHECK((sent & left) || !(sent & (r1 | cross)));
        }
    }
}

void review711_pending_gesture(Session& s, Byte key, bool let_go) {
    s.keys(key);
    s.advance(16ms);
    CHECK(Hid::neutral());
    Hid::now += 110ms;
    s.pad.watch();
    CHECK(Hid::neutral());
    expect_idle(s, 3);
    if (let_go) s.keys();
    expect_idle(s, 38);
}

void review711_stalled_fire(bool short_press) {
    Session s;
    s.choose(f2);
    s.input = R"({"play":1,"id":27,"op":"config","text":"version = 2\n[bindings.gameplay]\nfire = F8:)" +
              std::string(short_press ? "short" : "hold") + R"(\n"})" "\n";
    s.advance(128ms);
    const auto replies = s.records("pad_config");
    CHECK(replies.size() == 1 && field(replies.front(), "ok", Json::Type::Boolean).boolean);
    review711_pending_gesture(s, 0x41, short_press);  // F8
    s.keys();
    expect_idle(s, 5);
    s.keys(0x41);
    s.advance(short_press ? 16ms : 280ms);
    if (short_press) { s.keys(); s.advance(frame); }
    CHECK(Hid::report.r2 == 255);  // A genuinely new press still works.
}

void review711_failed_release(Activity activity) {
    Session s;
    s.engage(activity);
    const auto count = s.records("pad_live").size();
    for (int i = 0; i < 10 && s.records("pad_live").size() == count; ++i) s.advance(frame);
    // The viewer publishes every 50 ms, sampled at the next 8 ms pad tick.
    s.advance(48ms);
    const auto before = s.records("pad_live");
    CHECK(!before.empty() && number(before.back(), "r2") == 255);
    Hid::refuse_insert = EIO;
    if (activity == Activity::Drive) s.keys(w, f2);
    else s.pointer();
    s.advance(frame);
    Hid::refuse_insert = 0;
    CHECK(Hid::report.r2 == 255);
    const auto after = s.records("pad_live");
    // Discard a failed sample, or mark it explicitly unconfirmed. Never publish an
    // unaccepted release as a normal new frame. Adapt the flag to the final API.
    for (auto i = before.size(); i < after.size(); ++i) {
        const auto* valid = after[i].find("confirmed");
        CHECK(valid && valid->is(Json::Type::Boolean) && !valid->boolean);
    }
    s.advance(80ms);
    const auto recovered = s.records("pad_live");
    CHECK(recovered.size() > after.size() && number(recovered.back(), "r2") == 0);
    CHECK(Hid::report.r2 == 0);
}
}  // namespace

TEST(review711_radio_wheel_keeps_its_opener_when_tab_matures) { review711_radio_during_tab(true); }
TEST(review711_radio_click_keeps_its_opener_when_tab_matures) { review711_radio_during_tab(false); }
TEST(review711_stall_discards_unfinished_tab_tap) {
    for (const auto mode : {f3, f2}) {
        Session s;
        s.choose(mode);
        review711_pending_gesture(s, tab, true);
    }
}
TEST(review711_stall_discards_unfinished_radio_hold) {
    Session s;
    s.choose(f3);
    review711_pending_gesture(s, q, false);
}
TEST(review711_stall_discards_unfinished_short_fire) { review711_stalled_fire(true); }
TEST(review711_stall_discards_unfinished_held_fire) { review711_stalled_fire(false); }
TEST(review711_failed_drive_to_walk_does_not_confirm_release) { review711_failed_release(Activity::Drive); }
TEST(review711_failed_fire_release_does_not_confirm_release) { review711_failed_release(Activity::Shoot); }

TEST(review711_repeated_quick_throw_cannot_outlive_aim) {
    constexpr Byte g = 0x0a;
    Session s;
    s.choose(f2);
    s.pointer(2);
    s.advance(72ms);
    s.keys(g);
    s.advance(frame);
    CHECK((Hid::report.buttons & r1) && Hid::report.l2 == 255);
    s.keys();
    s.advance(1ms);
    s.pointer();
    s.advance(2ms);
    s.pointer(2);
    s.advance(1ms);
    s.keys(g);
    for (int i = 0; i < 100; ++i) {
        s.advance(1ms);
        CHECK(!(Hid::report.buttons & r1) || Hid::report.l2 > 0);
    }
}

// The other half of the review's cases: what the player means still arrives.
TEST(play_radio_and_quick_throw_work_with_their_openers) {
    constexpr Byte g = 0x0a;
    const auto count = [](Session& s, auto wanted) {
        int seen = 0;
        for (int i = 0; i < 40; ++i) { s.advance(frame); seen += wanted(); }
        return seen;
    };
    for (const bool wheel : {true, false}) {
        Session s;
        s.choose(f3);
        s.keys(q);
        s.advance(320ms);
        if (wheel) s.mouse.waiting[0x81].push_back({0, 0, 0, 255, 0, 0, 0, 0});
        else s.pointer(1);
        CHECK(count(s, [&] { return Hid::report.buttons == (left | (wheel ? r1 : cross)); }) >= 4);
    }
    {
        Session s;  // aim again at once and throw again: the second throw waits for the second aim
        s.choose(f2);
        s.pointer(2);
        s.advance(72ms);
        s.keys(g);
        s.advance(frame);
        s.keys();
        s.advance(1ms);
        s.pointer();
        s.advance(2ms);
        s.pointer(2);
        s.advance(1ms);
        s.keys(g);
        CHECK(count(s, [] { return (Hid::report.buttons & r1) && Hid::report.l2 == 255; }) >= 4);
    }
    {
        Session s;  // a new Tab after a stall is a tap again
        s.choose(f2);
        s.keys(tab);
        s.advance(16ms);
        Hid::now += 110ms;
        s.pad.watch();
        expect_idle(s, 3);
        s.keys();
        expect_idle(s, 3);
        s.keys(tab);
        s.advance(16ms);
        s.keys();
        CHECK(count(s, [] { return !Hid::neutral(); }) >= 4);
    }
}

TEST(play_a_drag_does_not_begin_with_a_button_from_before_a_stall) {  // found by vito
    for (const bool refused : {false, true}) {
        auto config = default_config();
        config.edit(Context::Menu, Action::Select) = {{Key::MouseLeft, Trigger::Drag}};
        Session s(600s, config);
        s.choose(f1);
        s.pointer(1);
        s.advance(16ms);
        if (refused) { Hid::refuse_insert = EIO; s.advance(frame); Hid::refuse_insert = 0; }
        else { Hid::now += 110ms; s.pad.watch(); }
        s.advance(24ms);
        s.pointer(1, 31);
        for (int i = 0; i < 10; ++i) { s.advance(frame); CHECK(!(Hid::report.buttons & cross)); }
        s.pointer();
        s.advance(frame);
        s.pointer(1);
        s.advance(frame);
        s.pointer(1, 31);
        s.advance(16ms);
        CHECK(Hid::report.buttons & cross);
    }
}

// The guard can also come right after a frame, while the program writes a line about it.
TEST(play_a_frame_the_guard_has_ended_is_no_longer_confirmed) {
    Session s;
    s.choose(f3);
    s.advance(200ms);
    bool armed = false;
    s.during_live = [&] {
        if (Hid::report.r2 != 255 || std::exchange(armed, true)) return;
        Hid::now += 110ms;
        s.pad.watch();
        CHECK(Hid::neutral());
    };
    s.keys(w);
    for (int i = 0; i < 20 && !armed; ++i) s.advance(frame);
    CHECK(armed);
    const auto pads = s.records("pad");
    CHECK(!pads.empty() && !field(pads.back(), "confirmed", Json::Type::Boolean).boolean);
    s.advance(frame);
    const auto after = s.records("pad");
    CHECK(after.size() > pads.size() && field(after.back(), "confirmed", Json::Type::Boolean).boolean && number(after.back(), "r2") == 0);
    expect_idle(s, 16);
}

namespace {
struct Reported : FactSource {
    GameFacts facts;
    bool known = true;
    std::optional<GameFacts> read(Time now) override {
        facts.time = now;
        return known ? std::optional(facts) : std::nullopt;
    }
};
}  // namespace
TEST(play_follows_the_game_and_after_f6_f1_to_f4_win) {
    Reported game;
    game.facts.in_vehicle = false;
    Session s(600s, default_config(), &game);
    const auto last = [&](std::string_view type) { return s.records(type).back(); };
    s.advance(100ms);  // no key is needed for it
    CHECK(str(last("pad_context"), "context") == "gameplay" && str(last("pad_context"), "context_from") == "simulated");
    CHECK(field(last("pad_context"), "context_assumed", Json::Type::Boolean).boolean);
    s.pointer(0, 20); s.advance(120ms);  // whoever only watches has no device in use yet
    game.facts.in_vehicle = true; s.advance(120ms);
    CHECK(str(last("pad_context"), "context") == "vehicle" && str(last("pad_live"), "aim_in_use") == "stick");
    s.keys(w); s.advance(64ms); CHECK(Hid::report.buttons == r2);
    s.keys(); s.advance(16ms); s.choose(f6); s.keys(w); s.advance(64ms); CHECK(Hid::report.buttons == r2);  // F6 alone changes nothing
    // A choice wins, whatever the game says, and the key held needs a new press.
    s.keys(w, f2); s.advance(64ms);
    CHECK(Hid::report.buttons == 0 && str(last("pad_context"), "context_from") == "player");
    s.keys(); s.advance(16ms); s.keys(w); s.advance(200ms);
    CHECK(Hid::report.buttons == 0 && str(last("pad_context"), "context") == "gameplay");
    s.keys(w, f5); s.advance(200ms);  // back in the car, W still held from walking
    CHECK(Hid::report.buttons == 0 && str(last("pad_context"), "context") == "vehicle");
    s.keys(); s.advance(16ms); s.keys(w); s.advance(64ms); CHECK(Hid::report.buttons == r2);
    game.known = false; s.advance(64ms);
    CHECK(Hid::neutral() && last("pad_context").find("context")->is(Json::Type::Null) && str(last("pad_context"), "no_context") == "no_facts");
    game.known = true; s.advance(200ms);
    CHECK(Hid::report.buttons == 0);  // the accelerator needs a new press
}
namespace {
struct ByHand {
    Reported game;
    Session s;
    explicit ByHand(Time limit = 600s) : s(limit, default_config(), &game) { game.facts.in_vehicle = false; s.advance(120ms); }
    bool is(Context context, std::string_view from, bool by_hand) {
        s.advance(120ms);
        const auto last = s.records("pad_context").back();
        return str(last, "context") == context_id(context) && str(last, "context_from") == from && field(last, "by_hand", Json::Type::Boolean).boolean == by_hand;
    }
};
}  // namespace
TEST(play_f1_to_f5_do_nothing_until_f6_and_f6_again_locks_them) {
    ByHand p;
    CHECK(p.is(Context::Gameplay, "simulated", false));
    for (const auto& r : p.s.records("pad_context")) CHECK(str(r, "context_from") == "simulated");  // never by hand, not at the start either
    const auto locked = [&](Context context) { for (const Byte key : {f1, f2, f3, f4, f5}) { p.s.choose(key); CHECK(p.is(context, "simulated", false)); } };
    locked(Context::Gameplay);
    p.s.keys(w); p.s.advance(64ms); p.s.keys(w, f3); p.s.advance(64ms);
    CHECK(Hid::report.left_y == 0);  // a locked key does not even let go of what is held
    p.s.keys();
    p.s.choose(f6); CHECK(p.is(Context::Gameplay, "simulated", true));
    p.s.choose(f3); CHECK(p.is(Context::Vehicle, "player", true));
    p.s.choose(f1); CHECK(p.is(Context::Menu, "player", true));
    p.s.choose(f5); CHECK(p.is(Context::Gameplay, "simulated", true));  // F5 does not lock
    p.s.choose(f3); CHECK(p.is(Context::Vehicle, "player", true));
    p.s.choose(f6); CHECK(p.is(Context::Gameplay, "simulated", false));
    locked(Context::Gameplay);
    p.s.choose(f6); p.s.keys(w); p.s.advance(64ms); p.s.keys(w, f6); p.s.advance(64ms);
    CHECK(Hid::report.left_y == 0 && p.is(Context::Gameplay, "simulated", false));  // locked again while walking on
}
TEST(play_the_first_input_after_the_start_already_counts) {
    {
        ByHand p;
        int moved = 0;
        for (int i = 0; i < 4; ++i) { p.s.pointer(0, 20); p.s.advance(frame); moved += Hid::report.right_x > 128; }
        CHECK(moved >= 3);
    }
    {
        ByHand p;
        p.s.keys(w); p.s.advance(16ms);
        CHECK(Hid::report.left_y == 0);
    }
}
namespace {
constexpr Byte enter_key = 0x28;
unsigned press_enter(Session& s) {
    s.keys(enter_key); s.advance(64ms);
    const auto had = Hid::report.buttons;
    s.keys(); s.advance(64ms);
    CHECK(Hid::neutral());
    return had;
}
// How many frames in a row have Cross, and that they are one press.
int crosses(Session& s, Time duration) {
    int n = 0, presses = 0;
    bool before = Hid::report.buttons & cross;
    for (Time t{0}; t < duration; t += frame) {
        s.advance(frame);
        const bool now = Hid::report.buttons & cross;
        n += now; presses += now && !before; before = now;
    }
    CHECK(presses <= 1);
    return n;
}
}  // namespace
TEST(play_enter_confirms_after_the_start_until_it_is_used) {
    {
        ByHand p;
        CHECK(press_enter(p.s) == cross && press_enter(p.s) == cross);  // more than one question
        p.game.known = false; p.s.advance(400ms);
        CHECK(press_enter(p.s) == cross);  // also while nothing is known
        p.game.known = true; p.s.advance(1min);
        CHECK(press_enter(p.s) == 0);
    }
    {
        ByHand p(0s);
        p.s.advance(1h, 1s);
        p.s.advance(120ms);
        CHECK(press_enter(p.s) == cross && press_enter(p.s) == 0);  // whoever comes late has one
    }
    {
        ByHand p;
        p.s.choose(f6); p.s.choose(f2);
        CHECK(press_enter(p.s) == 0);  // by hand the keys are those of the mode
    }
}
TEST(play_enter_after_the_start_never_outlives_its_moment) {
    for (const bool to_menu : {false, true}) {
        ByHand p;
        p.game.facts.paused = !to_menu; p.s.advance(120ms);
        p.s.keys(enter_key); p.s.advance(64ms); CHECK(Hid::report.buttons == cross);
        p.game.facts.paused = to_menu; p.s.advance(frame);
        CHECK(crosses(p.s, 400ms) == 0);
    }
    {
        ByHand p;
        p.s.keys(enter_key); p.s.advance(64ms); CHECK(Hid::report.buttons == cross);
        p.s.step(110ms);  // the guard let go
        CHECK(crosses(p.s, 400ms) == 0);
        p.s.keys(); p.s.advance(64ms);
        CHECK(press_enter(p.s) == cross);  // a new press counts
    }
    {
        ByHand p;
        Hid::refuse_insert = EIO;
        p.s.keys(enter_key); p.s.advance(24ms);
        Hid::refuse_insert = 0;
        CHECK(crosses(p.s, 400ms) == 0);
    }
    {
        ByHand p;
        p.s.pointer(2); p.s.advance(120ms);  // aiming
        p.s.keys(enter_key);
        CHECK(crosses(p.s, 120ms) == 0 && (Hid::report.buttons & l2_button));
        p.s.pointer();
        CHECK(crosses(p.s, 400ms) == 0);  // nor when the other button goes
    }
}
TEST(play_a_short_enter_after_the_start_is_not_lost) {
    ByHand p(0s);
    p.s.advance(2min, 1s);
    p.s.advance(120ms);
    Hid::refuse_insert = EIO;
    p.s.keys(enter_key); p.s.advance(16ms); p.s.keys(); p.s.advance(16ms);
    Hid::refuse_insert = 0;
    p.s.advance(400ms);
    p.s.keys(enter_key); CHECK(p.s.step(1ms));
    p.s.keys(); CHECK(p.s.step(1ms));  // between two frames
    const auto n = crosses(p.s, 400ms);
    CHECK(n >= 5 && n <= 7);
    CHECK(press_enter(p.s) == 0);
}
TEST(play_enter_held_while_the_keyboard_comes_back_is_no_press) {
    ByHand p;
    p.s.keys(enter_key); p.s.advance(64ms); CHECK(Hid::report.buttons == cross);
    auto& keyboard = p.s.keyboard;
    keyboard.plugged = false;
    p.s.advance(frame);
    CHECK(Hid::neutral());
    keyboard.plugged = true;
    for (auto& pair : keyboard.drivers) pair.second = true;
    p.s.keys(enter_key);
    CHECK(crosses(p.s, 1500ms) == 0);
    CHECK(keyboard.initialised && keyboard.waiting[0x81].empty());
    p.s.keys(); p.s.advance(64ms);
    p.s.keys(w); p.s.advance(64ms);
    CHECK(Hid::report.left_y == 0);  // it is in use again
}
TEST(play_keys_that_the_mod_now_needs_give_way) {
    auto config = default_config();
    const auto usual = config.keys(Context::Gameplay, Action::Fire);
    config.edit(Context::Gameplay, Action::Fire) = {Key::F6};
    config.edit(Context::Gameplay, Action::Reload) = {Key::F3, Key::T};
    const auto now = without_reserved(config);
    CHECK(now.keys(Context::Gameplay, Action::Fire) == usual && now.keys(Context::Gameplay, Action::Reload) == decltype(usual){Key::T});
    CHECK(without_reserved(default_config()) == default_config() && without_reserved(play_defaults()) == play_defaults());
    Reported game;
    game.facts.in_vehicle = false;
    Session s(600s, config, &game);
    const auto quiet = [&] { for (const Byte key : {f3, f6, f6}) { s.keys(key); s.advance(80ms); CHECK(!Hid::report.buttons && Hid::report.r2 == 0); s.keys(); s.advance(80ms); } };
    s.advance(120ms);
    quiet();
    s.input = R"({"play":1,"id":3,"op":"keys","text":"version = 2\n[bindings.gameplay]\nfire = F6\n"})" "\n";
    s.advance(120ms);
    CHECK(s.input.empty());
    quiet();
    s.pointer(1); s.advance(80ms);
    CHECK(Hid::report.r2 == 255);  // the usual button is back
}
TEST(play_enter_of_the_player_is_left_alone_after_the_start) {
    Reported game;
    game.facts.in_vehicle = false;
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Reload) = {Key::Enter};
    Session s(600s, config, &game);
    s.advance(120ms);
    s.keys(0x28); s.advance(64ms);
    CHECK(Hid::report.buttons == 0x8000);
}
TEST(play_without_facts_has_no_automatic) {
    Session s;
    s.choose(f3); s.choose(0x3e); s.advance(100ms);
    s.keys(w); s.advance(64ms);
    CHECK(Hid::report.buttons == r2 && !s.records("pad_context").back().find("context_from"));
}
TEST(play_gives_the_camera_back_at_every_end) {
    struct Camera : AimSink {
        bool ours = false;
        double yaw = 0;
        AimStatus status() const override { return AimStatus::Available; }
        bool publish(Angles total, std::uint32_t) override { ours = true; yaw = total.yaw; return true; }
        bool release() override { ours = false; return true; }
    };
    for (const int how : {0, 1, 2}) {
        Reported game;
        game.facts.in_vehicle = false;
        Camera camera;
        Session s(1s, default_config(), &game, &camera);
        s.choose(0x3e); s.advance(100ms);
        for (int i = 0; i < 10; ++i) { s.pointer(0, 20); s.advance(frame); }
        CHECK(camera.ours && camera.yaw != 0 && str(s.records("pad_live").back(), "aim_in_use") == "native");
        if (how == 0) { s.keys(f10); while (s.step()) {} }
        if (how == 1) s.test->stop("signal", Hid::now);
        if (how == 2) while (s.step()) {}  // the time is up
        CHECK(!camera.ours);
    }
}
namespace {
std::array<double, 2> two(const Json& o, std::string_view key) { const auto& v = field(o, key, Json::Type::Array).items; CHECK(v.size() == 2); return {v[0].number, v[1].number}; }
void adds_up(const Json& a) {
    for (std::size_t i = 0; i < 2; ++i)
        CHECK(two(a, "raw")[i] == two(a, "blocked")[i] + two(a, "other")[i] + two(a, "skipped")[i] + two(a, "sent")[i]);
}
}  // namespace
// From the bytes of the mouse to the report.
TEST(play_measures_the_same_angle_for_the_same_counts_at_any_speed) {
    for (const int steps : {4, 20, 80, 400}) {
        Session s(600s, default_config(), nullptr, nullptr, true);
        s.choose(f2); s.advance(500ms);
        for (int i = 0; i < steps; ++i) { s.pointer(0, static_cast<Byte>(400 / steps)); s.advance(frame); }
        s.advance(2s);
        const auto move = s.records("pad_move");
        CHECK(move.size() == 1);
        const auto& m = move[0];
        CHECK(two(m, "raw")[0] == 400 && two(m, "sent")[0] == 400 && two(m, "raw")[1] == 0);
        CHECK(std::abs(two(m, "degrees")[0] - 400 * default_config().mouse.degrees_per_count * default_config().mouse.sensitivity) < 0.0011);
        CHECK(two(m, "after_deg")[0] == 0 && number(m, "reports") == steps);
        CHECK(field(m, "stick_tail_ms", Json::Type::Number).number >= 0);  // the camera in the game still goes by the stick
        const auto a = s.records("pad_aim").back();
        adds_up(a);
        CHECK(two(a, "sent")[0] == 400 && two(a, "to_game")[0] == 0 && str(a, "consumed") == "no_interface" && str(a, "aim_in_use") == "stick" && str(a, "aim_status") == "unavailable");
    }
}
TEST(play_measures_where_other_counts_went) {
    Session s(600s, default_config(), nullptr, nullptr, true);
    const auto move = [&](int n) { for (int i = 0; i < n; ++i) { s.pointer(0, 10, 4); s.advance(frame); } s.advance(1200ms); };
    s.keys(f1); s.advance(frame); s.keys(); s.advance(100ms);
    move(10);  // a menu
    auto a = s.records("pad_aim").back();
    adds_up(a);
    CHECK(two(a, "raw")[0] == 100 && two(a, "other")[0] == 100 && two(a, "sent")[0] == 0);
    s.choose(f2); s.advance(100ms);
    move(10);
    s.keys(tab); s.advance(400ms); move(10); s.keys(); s.advance(400ms);  // the weapon wheel
    a = s.records("pad_aim").back();
    adds_up(a);
    CHECK(two(a, "raw")[0] == 300 && two(a, "other")[0] == 200 && two(a, "sent")[0] == 100 && two(a, "sent")[1] == 40);
    s.mouse.plugged = false; s.advance(1200ms);
    a = s.records("pad_aim").back();
    adds_up(a);
    CHECK(two(a, "raw")[0] == 300 && two(a, "sent")[0] == 100);
    s.mouse.plugged = true; s.advance(2s);
    move(10);
    a = s.records("pad_aim").back();
    adds_up(a);
    CHECK(two(a, "raw")[0] == 400 && two(a, "sent")[0] + two(a, "skipped")[0] == 200);  // counts of before are kept
}
TEST(play_native_only_shows_the_angle_and_leaves_the_stick_alone) {
    auto config = default_config();
    config.aim.backend = AimBackend::Native;
    Session s(600s, config, nullptr, nullptr, true);
    s.choose(f2); s.advance(100ms);
    for (int i = 0; i < 100; ++i) { s.pointer(0, 20); s.advance(frame); CHECK(Hid::neutral()); }
    s.advance(1500ms);
    const auto a = s.records("pad_aim").back();
    CHECK(two(a, "sent")[0] == 2000 && two(a, "to_game")[0] == 0 && str(a, "backend") == "native" && str(a, "aim_in_use") == "none");
    CHECK(s.records("pad_move").back().find("stick_tail_ms")->is(Json::Type::Null));
}
TEST(play_without_measuring_says_nothing_new) {
    Session s;
    s.choose(f2); for (int i = 0; i < 20; ++i) { s.pointer(0, 20); s.advance(frame); }
    s.advance(1s);
    CHECK(s.records("pad_aim").empty() && s.records("pad_move").empty());
}
TEST(play_undoes_the_rest_once_after_the_controller_and_before_the_last_records) {
    int times = 0;
    bool handled = true;
    std::size_t records = 1;
    Session* running = nullptr;
    Session s(600s, default_config(), nullptr, nullptr, false, [&] {
        ++times;
        handled = running->pad.present();
        records = running->records("pad_removed").size() + running->records("pad_end").size();
    });
    running = &s;
    s.engage(Activity::Drive);
    CHECK(times == 0);
    s.test->stop("signal", Hid::now);
    s.test->stop("signal", Hid::now);
    CHECK(times == 1 && !handled && records == 0);
    s.cleaned();
}

namespace {
// The facts used for automatic play in these tests.
struct OnlyCamera : FactSource {
    bool running = true;
    bool vehicle = false;
    Time age{};
    std::optional<bool> gun_in_hand;
    std::optional<GameFacts> read(Time now) override {
        GameFacts f;
        f.time = now - age;
        f.gameplay_camera = running;
        f.in_vehicle = vehicle;
        f.facts.gun_in_hand = gun_in_hand;
        return f;
    }
};
constexpr Byte key_m = 0x10;
constexpr unsigned touchpad = 0x100000, square_button = 0x8000, circle_button = 0x2000;
}  // namespace

TEST(play_the_map_key_opens_a_map_that_the_mouse_moves) {
    OnlyCamera game;
    Session s(600s, default_config(), &game);
    s.choose(f5);
    s.advance(200ms);
    const auto context = [&] { return str(s.records("pad_context").back(), "context"); };
    CHECK(context() == "gameplay");
    s.keys(key_m);
    s.advance(48ms);
    CHECK(Hid::report.buttons == touchpad);
    game.running = false;
    s.advance(400ms);  // the key is still down: it must not close the map again
    CHECK(context() == "map" && Hid::neutral());
    s.keys();
    s.advance(100ms);
    CHECK(Hid::neutral());

    // The ring goes where the mouse goes, and stops with it.
    const auto pushed = [&](Byte x, Byte y, Byte buttons = 0) {
        Vec2 most;
        for (int i = 0; i < 12; ++i) {
            s.pointer(buttons, x, y);
            s.advance(frame);
            const double at_x = Hid::report.left_x - 128., at_y = Hid::report.left_y - 128.;
            if (std::abs(at_x) > std::abs(most.x)) most.x = at_x;
            if (std::abs(at_y) > std::abs(most.y)) most.y = at_y;
            CHECK(Hid::report.right_x == 128 && Hid::report.right_y == 128);
        }
        s.advance(400ms);
        CHECK(Hid::report.left_x == 128 && Hid::report.left_y == 128);
        return most;
    };
    auto v = pushed(20, 0);
    CHECK(v.x > 60 && std::abs(v.y) < 10);
    v = pushed(0, 20);  // towards the player: down, as on the controller
    CHECK(v.y > 60 && std::abs(v.x) < 10);  // a trace of the movement before may be left
    v = pushed(20, 0, 1);  // pulling the map with the left button
    CHECK(v.x < -60);
    s.pointer();
    s.advance(300ms);
    CHECK(Hid::neutral());

    unsigned seen = 0;
    const auto watch = [&](Time t) { seen = 0; for (Time i{0}; i < t; i += frame) { s.advance(frame); seen |= Hid::report.buttons; } };
    s.pointer(1);
    s.advance(frame);
    s.pointer();
    watch(300ms);
    CHECK(seen == cross && Hid::neutral());
    s.pointer(4);  // the middle button
    watch(64ms);
    CHECK(seen == square_button);
    s.pointer();
    s.advance(160ms);
    s.keys(w);
    s.advance(64ms);
    CHECK(Hid::report.left_y == 0);
    s.keys();
    s.advance(160ms);
    s.keys(key_m);
    watch(64ms);
    CHECK(seen == circle_button);
    s.keys();
    game.running = true;
    s.advance(300ms);
    CHECK(context() == "gameplay" && Hid::neutral());
    // Without the map key it is a menu, and there the mouse moves nothing.
    s.advance(2100ms);
    game.running = false;
    s.advance(300ms);
    CHECK(context() == "menu");
    s.pointer(0, 40, 0);
    s.advance(64ms);
    CHECK(Hid::neutral());
    // The map opened from the pause menu: its key says so, and presses nothing.
    s.keys(key_m);
    watch(300ms);
    CHECK(context() == "map" && seen == 0);
    s.keys();
    s.advance(64ms);
    CHECK(Hid::neutral());
}

TEST(play_the_map_can_be_chosen_from_the_menu_mode_by_hand) {
    Session s;
    s.choose(f1);
    s.keys(key_m);
    s.advance(200ms);
    CHECK(str(s.records("pad_context").back(), "context") == "map" && Hid::neutral());
    s.choose(f2);
    CHECK(str(s.records("pad_context").back(), "context") == "gameplay");
}

TEST(play_keys_change_alone_and_a_bad_change_changes_nothing) {
    Session s(600s, play_defaults());
    const auto own = [&] { return field(s.records("pad_keys").back(), "own", Json::Type::Object); };
    CHECK(s.records("pad_keys").size() == 1 && own().items.empty());
    s.choose(f2);
    s.input = R"({"play":1,"id":40,"op":"keys","text":"version = 2\n[mouse]\nsensitivity = 3\n[bindings.gameplay]\nfire = F8, LShift+G\njump = none\n"})" "\n";
    s.advance(frame);
    CHECK(str(s.records("pad_config").back(), "text") == "keys");
    CHECK(s.records("pad_sensitivity").size() == 1);  // still 1.7 and 1.2
    const auto on_foot = field(own(), "gameplay", Json::Type::Object);
    CHECK(field(on_foot, "fire", Json::Type::Array).items.size() == 2 && field(on_foot, "fire", Json::Type::Array).items[1].text == "LShift+G");
    CHECK(field(on_foot, "jump", Json::Type::Array).items.empty());
    s.keys(0x41);
    s.advance(64ms);
    CHECK(Hid::report.buttons == r2);
    s.keys(0x2c);  // Space no longer jumps
    s.advance(200ms);
    CHECK(Hid::neutral());
    s.keys();
    s.advance(64ms);
    const auto told = s.records("pad_keys").size();
    s.input = R"({"play":1,"id":41,"op":"keys","text":"version = 2\n[bindings.gameplay]\npause = none\n"})" "\n";  // needed
    s.advance(frame);
    CHECK(!field(s.records("pad_config").back(), "ok", Json::Type::Boolean).boolean && s.records("pad_keys").size() == told);
    s.keys(0x41);
    s.advance(64ms);
    CHECK(Hid::report.buttons == r2);
    s.keys();
    s.input = R"({"play":1,"id":42,"op":"keys","text":"version = 2\n"})" "\n";  // back to the defaults
    s.advance(100ms);
    CHECK(own().items.empty());
    s.keys(0x2c);
    s.advance(64ms);
    CHECK(Hid::report.buttons == cross);
}

TEST(play_focus_presses_both_sticks_in_the_same_frame) {
    constexpr Byte caps = 0x39;
    constexpr unsigned both = 0x2 | 0x4;
    for (const auto mode : {f2, f3}) {
        Session s;
        s.choose(mode);
        for (const bool aiming : {false, true}) {
            if (aiming && mode == f3) continue;
            if (aiming) { s.pointer(2); s.advance(64ms); }
            const unsigned rest = aiming ? l2_button : 0;
            s.keys(caps);
            int frames = 0;
            for (int i = 0; i < 60; ++i) {
                if (i == 1) s.keys();  // let go at once
                CHECK(s.step());
                const auto sticks = Hid::report.buttons & both;
                CHECK(sticks == 0 || sticks == both);  // never one of them alone
                CHECK((Hid::report.buttons & ~both) == rest);
                frames += sticks != 0;
            }
            CHECK(frames >= 4);  // a game at 30 frames per second sees it
        }
    }
}

TEST(play_the_weapon_wheel_steps_through_a_slot_and_never_shoots) {
    Session s;
    s.choose(f2);
    s.keys(tab);
    s.advance(320ms);
    CHECK(Hid::report.buttons == l1);
    const auto pressed = [&](auto down, auto let_go) {
        unsigned seen = 0;
        down();
        for (int i = 0; i < 30; ++i) {
            if (i == 6) let_go();
            CHECK(s.step());
            CHECK(Hid::report.buttons & l1);
            seen |= Hid::report.buttons;
        }
        CHECK(Hid::report.buttons == l1);
        return seen & ~l1;
    };
    const auto mouse_button = [&](Byte b) { return pressed([&] { s.pointer(b); }, [&] { s.pointer(); }); };
    const auto notch = [&](Byte way) { return pressed([&] { s.mouse.waiting[0x81].push_back({0, 0, 0, way, 0, 0, 0, 0}); }, [] {}); };
    const auto key = [&](Byte k) { return pressed([&] { s.keys(tab, k); }, [&] { s.keys(tab); }); };
    CHECK(mouse_button(1) == r2 && mouse_button(2) == l2_button);
    CHECK(notch(0xff) == r2 && notch(1) == l2_button);
    CHECK(key(q) == r1 && key(0x2c) == cross);
    // Closing while the button is still down is not a shot.
    s.pointer(1);
    s.advance(64ms);
    CHECK(Hid::report.buttons == (l1 | r2));
    s.keys();
    s.advance(400ms);
    CHECK(Hid::neutral());
}

TEST(play_an_open_wheel_leaves_the_pedals_alone) {
    Session s;
    s.choose(f3);
    s.keys(w);
    s.advance(64ms);
    s.keys(w, tab);
    for (int i = 0; i < 60; ++i) {
        if (i == 45) s.pointer(1);
        CHECK(s.step());
        CHECK(Hid::report.r2 == 255);
    }
    CHECK(Hid::report.buttons == (l1 | r2));
}

TEST(play_the_wheel_heals_and_the_radio_takes_cross) {
    constexpr Byte r = 0x15, f = 0x09, space = 0x2c, arrow_left = 0x50;
    struct Case { Byte mode, opener, key; unsigned held, button; };
    for (const auto& c : {Case{f2, tab, r, l1, 0x8000}, Case{f2, tab, f, l1, 0x1000}, Case{f3, tab, r, l1, 0x8000},
                          Case{f3, tab, f, l1, 0x1000}, Case{f3, q, space, left, cross}, Case{f3, q, r, left, 0x8000},
                          Case{f2, arrow_left, space, left, cross}, Case{f2, arrow_left, r, left, 0x8000}}) {
        Session s;
        s.choose(c.mode);
        s.keys(c.opener);
        s.advance(320ms);
        CHECK(Hid::report.buttons == c.held);
        s.keys(c.opener, c.key);
        s.advance(64ms);
        CHECK(Hid::report.buttons == (c.held | c.button));
        s.keys(c.opener);
        s.advance(120ms);
        CHECK(Hid::report.buttons == c.held);
        // Closed with the key still down: it does not turn into a jump, a reload or getting out.
        s.keys(c.opener, c.key);
        s.advance(64ms);
        s.keys(c.key);
        for (int i = 0; i < 60; ++i) { CHECK(s.step()); if (i > 12) CHECK(Hid::neutral()); }
    }
}

TEST(play_a_tap_of_q_eats_at_the_wheel_and_a_hold_is_only_the_radio) {
    Session s;
    s.choose(f3);
    s.keys(w);
    s.advance(64ms);
    const auto during = [&](Time held) {
        unsigned seen = 0;
        int frames = 0;
        s.keys(w, q);
        for (Time t = 0ms; t < held + 400ms; t += frame) {
            if (t >= held && t < held + frame) s.keys(w);
            CHECK(s.step());
            CHECK(Hid::report.r2 == 255);  // still driving
            seen |= Hid::report.buttons & ~r2;
            frames += (Hid::report.buttons & r1) != 0;
        }
        CHECK(Hid::report.buttons == r2);
        CHECK(!(seen & r1) || frames >= 4);
        return seen;
    };
    CHECK(during(80ms) == r1);
    CHECK(during(400ms) == left);
    CHECK(during(80ms) == r1);
}

namespace {
namespace fs = std::filesystem;
struct SettingsFolder {
    std::string dir = (fs::temp_directory_path() / "kbm-play-XXXXXX").string();
    SettingsFolder() { CHECK(::mkdtemp(dir.data())); }
    ~SettingsFolder() {
        std::error_code ignored;
        fs::permissions(dir, fs::perms::owner_all, ignored);
        fs::remove_all(dir, ignored);
    }
    std::string file() const { return dir + "/settings.cfg"; }
};

std::string read_settings(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    CHECK(in);
    return {std::istreambuf_iterator<char>(in), {}};
}

Config player_settings() {
    auto c = default_config(KeyboardLayout::Compact);
    c.edit(Context::Gameplay, Action::Jump) = {Key::F8};
    c.edit(Context::Gameplay, Action::Phone).clear();
    c.mouse.sensitivity = 2;
    c.mouse.ads_sensitivity = .25;
    return c;
}

template<class Ready>
void wait_for_settings(Ready ready) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!ready()) {
        CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(1ms);
    }
}
}  // namespace

TEST(play_settings_missing_folder_and_finish_with_changes_pending) {
    SettingsFolder tmp;
    const auto folder = tmp.dir + "/new";
    SettingsFile file(folder, 1h);
    auto c = play_defaults();
    CHECK(file.load(c) == std::string_view("none") && c == play_defaults());
    CHECK(!fs::exists(folder));
    file.save(c);
    file.save(player_settings());
    CHECK(!file.result() && !fs::exists(folder));
    CHECK(file.finish() == "" && !file.result());
    CHECK(SettingsFile(folder).load(c) == std::string_view("console"));
    CHECK(c == player_settings());
}

TEST(play_settings_only_keys_layout_and_two_sensitivities_cross_the_file_boundary) {
    SettingsFolder tmp;
    auto source = player_settings();
    source.mouse.invert_y = true;
    source.mouse.vehicle_sensitivity = 2;
    source.gestures.hold_ms = 400;
    source.analog.precise = .5;
    source.device.cooldown_ms = 500;
    CHECK(!has_errors(save_config_file(source, tmp.file())));
    auto target = play_defaults();
    target.mouse.cursor_speed = 2;
    target.device.cooldown_ms = 100;
    auto expected = player_settings();
    expected.mouse.cursor_speed = 2;
    expected.device.cooldown_ms = 100;
    SettingsFile file(tmp.dir);
    CHECK(file.load(target) == std::string_view("console") && target == expected);
    file.save(source);
    CHECK(file.finish() == "");
    const auto disk = load_config_file(tmp.file());
    CHECK(disk.ok() && disk.config == player_settings());
}

TEST(play_settings_bad_text_and_oversize_stay_until_the_next_save) {
    SettingsFolder tmp;
    std::string large = serialize_config(player_settings()) + "#";
    large.resize(max_config_file + 1, 'x');
    for (const auto& text : {std::string("version = 2\n[mouse]\nsensitivity = no\n"), large}) {
        CHECK(std::ofstream(tmp.file()) << text);
        SettingsFile file(tmp.dir);
        auto c = play_defaults();
        CHECK(file.load(c) == std::string_view("invalid") && c == play_defaults());
        CHECK(read_settings(tmp.file()) == text);
        file.save(player_settings());
        CHECK(file.finish() == "");
        CHECK(read_settings(tmp.file() + ".invalid") == text);
        CHECK(SettingsFile(tmp.dir).load(c) == std::string_view("console") && c == player_settings());
    }
}

TEST(play_settings_reject_a_directory_and_a_pipe_without_opening_them) {
    for (bool pipe : {false, true}) {
        SettingsFolder tmp;
        if (pipe) CHECK(::mkfifo(tmp.file().c_str(), 0600) == 0);  // no writer
        else CHECK(fs::create_directory(tmp.file()));
        SettingsFile file(tmp.dir);
        auto c = play_defaults();
        CHECK(file.load(c) == std::string_view("invalid") && c == play_defaults());
        file.save(c);
        const auto result = file.finish();
        CHECK(result && !result->empty());
        CHECK(pipe ? fs::is_fifo(tmp.file()) : fs::is_directory(tmp.file()));
    }
}

TEST(play_settings_the_writer_returns_one_result_for_the_latest_change) {
    SettingsFolder tmp;
    SettingsFile file(tmp.dir, 200ms);
    auto c = player_settings();
    CHECK(file.load(c) == std::string_view("none"));
    for (int i = 1; i <= 4; ++i) {
        c.mouse.sensitivity = i;
        file.save(c);
    }
    std::optional<std::string> result;
    wait_for_settings([&] { return (result = file.result()).has_value(); });
    CHECK(result == "" && !file.finish());
    auto loaded = default_config();
    CHECK(SettingsFile(tmp.dir).load(loaded) == std::string_view("console") && loaded == c);
}

TEST(play_settings_cannot_make_a_missing_parent) {
    SettingsFolder tmp;
    SettingsFile file(tmp.dir + "/missing/child");
    auto c = player_settings();
    CHECK(file.load(c) == std::string_view("none"));
    file.save(c);
    const auto result = file.finish();
    CHECK(result && !result->empty() && !file.result());
    CHECK(fs::is_empty(tmp.dir));
}

TEST(play_settings_without_write_permission_leave_the_old_file_whole) {
    SettingsFolder tmp;
    CHECK(!has_errors(save_config_file(player_settings(), tmp.file())));
    const auto before = read_settings(tmp.file());
    CHECK(::chmod(tmp.dir.c_str(), 0500) == 0);
    if (::access(tmp.dir.c_str(), W_OK) == 0) SKIP("Can write in a read-only directory");
    SettingsFile file(tmp.dir);
    auto c = default_config();
    CHECK(file.load(c) == std::string_view("console"));
    file.save(default_config());
    const auto result = file.finish();
    CHECK(result && !result->empty() && !file.result());
    CHECK(read_settings(tmp.file()) == before);
}

TEST(play_settings_invalid_original_survives_a_failed_replacement_after_the_backup) {
    SettingsFolder tmp;
    const std::string before = "invalid settings\n";
    CHECK(std::ofstream(tmp.file()) << before);
    SettingsFile file(tmp.dir);
    auto c = default_config();
    CHECK(file.load(c) == std::string_view("invalid"));
    c.mouse.sensitivity = 0;  // save_config_file refuses it after the backup succeeds
    file.save(c);
    const auto result = file.finish();
    CHECK(result && !result->empty());
    CHECK(read_settings(tmp.file() + ".invalid") == before && read_settings(tmp.file()) == before);
}

TEST(play_settings_load_starts_the_writer_before_the_first_change) {
    if (!fs::is_directory("/proc/self/task")) SKIP("No per-process thread list");
    const auto threads = [] {
        std::vector<fs::path> tasks;
        for (const auto& entry : fs::directory_iterator("/proc/self/task")) tasks.push_back(entry.path());
        return tasks;
    };
    SettingsFolder tmp;
    SettingsFile file(tmp.dir);
    auto c = play_defaults();
    const auto before = threads();
    CHECK(file.load(c) == std::string_view("none"));
    const auto after = threads();
    CHECK(std::any_of(after.begin(), after.end(), [&](const auto& task) {
        return std::find(before.begin(), before.end(), task) == before.end();
    }));
    CHECK(!file.finish() && fs::is_empty(tmp.dir));
}

TEST(play_settings_process_alarm_and_termination_stay_on_the_main_thread_after_load) {
    static const auto caller = pthread_self();
    static std::atomic<int> received{0};
    static_assert(decltype(received)::is_always_lock_free);
    struct Restore {
        struct sigaction alarm{}, term{};
        sigset_t mask{};
        ~Restore() {
            pthread_sigmask(SIG_SETMASK, &mask, nullptr);
            sigaction(SIGALRM, &alarm, nullptr);
            sigaction(SIGTERM, &term, nullptr);
        }
    } restore;
    struct sigaction handler{};
    sigemptyset(&handler.sa_mask);
    handler.sa_handler = [](int sig) {
        received.store(pthread_equal(pthread_self(), caller) ? sig : -sig, std::memory_order_relaxed);
    };
    CHECK(sigaction(SIGALRM, &handler, &restore.alarm) == 0);
    CHECK(sigaction(SIGTERM, &handler, &restore.term) == 0);
    sigset_t both;
    sigemptyset(&both);
    for (int sig : {SIGALRM, SIGTERM}) sigaddset(&both, sig);
    CHECK(pthread_sigmask(SIG_UNBLOCK, &both, &restore.mask) == 0);

    SettingsFolder tmp;
    SettingsFile file(tmp.dir, 0ms);
    auto c = player_settings();
    CHECK(file.load(c) == std::string_view("none") && !file.lost());
    for (bool writing : {false, true}) {
        for (int sig : {SIGALRM, SIGTERM}) {
            received = 0;
            if (writing) CHECK(pthread_sigmask(SIG_BLOCK, &both, nullptr) == 0);
            CHECK(::kill(::getpid(), sig) == 0);  // process-directed, unlike raise()
            if (writing) {
                // Give the writer a whole save to take the signal if it can.
                // Otherwise Linux may prefer the main thread even if both are eligible.
                file.save(c);
                std::optional<std::string> result;
                wait_for_settings([&] { return (result = file.result()).has_value(); });
                CHECK(result == "" && received == 0);
                sigset_t pending;
                CHECK(sigpending(&pending) == 0 && sigismember(&pending, sig) == 1);
                CHECK(pthread_sigmask(SIG_UNBLOCK, &both, nullptr) == 0);
            }
            wait_for_settings([] { return received != 0; });
            CHECK(received == sig);
        }
    }
    CHECK(!file.finish());
}

TEST(play_settings_save_with_a_64_kib_default_thread_stack) {
#if defined(__linux__) && defined(__GLIBC__)
    // CTest runs each case in a process of its own. Restore the default for
    // anyone running the whole suite in one process with kbm_tests, too.
    struct Restore {
        pthread_attr_t previous;
        Restore() { CHECK(pthread_getattr_default_np(&previous) == 0); }
        ~Restore() {
            pthread_setattr_default_np(&previous);
            pthread_attr_destroy(&previous);
        }
    } restore;
    pthread_attr_t small;
    CHECK(pthread_getattr_default_np(&small) == 0);
    CHECK(pthread_attr_setstacksize(&small, 64 * 1024) == 0);
    CHECK(pthread_setattr_default_np(&small) == 0);
    CHECK(pthread_attr_destroy(&small) == 0);

    SettingsFolder tmp;
    SettingsFile file(tmp.dir);
    auto c = player_settings();
    CHECK(file.load(c) == std::string_view("none"));
    file.save(c);
    CHECK(file.finish() == "");
    const auto saved = load_config_file(tmp.file());
    CHECK(saved.ok() && saved.config == c);
#else
    SKIP("Changing the default thread stack requires glibc");
#endif
}

TEST(play_settings_a_save_after_shutdown_reports_the_stopped_writer_once) {
    SettingsFolder tmp;
    SettingsFile file(tmp.dir);
    auto c = player_settings();
    CHECK(file.load(c) == std::string_view("none") && !file.finish());
    file.save(c);
    CHECK(file.result() == "writing has stopped");
    CHECK(!file.result() && !file.finish() && fs::is_empty(tmp.dir));
}

TEST(play_settings_finish_gives_a_blocked_disk_two_seconds) {
    SettingsFolder tmp;
    SettingsFile file(tmp.dir, 0ms);
    auto c = player_settings();
    CHECK(file.load(c) == std::string_view("none"));
    // Replace the absent file *after* load. Hold the writer's old-version check
    // at a read with no data, and release it only after finish has returned.
    CHECK(::mkfifo(tmp.file().c_str(), 0600) == 0);
    file.save(c);
    int fd = -1;
    wait_for_settings([&] {
        CHECK(!file.result());
        fd = ::open(tmp.file().c_str(), O_WRONLY | O_NONBLOCK);
        return fd >= 0;
    });
    const auto start = std::chrono::steady_clock::now();
    const auto timeout = file.finish();
    const auto elapsed = std::chrono::steady_clock::now() - start;
    CHECK(::close(fd) == 0);
    // Wait for the detached writer before the folder goes away.
    std::optional<std::string> done;
    wait_for_settings([&] { return (done = file.result()).has_value(); });
    CHECK(done == "" && load_config_file(tmp.file()).config == c);
    CHECK(timeout && !timeout->empty() && elapsed >= 1800ms && elapsed < 3s);
}

TEST(play_settings_hello_reports_the_source_only_when_known) {
    for (const std::string source : {"", "none", "invalid", "console"}) {
        PadTestOptions opt;
        opt.kept_settings = source;
        Session s(std::move(opt));
        const auto hello = s.records("pad_hello");
        CHECK(hello.size() == 1);
        if (source.empty()) CHECK(!hello.front().find("settings"));
        else CHECK(str(hello.front(), "settings") == source);
        s.test->stop("signal", Hid::now);
        s.cleaned();
    }
}

TEST(play_settings_only_accepted_player_changes_are_kept) {
    std::vector<Config> writes;
    PadTestOptions opt;
    opt.keep = [&](const Config& c) { writes.push_back(c); };
    Session s(std::move(opt));
    s.input = R"({"play":1,"id":1,"op":"config","text":"version = 2\n[mouse]\nsensitivity = 3\n"})" "\n"
              R"({"play":1,"id":2,"op":"sensitivity","normal":0,"aim":1})" "\n"
              R"({"play":1,"id":3,"op":"keys","text":"version = 2\n[bindings.gameplay]\npause = none\n"})" "\n";
    s.advance(3 * frame);
    const auto replies = s.records("pad_config");
    CHECK(replies.size() == 3 && writes.empty());
    for (const auto& reply : replies)
        CHECK(field(reply, "ok", Json::Type::Boolean).boolean == (number(reply, "id") == 1));
    s.input = R"({"play":1,"id":4,"op":"sensitivity","normal":2,"aim":0.5})" "\n";
    s.advance(frame);
    CHECK(writes.size() == 1 && writes[0].mouse.sensitivity == 2 && writes[0].mouse.ads_sensitivity == .25);
    s.input = R"({"play":1,"id":5,"op":"keys","text":"version = 2\n[keyboard]\nlayout = compact\neach_vehicle = true\n[bindings.gameplay]\njump = F8\nphone = none\n"})" "\n";
    s.advance(frame);
    CHECK(writes.size() == 2 && writes.back() == player_settings());
    s.test->stop("signal", Hid::now);
    CHECK(writes.size() == 2 && s.records("pad_saved").empty());
}

TEST(play_settings_combined_import_is_accepted_or_refused_in_one_piece) {
    std::vector<Config> writes;
    PadTestOptions opt;
    opt.keep = [&](const Config& c) { writes.push_back(c); };
    Session s(std::move(opt));
    s.input = R"({"play":1,"id":1,"op":"keys","normal":2,"aim":0.5,"text":"version = 2\n[keyboard]\nlayout = compact\neach_vehicle = true\n[bindings.gameplay]\njump = F8\nphone = none\n"})" "\n";
    s.advance(frame);
    CHECK(writes.size() == 1 && writes.front() == player_settings());
    const auto shown = s.records("pad_sensitivity");
    CHECK(shown.size() == 2 && number(shown.back(), "normal") == 2 && number(shown.back(), "aim") == .5);
    s.input = R"({"play":1,"id":2,"op":"keys","normal":3,"text":"version = 2\n"})" "\n"
              R"({"play":1,"id":3,"op":"keys","aim":1,"text":"version = 2\n"})" "\n"
              R"({"play":1,"id":4,"op":"keys","normal":0,"aim":1,"text":"version = 2\n"})" "\n"
              R"({"play":1,"id":5,"op":"keys","normal":3,"aim":1,"text":"version = 2\n[bindings.gameplay]\npause = none\n"})" "\n";
    s.advance(4 * frame);
    const auto replies = s.records("pad_config");
    CHECK(replies.size() == 3 && number(replies[0], "id") == 1 && field(replies[0], "ok", Json::Type::Boolean).boolean);
    CHECK(number(replies[1], "id") == 4 && !field(replies[1], "ok", Json::Type::Boolean).boolean);
    CHECK(number(replies[2], "id") == 5 && !field(replies[2], "ok", Json::Type::Boolean).boolean);
    CHECK(writes.size() == 1 && s.records("pad_keys").size() == 2 && s.records("pad_sensitivity").size() == 2);
    // Inspect the keys still in use via the next sensitivity-only save.
    s.input = R"({"play":1,"id":6,"op":"sensitivity","normal":2,"aim":0.5})" "\n";
    s.advance(frame);
    CHECK(writes.size() == 2 && writes.back() == player_settings());
    // Conversely, a refusal for the keys must leave both sensitivities alone.
    s.input = R"({"play":1,"id":7,"op":"keys","normal":3,"aim":1,"text":"version = 2\n[bindings.gameplay]\npause = none\n"})" "\n"
              R"({"play":1,"id":8,"op":"keys","text":"version = 2\n"})" "\n";
    s.advance(2 * frame);
    CHECK(writes.size() == 3 && writes.back().mouse == player_settings().mouse);
    s.test->stop("signal", Hid::now);
}

TEST(play_settings_pending_disk_write_keeps_eight_ms_reports_and_finishes_before_removed) {
    int writes = 0, finishes = 0;
    std::optional<std::string> ready;
    PadTestOptions opt;
    opt.keep = [&](const Config&) { ++writes; };
    opt.kept = [&](bool last) -> std::optional<std::string> {
        if (last) {
            CHECK(Hid::handle < 0 && Hid::removed == 1);
            ++finishes;
            // The final write times out, then completes while USB is being
            // returned. It must not be announced again after pad_removed.
            ready = "";
            return "the disk did not answer";
        }
        return std::exchange(ready, std::nullopt);
    };
    Session s(std::move(opt));
    s.input = R"({"play":1,"id":1,"op":"sensitivity","normal":2,"aim":0.5})" "\n";
    s.advance(frame);
    CHECK(writes == 1);
    for (int i = 0; i < 500; ++i) {
        const auto before = Hid::inserted;
        CHECK(s.step(frame) && Hid::inserted == before + 1);
    }
    CHECK(s.pad.counters().longest_gap <= frame && s.records("pad_saved").empty() && !finishes);
    ready = "";
    s.advance(80ms);
    const auto first = s.records("pad_saved");
    CHECK(first.size() == 1 && field(first.front(), "ok", Json::Type::Boolean).boolean && str(first.front(), "text").empty());
    s.input = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n"})" "\n";
    s.advance(frame);
    s.input = stop_line;
    CHECK(!s.step());
    s.cleaned();
    const auto saved = s.records("pad_saved");
    CHECK(writes == 2 && finishes == 1 && saved.size() == 2);
    CHECK(!field(saved.back(), "ok", Json::Type::Boolean).boolean && str(saved.back(), "text") == "the disk did not answer");
    CHECK(s.records("pad_removed").size() == 1 && s.output.rfind("pad_saved") < s.output.find("pad_removed"));
}

namespace {
struct PromptMessages {
    bool with_pointer = true;  // off for the owner
    std::vector<std::pair<Time, std::string>> sent, pointers, sensitivities, schemes;
    std::string names;  // the last about the keys in the tab
    PadTestOptions options(Time limit = 0s) {
        PadTestOptions opt;
        opt.limit = limit;
        opt.menu_pointer = with_pointer;
        opt.prompts = [&](const std::string& line) {
            if (line.find("\"op\":\"names\"") != std::string::npos) { names = line; return; }
            if (line.find("\"op\":\"scheme\"") != std::string::npos) { schemes.emplace_back(Hid::now, line); return; }
            auto& out = line.find("\"op\":\"sensitivity\"") != std::string::npos ? sensitivities : line.find("\"op\":\"pointer\"") == std::string::npos ? sent : pointers;
            out.emplace_back(Hid::now, line);
        };
        return opt;
    }
    void shows(Context context, std::optional<Layer> layer = {}, const Config& c = default_config(),
               bool expect_soon = false, bool scrolls = false) const {
        CHECK(!sent.empty());
        const auto layout = candidate_layout();
        PromptListener listener;
        CHECK(listener.take(sent.back().second, sent.back().first));
        CHECK(listener.keys() != PromptListener::Keys{} && listener.keys() == button_keys(c, layout, context, layer));
        CHECK(listener.soon() == expect_soon);
        CHECK(listener.mouse() == layout.mouse_on(context));
        if (context == Context::Gameplay || context == Context::Vehicle) {
            const auto& focus = c.keys(context, Action::FocusMode);
            if (focus.empty()) CHECK(!listener.pair());
            else CHECK(listener.pair() == focus.front().key);
        } else CHECK(!listener.pair());
        if (context == Context::Gameplay && layer == Layer::Aim) {
            const auto& in = c.keys(Layer::Aim, Action::ZoomIn);
            const auto& out = c.keys(Layer::Aim, Action::ZoomOut);
            if (in.empty() || out.empty()) CHECK(!listener.zoom());
            else CHECK(listener.zoom() == std::array{in.front().key, out.front().key});
        } else if (layer == Layer::WeaponWheel) {  // the style of a hat goes up and down, but the game shows left and right
            const auto keys = button_keys(c, layout, context, layer);
            const auto &above = keys[index(PadOutput::Up)], &below = keys[index(PadOutput::Down)];
            CHECK(above && below && listener.zoom() == std::array{above->key, below->key});
            const auto pictures = gfx::button_pictures(listener.keys(), listener.mouse(), listener.wheel(), listener.zoom());
            const auto name = [&](unsigned number) {
                const auto p = std::find_if(pictures.begin(), pictures.end(), [&](const auto& it) { return it.number == number; });
                return p == pictures.end() ? std::string() : p->key;
            };
            CHECK(!name(11).empty() && name(10) == name(11));
        } else CHECK(!listener.zoom());
        if (scrolls) CHECK(listener.wheel() == PadLayout::Stick::Right);
        else CHECK(!listener.wheel());
        if (context == Context::Menu) CHECK(listener.map_keys() == button_keys(c, layout, Context::Map));
        else CHECK(!listener.map_keys());
    }
    void soon(Context context) const { shows(context, {}, default_config(), true); }
    void phone(Context context) const { shows(context, {}, default_config(), false, true); }
    MenuPointer pointer() const {
        CHECK(!pointers.empty());
        PromptListener listener;
        const auto& [when, line] = pointers.back();
        CHECK(!listener.take(line, when));
        const auto at = listener.pointer(when);
        CHECK(at);
        return *at;
    }
    void blank() const {
        CHECK(!sent.empty() && sent.back().second == "{\"prompts\":1,\"op\":\"show\",\"keys\":{}}\n");
    }
    void stopped() const {
        CHECK(!sent.empty() && sent.back().second == "{\"prompts\":1,\"op\":\"stop\"}\n");
        CHECK(std::count_if(sent.begin(), sent.end(), [](const auto& m) { return m.second == prompt_stop; }) == 1);
    }
};
}  // namespace

TEST(play_scheme_starts_with_the_keys_repeats_every_two_seconds_and_restarts_on_a_web_edit) {
    PromptMessages messages;
    Session s(messages.options());
    const auto& sent = messages.schemes;
    auto config = default_config();
    CHECK(sent.size() == 1 && sent.front().first == origin + frame);
    CHECK(sent.front().second == scheme_message(scheme_texts(config)));
    const auto repeat = [&] {
        const auto count = sent.size();
        const auto due = sent.back().first + 2s;
        s.advance(due - Hid::now - frame);
        CHECK(sent.size() == count);
        CHECK(s.step());
        CHECK(sent.size() == count + 1 && sent.back().first == due && sent.back().second == sent[count - 1].second);
    };
    repeat();
    s.advance(400ms);
    s.input = R"({"play":1,"id":1,"op":"keys","text":"version = 2\n[bindings.gameplay]\njump = F8\n"})" "\n";
    CHECK(s.step());
    config.edit(Context::Gameplay, Action::Jump) = {Key::F8};
    CHECK(sent.size() == 3 && sent.back().first == Hid::now && sent.back().second == scheme_message(scheme_texts(config)));
    repeat();
}

TEST(play_scheme_without_prompts_sends_nothing_to_the_play_client) {
    Session s;
    s.input = R"({"play":1,"id":1,"op":"keys","text":"version = 2\n[bindings.gameplay]\njump = F8\n"})" "\n";
    s.advance(2100ms);
    CHECK(s.output.find("\"op\":\"scheme\"") == std::string::npos);
}

TEST(play_prompts_repeat_at_half_a_second_and_update_on_context_layer_and_key_changes) {
    PromptMessages messages;
    Session s(messages.options());
    CHECK(messages.sent.size() == 1);
    messages.shows(Context::Menu);
    for (std::size_t n = 1; n <= 3; ++n) {
        const auto last = messages.sent.back().first;
        while (Hid::now + frame < last + 500ms) CHECK(s.step());
        CHECK(messages.sent.size() == n);
        CHECK(s.step());
        CHECK(messages.sent.size() == n + 1 && messages.sent.back().first - last < 500ms + frame);
        messages.shows(Context::Menu);
    }
    const auto switched = Hid::now;
    s.choose(f2);
    s.advance(64ms);
    CHECK(messages.sent.size() == 5 && messages.sent.back().first - switched < 50ms + frame);
    messages.shows(Context::Gameplay);
    const auto rebound = Hid::now;
    s.input = R"({"play":1,"id":1,"op":"keys","text":"version = 2\n[bindings.gameplay]\njump = F8\n"})" "\n";
    s.advance(64ms);
    auto changed = default_config();
    changed.edit(Context::Gameplay, Action::Jump) = {Key::F8};
    CHECK(messages.sent.size() == 6 && messages.sent.back().first - rebound < 50ms + frame);
    messages.shows(Context::Gameplay, {}, changed);
    s.keys(tab);
    s.advance(320ms);
    CHECK(messages.sent.size() == 7);
    messages.shows(Context::Gameplay, Layer::WeaponWheel, changed);
    s.keys();
    s.advance(80ms);
    CHECK(messages.sent.size() == 8);
    messages.shows(Context::Gameplay, {}, changed);
    s.keys(f10);
    CHECK(!s.step());
    s.cleaned();
    messages.stopped();
}

TEST(play_prompts_keep_the_first_layer_and_survive_unconfirmed_frames) {
    PromptMessages messages;
    Session s(messages.options());
    s.engage(Activity::Radio);
    messages.shows(Context::Vehicle, Layer::Radio);
    s.pointer(2);  // the categories in front of the radio
    s.advance(120ms);
    const auto live = s.records("pad_live").back();
    CHECK(has(live, "layers", "radio") && has(live, "layers", "radio_categories"));
    messages.shows(Context::Vehicle, Layer::Radio);
    s.pointer();
    s.advance(120ms);
    messages.shows(Context::Vehicle, Layer::Radio);
    s.keys();
    s.advance(120ms);
    messages.shows(Context::Vehicle);
    Hid::refuse_insert = EIO;
    s.advance(64ms);
    CHECK(s.pad.counters().failed > 0);
    messages.shows(Context::Vehicle);
    Hid::refuse_insert = 0;
    s.advance(64ms);
    messages.shows(Context::Vehicle);
    s.input = stop_line;
    CHECK(!s.step());
    messages.stopped();
}

TEST(play_prompts_keep_the_last_keys_for_one_second_of_unknown_context) {
    PromptMessages messages;
    Reported game;
    game.facts.in_vehicle = true;
    auto opt = messages.options();
    opt.facts = &game;
    Session s(std::move(opt));
    s.advance(200ms);
    messages.shows(Context::Vehicle);  // no menu came before it
    game.known = false;
    s.advance(960ms);
    messages.shows(Context::Vehicle);
    s.advance(120ms);
    messages.blank();
    game.known = true;
    s.advance(200ms);
    messages.shows(Context::Vehicle);
    s.test->stop("signal", Hid::now);
    messages.stopped();
}

TEST(play_prompts_zero_limit_lasts_hours_until_f10) {
    PromptMessages messages;
    Session s(messages.options());
    CHECK(number(s.records("pad_hello").front(), "seconds") == 0);
    CHECK(number(s.records("hello").front(), "seconds") == 0);
    for (int hour = 0; hour < 3; ++hour) {
        // Sample the clock once a second here. The cadence test uses every frame.
        s.advance(1h, 1s);
        CHECK(Hid::handle >= 0 && Hid::removed == 0);
        messages.shows(Context::Menu);
        s.output.clear();
    }
    s.engage(Activity::Drive);
    messages.shows(Context::Vehicle);
    s.keys(f10);
    CHECK(!s.step());
    s.cleaned();
    messages.stopped();
    CHECK(str(s.records("pad_end").back(), "reason") == "f10");
}

TEST(play_prompts_timed_runs_stop_at_180_and_600_seconds) {
    for (const auto limit : {180s, 600s}) {
        PromptMessages messages;
        Session s(messages.options(limit));
        CHECK(number(s.records("pad_hello").front(), "seconds") == static_cast<double>(limit.count()));
        s.advance(origin + limit - Hid::now - 1ms, 1s);
        CHECK(Hid::handle >= 0 && !s.step(1ms));
        s.cleaned();
        messages.stopped();
        CHECK(messages.sent.back().first == origin + limit);
        CHECK(str(s.records("end").back(), "reason") == "time");
    }
}

namespace {
// The prompts program can answer on any pad frame. Keep the two directions independent.
struct MapPlay {
    OnlyCamera camera;
    PromptMessages keys;
    std::string reply;
    Session s;
    PadTestOptions options() {
        auto opt = keys.options();
        opt.facts = &camera;
        opt.from_prompts = [&] { return std::exchange(reply, {}); };
        return opt;
    }
    explicit MapPlay(Context play = Context::Gameplay) : s(options()) {
        camera.vehicle = play == Context::Vehicle;
        s.advance(120ms);
        CHECK(in(play));  // by itself
        s.choose(f6);  // from here on F1 to F5 work too
        CHECK(in(play));
    }
    void pause() {
        camera.running = false;
        s.advance(120ms);
        CHECK(in(Context::Menu));
    }
    bool in(Context expected, std::string_view from = "simulated") const {
        const auto last = s.records("pad_context").back();
        return str(last, "context") == context_id(expected) && str(last, "context_from") == from;
    }
    void hear(std::string message, Time duration = 120ms) {
        reply = std::move(message);
        s.advance(duration);
        CHECK(reply.empty());
    }
    Time back(Byte key = esc) {
        s.keys(key);
        CHECK(s.step() && Hid::report.buttons == circle_button);
        s.keys();
        return Hid::now;
    }
    void wheel(Byte notches, Byte buttons = 0) {
        s.mouse.waiting[0x81].push_back({buttons, 0, 0, notches, 0, 0, 0, 0});
        CHECK(s.step());
    }
};
}  // namespace
TEST(play_sensitivity_from_the_games_settings_is_used_told_and_kept) {
    MapPlay m;
    std::vector<Config> kept;
    auto opt = m.options();
    opt.config = play_defaults();
    opt.keep = [&](const Config& c) { kept.push_back(c); };
    Session s(opt);
    s.advance(1200ms);
    const auto said = [&] { CHECK(!m.keys.sensitivities.empty()); const auto v = read_sensitivity(m.keys.sensitivities.back().second); CHECK(v && v->normal && v->aim); return Sensitivity{*v->normal, *v->aim}; };
    CHECK(std::abs(said().normal - 1.7) < 1e-9 && std::abs(said().aim - 1.2) < 1e-9 && m.keys.sensitivities.size() >= 2);  // repeated
    const auto hear = [&](const std::string& message) { m.reply = message; s.advance(20ms); CHECK(m.reply.empty()); };
    const auto before = s.records("pad_sensitivity").size();
    hear(prompt_sensitivity(Sensitivity{1.75, 1.2}));
    CHECK(std::abs(said().normal - 1.75) < 1e-9 && std::abs(said().aim - 1.2) < 1e-9);  // at once, and aiming is as it was
    CHECK(s.records("pad_sensitivity").size() == before + 1 && kept.size() == 1 && std::abs(kept[0].mouse.sensitivity - 1.75) < 1e-9);
    hear(prompt_sensitivity(Sensitivity{1.75, 1.2}));  // asked for again before the answer arrived
    CHECK(kept.size() == 1);
    const auto answers = m.keys.sensitivities.size();
    hear(prompt_sensitivity(SensitivityWish{1.75, {}}));
    CHECK(kept.size() == 1 && m.keys.sensitivities.size() > answers);  // answered all the same
    for (const auto* bad : {R"({"prompts":1,"op":"sensitivity","normal":0.05,"aim":1})", R"({"prompts":1,"op":"sensitivity","normal":1,"aim":5.01})", R"({"prompts":1,"op":"sensitivity","normal":"2","aim":1})",
                            R"({"prompts":2,"op":"sensitivity","normal":2,"aim":1})", R"({"prompts":1,"op":"sensitivity"})", R"({"prompts":1,"op":"sensitivity",)"})
        hear(std::string(bad) + "\n");
    CHECK(kept.size() == 1 && std::abs(said().normal - 1.75) < 1e-9);
    PromptListener listener;
    CHECK(!listener.take(prompt_sensitivity(Sensitivity{2, 3}), 1s) && listener.sensitivity() && listener.sensitivity()->is == Sensitivity{2, 3} && !listener.linked());
    hear(prompt_sensitivity(SensitivityWish{{}, 3.0}));
    CHECK(kept.size() == 2 && std::abs(said().normal - 1.75) < 1e-9 && std::abs(said().aim - 3) < 1e-9);
}

TEST(pointer_menu_entry_movement_dpad_f7_and_repeats) {
    MapPlay p;
    p.s.advance(500ms);
    p.keys.pointers.clear();
    p.pause();
    auto& sent = p.keys.pointers;
    CHECK(sent.size() == 1 && p.keys.pointer() == MenuPointer{960, 540, false, 0});
    const auto start = sent.back().first;
    p.s.advance(start + 496ms - Hid::now);
    CHECK(sent.size() == 1);
    CHECK(p.s.step() && sent.size() == 2 && sent.back().first == start + 504ms);
    CHECK(sent.back().second == sent.front().second);
    p.s.pointer(0, 20, 10);
    CHECK(p.s.step() && sent.size() == 3);
    CHECK(p.keys.pointer() == MenuPointer{980, 550, true, 0});
    p.s.advance(496ms);
    CHECK(sent.size() == 3);
    CHECK(p.s.step() && sent.size() == 4 && sent[2].second == sent[3].second);
    for (Byte arrow : {Byte{0x4f}, Byte{0x50}, Byte{0x51}, Byte{0x52}}) {
        p.s.keys(arrow);
        CHECK(p.s.step() && !p.keys.pointer().shown);
        p.s.keys();
        p.s.advance(64ms);
        CHECK(!p.keys.pointer().shown);
        p.s.pointer(0, 1);
        CHECK(p.s.step() && p.keys.pointer().shown);
    }
    p.s.keys(0x52);
    p.s.pointer(0, 10);
    CHECK(p.s.step() && !p.keys.pointer().shown);  // the D-pad wins on the same frame
    p.s.keys();
    p.s.advance(64ms);
    p.s.keys(f7);
    p.s.advance(120ms);
    CHECK(p.keys.pointer() == MenuPointer{994, 550, true, 1});
    p.s.keys();
    CHECK(p.s.step());
    p.s.choose(f7);
    CHECK(p.keys.pointer() == MenuPointer{994, 550, true, 2});
    p.s.keys(f2, f7);  // abandoned as the player leaves
    CHECK(p.s.step());
    p.s.keys();
    p.s.advance(320ms);
    p.s.choose(f1);
    CHECK(p.keys.pointer() == MenuPointer{960, 540, false, 2});
}

TEST(pointer_f7_respects_a_binding_even_outside_the_menu) {
    for (bool menu : {true, false}) {
        PromptMessages messages;
        auto opt = messages.options();
        if (menu) opt.config.edit(Context::Menu, Action::Select) = {Key::F7};
        else opt.config.edit(Context::Gameplay, Action::Jump) = {Key::F7};
        Session s(std::move(opt));
        s.choose(f1);
        s.keys(f7);
        s.advance(80ms);
        CHECK(messages.pointer() == MenuPointer{960, 540, false, 0});
        CHECK(Hid::report.buttons == (menu ? cross : 0));
    }
}

TEST(pointer_three_goodbyes_and_no_positions_in_map_unknown_or_play) {
    for (bool map : {true, false}) {
        MapPlay p;
        p.pause();
        p.s.pointer(0, 12);
        CHECK(p.s.step() && p.keys.pointer().shown);
        auto& sent = p.keys.pointers;
        sent.clear();
        if (map) {
            p.hear(prompt_map_open);
            CHECK(p.in(Context::Map));
        } else {
            p.camera.running = true;
            CHECK(p.s.step());
            CHECK(str(p.s.records("pad_context").back(), "no_context") == "settling");
        }
        CHECK(!sent.empty() && sent.front().second == "{\"prompts\":1,\"op\":\"pointer\"}\n");
        p.s.pointer(0, 20, 10);
        p.s.choose(f7);
        p.s.advance(1s);
        CHECK(p.in(map ? Context::Map : Context::Gameplay));
        CHECK(sent.size() == 3);
        for (std::size_t i = 1; i < sent.size(); ++i) {
            CHECK(sent[i].second == sent.front().second);
            CHECK(sent[i].first - sent[i - 1].first == 104ms);  // first 8 ms pad frame at or after 100 ms
        }
    }
}

TEST(pointer_drawn_leaves_keyboard_confirm_and_swallows_the_whole_click) {
    MapPlay p;
    p.pause();
    p.s.pointer(0, 10);
    p.hear(prompt_pointer_drawn);
    CHECK(p.keys.pointer().shown);
    p.s.pointer(1);
    p.s.advance(120ms);
    CHECK(!Hid::report.buttons);
    for (Byte key : {Byte{0x28}, Byte{0x2c}}) {  // Enter, Space
        p.s.keys(key);
        CHECK(p.s.step() && Hid::report.buttons == cross);
        p.s.keys();
        p.s.advance(80ms);
        CHECK(!Hid::report.buttons);
    }
    p.s.keys(0x52);
    CHECK(p.s.step() && Hid::report.buttons == up && !p.keys.pointer().shown);
    p.s.keys();
    p.s.advance(80ms);
    CHECK(!Hid::report.buttons);
    p.s.pointer();
    expect_idle(p.s, 10);
    p.s.pointer(1);
    CHECK(p.s.step() && Hid::report.buttons == cross);
}

namespace {
// A list of rows, as the program for the prompts and the game would treat it.
struct ClickedList {
    MapPlay p;
    int chosen = 0, wanted = 0, moves_after = 5, downs = 0, ups = 0, crosses = 0, crossed_on = -1, last = 9;
    bool answers = true, stuck = false;
    unsigned before = 0;
    std::vector<std::pair<int, int>> waiting;  // frames until the game shows a press, and which
    ClickedList() {
        p.pause();
        p.s.pointer(0, 10);
        p.hear(prompt_pointer_drawn);
        p.s.pointer();
        CHECK(p.keys.pointer().shown);
    }
    void frame_on() {
        const auto to = p.keys.pointers.empty() ? std::nullopt : std::optional(p.keys.pointer());
        if (to && to->click && answers) {
            using W = RowAnswer::Way;
            p.hear(prompt_row({to->click->id, to->click->step, wanted < 0 ? W::None : wanted > chosen ? W::Down : wanted < chosen ? W::Up : W::Here, static_cast<std::uint32_t>(chosen + 1)}), frame);
        } else p.hear(prompt_pointer_drawn, frame);
        const auto now = Hid::report.buttons;
        const auto pressed = now & ~before;
        before = now;
        if (pressed & down) { ++downs; if (!stuck) waiting.emplace_back(moves_after, 1); }
        if (pressed & up) { ++ups; if (!stuck) waiting.emplace_back(moves_after, -1); }
        if (pressed & cross) { ++crosses; crossed_on = chosen; }
        for (auto& one : waiting) if (!--one.first) chosen = std::clamp(chosen + one.second, 0, last);
        std::erase_if(waiting, [](const auto& one) { return one.first <= 0; });
    }
    void go(int frames) { for (int i = 0; i < frames; ++i) frame_on(); }
    void click() { p.s.pointer(1); go(8); p.s.pointer(); }
    std::string result() { const auto all = p.s.records("pad_click"); return all.empty() ? "" : str(all.back(), "result"); }
};
}  // namespace

TEST(click_goes_to_the_row_and_confirms_only_there) {
    for (const int after : {1, 5, 12}) {
        ClickedList l;
        l.moves_after = after;
        l.wanted = 4;
        l.click();
        l.go(200);
        CHECK(l.downs == 4 && !l.ups && l.crosses == 1 && l.crossed_on == 4 && l.result() == "done");
        CHECK(l.p.keys.pointer().shown && !l.p.keys.pointer().click);
        l.wanted = 1;
        l.click();
        l.go(200);
        CHECK(l.ups == 3 && l.crosses == 2 && l.crossed_on == 1);
        l.click();  // already chosen
        l.go(30);
        CHECK(l.crosses == 3 && l.ups == 3 && l.downs == 4 && !Hid::report.buttons);
    }
}
TEST(click_on_nothing_without_an_answer_or_a_list_that_does_not_move_never_confirms) {
    {
        ClickedList l;
        l.wanted = -1;
        l.click();
        l.go(60);
        CHECK(!l.crosses && !l.downs && l.result() == "nothing");
    }
    {
        ClickedList l;
        l.answers = false;
        l.wanted = 3;
        l.click();
        l.go(300);
        CHECK(!l.crosses && !l.downs && l.result() == "no_answer");
    }
    {
        ClickedList l;
        l.stuck = true;
        l.wanted = 3;
        l.click();
        l.go(300);
        CHECK(!l.crosses && l.downs == 2 && l.result() == "stuck");
    }
}
TEST(click_ends_with_a_key_and_the_next_click_takes_over) {
    ClickedList l;
    l.wanted = 9;
    l.click();
    l.go(20);
    CHECK(l.downs >= 1 && l.downs < 6);
    l.wanted = 0;
    l.click();
    l.go(200);
    CHECK(l.crosses == 1 && l.crossed_on == 0);
    l.wanted = 9;
    l.click();
    l.go(20);
    l.p.s.keys(0x52);
    l.go(10);
    l.p.s.keys();
    l.go(200);
    CHECK(l.crosses == 1 && l.result() == "keys" && !l.p.keys.pointer().shown);
}
TEST(pointer_is_off_unless_asked_for_and_menus_are_as_before) {
    PromptMessages messages;
    messages.with_pointer = false;
    Session s(messages.options());
    s.pointer(0, 40);
    s.advance(16ms);
    CHECK(Hid::report.right_x > 128);  // the mouse still moves the right stick
    s.pointer();
    s.keys(f7);
    s.advance(300ms);
    s.keys();
    s.pointer(1);
    CHECK(s.step() && Hid::report.buttons == cross);
    s.pointer();
    s.advance(100ms);
    s.mouse.waiting[0x81].push_back({0, 0, 0, 1, 0, 0, 0, 0});
    for (int i = 0; i < 20; ++i) { s.advance(frame); CHECK(!(Hid::report.buttons & (up | down))); }
    CHECK(messages.pointers.empty() && s.records("pad_click").empty());
}
TEST(click_right_after_a_movement_is_where_the_pointer_was_then) {
    ClickedList l;
    l.answers = false;
    const auto from = l.p.keys.pointer();
    l.p.s.pointer(0, 100);
    CHECK(l.p.s.step(1ms));
    l.p.s.pointer(1);
    CHECK(l.p.s.step(1ms));  // both between two frames for the controller
    l.go(2);
    const auto to = l.p.keys.pointer();
    CHECK(to.click && to.click->x == to.x && to.x > from.x + 50);
    l.p.s.keys(f7);
    l.go(2);
    CHECK(!l.p.keys.pointer().click && l.result() == "keys");
}
TEST(click_waiting_for_an_answer_ends_when_the_guard_steps_in) {
    ClickedList l;
    l.answers = false;
    l.click();
    const auto at = l.p.keys.pointer().click;
    CHECK(at);
    l.p.s.step(110ms);  // the frame comes too late, so the controller gets a neutral one
    l.p.hear(prompt_row({at->id, at->step, RowAnswer::Way::Here, 1}), frame);
    for (int i = 0; i < 20; ++i) { CHECK(!Hid::report.buttons); l.go(1); }
    CHECK(l.result() == "interrupted");
}
TEST(click_held_holds_cross_and_the_wheel_goes_a_row_for_each_step) {
    ClickedList l;
    l.wanted = 0;
    l.p.s.pointer(1);
    l.go(40);
    CHECK(l.crosses == 1 && Hid::report.buttons == cross);
    l.p.s.pointer();
    l.go(10);
    CHECK(!Hid::report.buttons);
    l.p.wheel(static_cast<Byte>(-3));
    l.go(60);
    CHECK(l.downs == 3 && !l.ups && l.chosen == 3 && l.p.keys.pointer().shown);
    l.p.wheel(1);
    l.go(30);
    CHECK(l.downs == 3 && l.ups == 1 && l.crosses == 1 && !Hid::report.buttons);
}

TEST(pointer_middle_button_moves_the_menu_stick_and_keeps_the_cursor_still) {
    MapPlay p;
    p.pause();
    p.s.pointer(0, 12);
    p.hear(prompt_pointer_drawn, 160ms);
    p.s.pointer(0, 48, 20);
    CHECK(p.s.step() && Hid::report.right_x == 128 && Hid::report.right_y == 128);
    const auto before = p.keys.pointer();
    CHECK(before == MenuPointer{1020, 560, true, 0});
    p.s.pointer(4);
    CHECK(p.s.step(1ms));  // middle button went down between pad frames
    p.s.pointer(4, 60);
    CHECK(p.s.step(7ms) && Hid::report.right_x > 128 && p.keys.pointer() == before);
    p.s.pointer();
    CHECK(p.s.step(1ms));
    p.s.pointer(0, 30);
    CHECK(p.s.step(7ms) && Hid::report.right_x == 128);
    CHECK(p.keys.pointer() == MenuPointer{1050, 560, true, 0});
}

TEST(pointer_left_click_and_stick_return_when_the_icon_program_stops_answering) {
    for (bool reply : {false, true}) {
        MapPlay p;
        p.pause();
        p.hear(prompt_pointer_away, frame);
        p.s.pointer(0, 10);
        CHECK(p.s.step() && p.keys.pointer().shown);
        if (reply) p.hear(prompt_pointer_drawn, frame);
        const auto start = Hid::now;
        p.s.advance(reply ? 1184ms : 488ms);
        p.s.pointer(1, 12);
        CHECK(p.s.step() && !Hid::report.buttons && Hid::report.right_x == 128);
        p.s.pointer();
        CHECK(p.s.step() && Hid::now == start + (reply ? 1200ms : 504ms));
        p.s.pointer(1, 36);
        CHECK(p.s.step() && Hid::report.buttons == cross && Hid::report.right_x > 128);
    }
}

TEST(pointer_without_program_or_with_older_program_never_takes_the_mouse) {
    for (bool linked : {true, false}) {
        PromptMessages messages;
        auto opt = messages.options();
        if (!linked) opt.prompts = {};
        Session s(std::move(opt));
        s.choose(f1);
        s.pointer(0, 36);
        CHECK(s.step() && Hid::report.right_x > 128);
        if (linked) CHECK(messages.pointer().shown);
        s.pointer(1, 25);
        CHECK(s.step() && Hid::report.buttons == cross && Hid::report.right_x > 128);
    }
}

TEST(pointer_missing_once_does_not_take_another_half_second_until_drawn) {
    MapPlay p;
    p.pause();
    p.hear(prompt_pointer_away, frame);
    p.s.pointer(0, 12);
    p.s.advance(560ms);
    p.s.choose(0x52);
    p.s.advance(80ms);
    CHECK(!p.keys.pointer().shown);
    p.hear(prompt_pointer_away, frame);
    p.s.pointer(0, 12);
    CHECK(p.s.step() && p.keys.pointer().shown);
    p.s.pointer(1, 16);
    CHECK(p.s.step() && Hid::report.buttons == cross && Hid::report.right_x > 128);
    p.s.pointer();
    p.hear(prompt_pointer_drawn, 120ms);
    p.s.pointer(1, 16);
    CHECK(p.s.step() && Hid::neutral());
}

TEST(focus_pair_follows_the_first_key_for_each_context_and_disappears_when_unbound) {
    PromptMessages messages;
    auto options = messages.options();
    auto& config = options.config;
    config.edit(Context::Gameplay, Action::FocusMode) = {Key::J, Key::K};
    config.edit(Context::Vehicle, Action::FocusMode) = {Key::L};
    Session s(options);
    s.choose(f2);
    messages.shows(Context::Gameplay, {}, config);
    s.choose(f3);
    messages.shows(Context::Vehicle, {}, config);
    s.input = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.vehicle]\nfocus_mode = none\n"})" "\n";
    s.advance(120ms);
    config.edit(Context::Vehicle, Action::FocusMode).clear();
    messages.shows(Context::Vehicle, {}, config);
    CHECK(messages.sent.back().second.find("\"pair\"") == std::string::npos);
}

TEST(repair_shop_needs_a_fresh_open_after_driving_and_pedals_are_clear) {
    for (const auto pedal : {w, Byte{0x16}}) {
        MapPlay p(Context::Vehicle);
        p.s.advance(1s);
        p.hear(prompt_shop_open, 600ms);  // heard before the first 1500 ms of driving ended
        CHECK(p.in(Context::Vehicle));
        p.s.keys(pedal);
        p.hear(prompt_shop_open, 120ms);
        CHECK(p.in(Context::Vehicle) && Hid::report.buttons == (pedal == w ? r2 : l2_button));
        p.s.keys();
        p.s.advance(160ms);
        CHECK(p.in(Context::Vehicle) && Hid::neutral());
        p.hear(prompt_shop_open);
        CHECK(p.in(Context::Menu));
        p.keys.shows(Context::Menu);
        p.back();
        p.s.advance(360ms);
        p.keys.shows(Context::Menu);
        p.s.keys(w);
        p.s.advance(80ms);
        CHECK(Hid::report.buttons == up);
        p.hear(prompt_shop_closed);
        CHECK(p.in(Context::Vehicle) && Hid::neutral());
        p.s.keys();
        p.s.advance(80ms);
        p.s.keys(w);
        CHECK(p.s.step() && Hid::report.buttons == r2);
        const auto seen = p.s.records("pad_sees");
        CHECK(seen.size() == 2 && field(seen.front(), "shop", Json::Type::Boolean).boolean && !field(seen.back(), "shop", Json::Type::Boolean).boolean);
    }
}

namespace {
// A wardrobe on foot: the camera goes on, and its page has L1 and R1.
struct Wardrobe : MapPlay {
    Wardrobe() { s.advance(1600ms); }
    void open() { hear(prompt_shop_tabs); CHECK(in(Context::Menu)); }
    unsigned press(Byte key) {
        s.keys(key); s.advance(64ms);
        const auto had = Hid::report.buttons;
        s.keys(); s.advance(64ms);
        CHECK(Hid::neutral());
        return had;
    }
};
}  // namespace
TEST(wardrobe_on_foot_has_the_keys_of_a_menu) {
    Wardrobe p;
    CHECK(p.press(q) == r1 && p.press(esc) == options);  // as it is while walking
    p.s.advance(1200ms);
    p.open();
    p.keys.shows(Context::Menu);
    for (const auto& [key, button] : std::initializer_list<std::pair<Byte, unsigned>>{{w, up}, {0x16, down}, {0x04, left}, {0x07, right}, {0x52, up}, {0x51, down},
             {0x28, cross}, {0x2c, cross}, {q, l1}, {0x08, r1}, {0x2a, circle_button}, {0x15, square_button}}) {
        p.hear(prompt_shop_tabs, 16ms);
        CHECK(p.press(key) == button && p.in(Context::Menu));
    }
    p.hear(prompt_shop_tabs, 16ms);
    p.s.pointer(0, 40); p.s.advance(16ms);
    CHECK(Hid::report.right_x > 128);  // the mouse turns the character
    p.s.pointer(); p.s.advance(200ms);
    p.hear(prompt_shop_tabs, 16ms);
    CHECK(p.press(esc) == circle_button);  // back, not the pause menu
    p.hear(prompt_shop_closed);
    CHECK(p.in(Context::Gameplay));
    p.s.keys(w); p.s.advance(64ms);
    CHECK(Hid::report.left_y == 0 && !Hid::report.buttons);
}
TEST(wardrobe_next_page_is_there_at_once) {
    Wardrobe p;
    p.open();
    p.hear(prompt_shop_closed, 80ms);
    CHECK(p.in(Context::Gameplay));
    p.hear(prompt_shop_tabs, 80ms);  // no waiting between two pages of the same shop
    CHECK(p.in(Context::Menu));
}
TEST(wardrobe_keys_that_are_held_do_not_go_on_in_it_or_after_it) {
    Wardrobe p;
    p.s.keys(w); p.s.advance(120ms); CHECK(Hid::report.left_y == 0);
    p.open();
    CHECK(Hid::neutral());
    p.s.keys(); p.s.advance(32ms);
    p.s.keys(w); p.s.advance(32ms); CHECK(Hid::report.buttons == up);
    p.hear(prompt_shop_closed);
    CHECK(p.in(Context::Gameplay) && !Hid::report.buttons && Hid::report.left_y == 0);  // walking goes on, as after every menu
}
TEST(wardrobe_never_begins_while_aiming_or_shooting_or_right_after_a_menu) {
    for (const Byte button : {Byte{1}, Byte{2}}) {
        Wardrobe p;
        p.s.pointer(button); p.s.advance(80ms);
        for (int i = 0; i < 4; ++i) { p.hear(prompt_shop_tabs, 480ms); CHECK(p.in(Context::Gameplay)); }
        CHECK(Hid::report.buttons & (button == 1 ? r2 : l2_button));
        p.s.pointer(); p.s.advance(80ms);
        CHECK(p.in(Context::Gameplay));  // it may be the pause between two shots
        p.s.advance(200ms);
        CHECK(p.in(Context::Menu));  // without waiting until it is said again
    }
    {
        Wardrobe p;  // both in the same moment
        p.reply = prompt_shop_tabs;
        p.s.pointer(2);
        p.s.advance(160ms);
        CHECK(p.in(Context::Gameplay) && (Hid::report.buttons & l2_button));
    }
    {
        Wardrobe p;
        p.pause();
        p.camera.running = true;
        p.s.advance(200ms);
        p.hear(prompt_shop_tabs, 800ms);
        CHECK(p.in(Context::Gameplay));
        p.s.advance(600ms);
        p.open();
    }
}
TEST(wardrobe_on_foot_needs_the_tabs_and_ends_when_nobody_says_it_any_more) {
    Wardrobe p;
    p.hear(prompt_shop_open);  // a list without them
    CHECK(p.in(Context::Gameplay));
    p.open();
    p.s.advance(1300ms);
    CHECK(p.in(Context::Gameplay));
    p.open();
    p.hear(prompt_shop_open);
    CHECK(p.in(Context::Gameplay));
    p.open();
    p.s.choose(f2);
    CHECK(p.in(Context::Gameplay, "player"));  // F6 and F2 always get the player out
}
TEST(wardrobe_can_be_paused_and_is_there_again) {
    Wardrobe p;
    p.open();
    p.camera.running = false;  // paused with P
    p.hear(prompt_shop_closed);
    CHECK(p.in(Context::Menu));
    p.s.advance(10s);
    p.s.keys(w);  // held on the way back
    p.camera.running = true;
    p.s.advance(40ms);
    p.hear(prompt_shop_tabs, 80ms);
    CHECK(p.in(Context::Menu));  // at once, not after the 1.5 s that keep a menu that fades from being a shop
    p.s.keys(); p.s.advance(32ms);
    CHECK(p.press(w) == up);
    p.hear(prompt_shop_closed);
    CHECK(p.in(Context::Gameplay));
}
TEST(wardrobe_paused_and_gone_after_it_is_walking) {
    Wardrobe p;
    p.open();
    p.camera.running = false;
    p.hear(prompt_shop_closed);
    p.camera.running = true;
    p.s.advance(1700ms);
    CHECK(p.in(Context::Gameplay));
    p.s.pointer(2); p.s.advance(80ms);
    p.hear(prompt_shop_tabs);
    CHECK(p.in(Context::Gameplay));  // from here on as if nothing had been
}
TEST(repair_shop_paused_inside_is_there_again_with_a_key_held) {
    MapPlay p(Context::Vehicle);
    p.s.advance(1600ms);
    p.hear(prompt_shop_open);
    CHECK(p.in(Context::Menu));
    p.camera.running = false;
    p.hear(prompt_shop_closed);
    p.s.keys(w);
    p.camera.running = true;
    p.s.advance(40ms);
    p.hear(prompt_shop_open, 80ms);
    CHECK(p.in(Context::Menu) && !Hid::report.buttons);
}
TEST(wardrobe_that_is_open_ends_when_the_player_gets_into_a_car_or_out) {
    for (const bool sits : {false, true}) {
        MapPlay p(sits ? Context::Vehicle : Context::Gameplay);
        p.s.advance(1600ms);
        p.hear(prompt_shop_tabs);
        CHECK(p.in(Context::Menu));
        p.camera.vehicle = !sits;
        p.s.advance(200ms);
        CHECK(p.in(sits ? Context::Gameplay : Context::Vehicle));
        p.hear(prompt_shop_tabs);
        CHECK(p.in(sits ? Context::Gameplay : Context::Vehicle));
    }
}
TEST(wardrobe_never_begins_while_a_wheel_is_held_open) {
    for (const auto& [play, key] : {std::pair{Context::Gameplay, Byte{0x2b}}, std::pair{Context::Vehicle, q}}) {
        MapPlay p(play);
        p.s.advance(1600ms);
        p.s.keys(key); p.s.advance(520ms);
        const auto held = Hid::report.buttons;
        CHECK(held & (l1 | left));
        for (int i = 0; i < 3; ++i) { p.hear(prompt_shop_tabs, 480ms); CHECK(p.in(play) && Hid::report.buttons == held); }
    }
}
TEST(wardrobe_pages_with_left_and_right_are_no_scope) {
    Wardrobe p;
    p.open();
    p.hear(prompt_scope_there);
    CHECK(!field(p.s.records("pad_sees").back(), "scope", Json::Type::Boolean).boolean);
}
TEST(wardrobe_page_from_before_does_not_carry_over_into_a_car) {
    Wardrobe p;
    p.camera.vehicle = true;
    p.s.advance(200ms);
    p.hear(prompt_shop_tabs, 400ms);
    CHECK(p.in(Context::Vehicle));  // first 1.5 s of driving, as before
}

namespace {
constexpr unsigned triangle_button = 0x1000;
struct Counter : Wardrobe {  // a plain list on foot: Cross and Circle, no tabs
    void ask(Byte key = 0x09) { CHECK(press(key) == (key == 0x09 ? triangle_button : square_button)); }
    void list() { hear(prompt_list_open, 80ms); }
};
}  // namespace
TEST(counter_list_after_triangle_or_square_has_the_keys_of_a_menu) {
    for (const Byte key : {Byte{0x09}, Byte{0x15}}) {
        Counter p;
        p.ask(key);
        p.s.advance(900ms);
        p.list();
        CHECK(p.in(Context::Menu));
        p.keys.shows(Context::Menu);
        for (const auto& [k, button] : std::initializer_list<std::pair<Byte, unsigned>>{{w, up}, {0x16, down}, {0x51, down}, {0x28, cross}, {0x2c, cross}}) {
            p.list();
            CHECK(p.press(k) == button && p.in(Context::Menu));
        }
        p.list();
        CHECK(p.press(esc) == circle_button);
        p.hear(prompt_list_closed);
        CHECK(p.in(Context::Gameplay));
        p.s.keys(w); p.s.advance(64ms);
        CHECK(Hid::report.left_y == 0 && !Hid::report.buttons);
    }
}
TEST(counter_next_list_of_the_same_place_needs_no_new_triangle_but_a_later_one_does) {
    Counter p;
    p.ask();
    p.list();
    CHECK(p.in(Context::Menu));
    p.s.advance(1s); p.list(); p.s.advance(1s); p.list(); p.s.advance(1s); p.list(); p.s.advance(1s); p.list(); p.s.advance(1s); p.list();
    CHECK(p.in(Context::Menu));  // however long the player looks
    p.hear(prompt_list_closed, 800ms);
    CHECK(p.in(Context::Gameplay));
    p.list();
    CHECK(p.in(Context::Menu));
    p.hear(prompt_list_closed, 2500ms);
    p.list();
    CHECK(p.in(Context::Gameplay));
}
TEST(counter_list_counts_with_triangle_still_held_and_the_aim_let_go_last) {
    Counter p;
    p.s.pointer(2); p.s.advance(300ms);
    p.s.keys(0x09); p.s.advance(80ms);
    CHECK(Hid::report.buttons == (triangle_button | l2_button));
    p.list();
    p.s.advance(120ms);
    p.s.keys(); p.s.advance(40ms);
    p.s.pointer(); p.s.advance(360ms);
    CHECK(p.in(Context::Menu));
    CHECK(p.press(w) == up && p.press(esc) == circle_button);
}
TEST(repair_shop_never_begins_while_shooting_from_the_car) {
    MapPlay p(Context::Vehicle);
    p.s.advance(1600ms);
    p.s.pointer(1); p.s.advance(80ms);
    CHECK(Hid::report.buttons == r1);
    for (int i = 0; i < 3; ++i) { p.hear(prompt_shop_open, 480ms); CHECK(p.in(Context::Vehicle) && Hid::report.buttons == r1); }
}
TEST(counter_wardrobe_page_without_tabs_goes_on_as_a_list) {
    Counter p;
    p.open();
    p.reply = std::string(prompt_shop_closed);
    CHECK(p.s.step());
    p.list();
    CHECK(p.in(Context::Menu));
}
TEST(counter_cross_and_circle_alone_never_stop_the_player) {
    {
        Counter p;  // nobody pressed anything: a fish on the hook, a hint
        for (int i = 0; i < 4; ++i) { p.list(); p.s.advance(400ms); CHECK(p.in(Context::Gameplay)); }
        p.ask();  // it was there before
        p.list(); p.s.advance(400ms);
        CHECK(p.in(Context::Gameplay));
    }
    {
        Counter p;
        p.ask();
        p.s.advance(5100ms);  // too long ago
        p.list();
        CHECK(p.in(Context::Gameplay));
    }
    {
        Counter p;
        p.camera.gun_in_hand = true;
        p.ask();
        p.list();
        CHECK(p.in(Context::Gameplay));
    }
    for (const Byte button : {Byte{1}, Byte{2}}) {  // shooting, aiming
        Counter p;
        p.ask();
        p.s.pointer(button); p.s.advance(80ms);
        p.list(); p.s.advance(300ms);
        CHECK(p.in(Context::Gameplay));
        p.s.pointer(); p.s.advance(360ms);
        CHECK(p.in(button == 1 ? Context::Gameplay : Context::Menu));  // the clerk is spoken to with the right button held
    }
    for (const auto& [button, key] : {std::pair{Byte{1}, Byte{0x09}}, std::pair{Byte{1}, Byte{0x15}}, std::pair{Byte{2}, Byte{0x15}}}) {
        Counter p;  // in a fight: a shot and then a door or a reload, or the aim and then a reload
        p.s.pointer(button); p.s.advance(80ms); p.s.pointer(); p.s.advance(1s);
        p.ask(key);
        p.list(); p.s.advance(300ms);
        CHECK(p.in(Context::Gameplay));
        p.hear(prompt_list_closed);
        p.s.advance(10s);
        p.ask(key);
        p.list();
        CHECK(p.in(Context::Menu));
    }
    {
        Counter p;  // out of a car, where Triangle opens the door
        p.camera.vehicle = true;
        p.s.advance(300ms);
        p.press(0x09);
        p.camera.vehicle = false;
        p.s.advance(1600ms);
        p.list(); p.s.advance(300ms);
        CHECK(p.in(Context::Gameplay));
    }
    {
        Counter p;  // shooting right after a pause inside a wardrobe that is gone
        p.open();
        p.camera.running = false;
        p.hear(prompt_shop_closed);
        p.s.advance(4s);
        p.camera.running = true;
        p.s.advance(320ms);
        p.s.pointer(1); p.s.advance(80ms);
        p.list(); p.s.advance(300ms);
        CHECK(p.in(Context::Gameplay) && Hid::report.buttons == r2);
    }
    {
        Counter p;
        p.ask();
        p.camera.vehicle = true;  // Triangle was for the door
        p.list(); p.s.advance(400ms); p.list(); p.s.advance(1400ms); p.list();
        CHECK(p.in(Context::Vehicle));
    }
}
TEST(counter_weapon_wheel_after_triangle_is_no_list) {
    // Log of play-native-47: Triangle for a door, 2 s later the weapon wheel, whose page has Cross, Circle and Square alone.
    for (const bool paused : {false, true}) {
        Counter p;
        p.ask();
        p.s.advance(2s);
        p.s.keys(0x2b); p.s.advance(480ms);
        CHECK(Hid::report.buttons == l1);
        p.list();
        p.s.advance(300ms);
        p.s.keys(); p.s.advance(64ms);
        if (paused) {  // and it was still said to be there in the pause menu
            p.camera.running = false;
            for (int i = 0; i < 8; ++i) { p.list(); p.s.advance(400ms); CHECK(p.in(Context::Menu)); }
            p.camera.running = true;
            p.s.advance(200ms);
        }
        for (int i = 0; i < 6; ++i) { p.list(); p.s.advance(400ms); CHECK(p.in(Context::Gameplay)); }
        p.s.keys(w); p.s.advance(64ms);
        CHECK(Hid::report.left_y == 0 && !Hid::report.buttons);
        p.s.keys(); p.s.advance(64ms);
        p.hear(prompt_list_closed);
        p.ask();
        p.list();
        CHECK(p.in(Context::Menu));  // the counter after it
    }
    Counter p;  // the gun put away with a tap, and the clerk spoken to at once
    p.s.keys(0x2b); p.s.advance(64ms);
    p.s.keys(); p.s.advance(400ms);
    CHECK(Hid::neutral());
    p.ask();
    p.list();
    CHECK(p.in(Context::Menu));
}
TEST(counter_list_ends_with_a_gun_in_the_hand_or_when_nobody_says_it_any_more) {
    for (const bool gun : {true, false}) {
        Counter p;
        p.ask();
        p.list();
        CHECK(p.in(Context::Menu));
        if (gun) { p.camera.gun_in_hand = true; p.s.advance(120ms); }
        else p.s.advance(1300ms);
        CHECK(p.in(Context::Gameplay));
    }
}

TEST(repair_shop_only_fresh_driving_samples_count_towards_the_guard) {
    MapPlay p(Context::Vehicle);
    p.s.advance(1600ms);
    p.hear(prompt_shop_open);
    CHECK(p.in(Context::Menu));
    p.camera.age = 500ms;
    p.s.advance(80ms);
    p.camera.age = 0ms;
    CHECK(p.s.step());  // first fresh sample
    p.s.advance(1488ms);
    p.hear(prompt_shop_open, 120ms);  // 1496 ms after that sample
    CHECK(p.in(Context::Vehicle));
    p.hear(prompt_shop_open);
    CHECK(p.in(Context::Menu));
}

TEST(repair_shop_repeated_open_extends_the_timeout_but_silence_releases_the_menu) {
    MapPlay p(Context::Vehicle);
    p.s.advance(1600ms);
    p.hear(prompt_shop_open, 800ms);
    p.hear(prompt_shop_open, frame);
    p.s.advance(1192ms);
    CHECK(p.in(Context::Menu));
    p.keys.shows(Context::Menu);
    CHECK(p.s.step());
    p.keys.soon(Context::Vehicle);
    p.s.advance(80ms);
    CHECK(p.in(Context::Vehicle));
}

TEST(shop_circle_predicts_the_preceding_play_keys_before_the_shop_returns) {
    for (auto context : {Context::Gameplay, Context::Vehicle}) {
        MapPlay p(context);
        p.s.keys(esc);
        CHECK(p.s.step() && Hid::report.buttons == options);
        p.s.keys();
        p.pause();
        const auto start = p.back();
        p.s.advance(95ms);
        p.keys.shows(Context::Menu);
        p.s.advance(start + 248ms - Hid::now);
        p.keys.shows(Context::Menu);
        CHECK(p.s.step());
        p.keys.soon(context);
        CHECK(p.keys.sent.back().first == start + 256ms);  // first pad frame past 250 ms
        for (auto time : {500ms, 530ms, 640ms}) {
            p.s.advance(start + time - Hid::now);
            CHECK(p.in(Context::Menu) && Hid::neutral());
            p.keys.soon(context);
        }
        p.camera.running = true;
        CHECK(p.s.step(10ms));  // +650 ms
        CHECK(str(p.s.records("pad_context").back(), "no_context") == "settling");
        p.keys.soon(context);
        p.s.advance(60ms);
        CHECK(Hid::now == start + 710ms && p.in(context) && Hid::neutral());
        p.keys.soon(context);
        p.s.advance(1s);
        p.keys.shows(context);
    }
}

TEST(shop_back_one_page_returns_to_menu_keys_on_another_press_or_timeout) {
    for (auto press : {160ms, 400ms, 1000ms}) {
        MapPlay p;
        p.pause();
        const auto start = p.back();
        p.s.advance(95ms);
        p.keys.shows(Context::Menu);
        p.s.advance(start + press - frame - Hid::now);
        if (press > 250ms) p.keys.soon(Context::Gameplay);
        if (press < 1s) p.s.keys(q);
        CHECK(p.s.step());
        CHECK(Hid::report.buttons == (press < 1s ? l1 : 0));
        p.keys.shows(Context::Menu);
        p.s.keys();
        p.s.advance(400ms);
        CHECK(p.in(Context::Menu) && Hid::neutral());
        p.keys.shows(Context::Menu);
    }
}

TEST(shop_circle_distinguishes_the_touchpad_map_from_the_map_inside_pause) {
    for (bool from_pause : {false, true}) {
        MapPlay p;
        if (from_pause) {
            p.pause();
            p.hear(prompt_map_open);
        } else {
            p.s.keys(key_m);
            CHECK(p.s.step() && Hid::report.buttons == touchpad);
            p.s.keys();
            p.camera.running = false;
            p.s.advance(120ms);
        }
        CHECK(p.in(Context::Map));
        p.keys.shows(Context::Map);
        p.back(from_pause ? esc : key_m);
        p.s.advance(248ms);
        p.keys.shows(Context::Map);
        p.s.advance(256ms);
        if (from_pause) {
            p.keys.shows(Context::Map);
            p.hear(prompt_map_closed);
            p.keys.shows(Context::Menu);
        } else {
            p.keys.soon(Context::Gameplay);
            p.camera.running = true;
            p.s.advance(120ms);
            CHECK(p.in(Context::Gameplay));
        }
    }
}

TEST(shop_manual_f1_and_f2_leave_the_players_prompts_in_charge) {
    MapPlay p;
    p.pause();
    p.back();
    p.s.advance(320ms);
    p.keys.soon(Context::Gameplay);
    p.s.choose(f1);
    p.keys.shows(Context::Menu);
    p.back();
    p.s.advance(520ms);
    CHECK(p.in(Context::Menu, "player"));
    p.keys.shows(Context::Menu);
    p.s.choose(f2);
    p.s.advance(80ms);
    CHECK(p.in(Context::Gameplay, "player"));
    p.keys.shows(Context::Gameplay);
    p.s.keys(esc);
    CHECK(p.s.step() && Hid::report.buttons == options);
    p.keys.shows(Context::Gameplay);
}

TEST(shop_manual_play_cancels_the_announcement_of_a_pending_pause) {
    MapPlay p;
    p.s.keys(esc);
    CHECK(p.s.step() && Hid::report.buttons == options);
    p.keys.soon(Context::Menu);
    p.s.choose(f2);
    CHECK(p.in(Context::Gameplay, "player"));
    p.keys.shows(Context::Gameplay);
}

TEST(phone_apps_get_separate_up_and_down_presses_with_at_most_three_waiting) {
    for (auto context : {Context::Gameplay, Context::Vehicle}) {
        MapPlay p(context);
        p.s.advance(1s);  // the prediction about leaving the menu is over
        const auto count = [&](Byte notches, unsigned button, int expected, bool spin = false) {
            p.hear(prompt_phone_open, frame);
            p.keys.phone(context);
            p.wheel(notches);
            CHECK(Hid::report.buttons == button);
            int presses = 0;
            bool held = false;
            for (int i = 0; i < 60; ++i) {
                CHECK(Hid::report.buttons == button || Hid::neutral());
                CHECK(Hid::report.right_y == 128);
                const bool now = Hid::report.buttons == button;
                if (now && !held) ++presses;
                held = now;
                if (spin && i < 4) p.wheel(notches);
                else CHECK(p.s.step());
            }
            CHECK(presses == expected && Hid::neutral());
        };
        count(1, up, 1);
        count(254, down, 2);
        count(3, up, 3);
        count(127, up, 4, true);  // one in progress and three waiting
        count(128, down, 4, true);
    }
}

TEST(phone_closing_or_going_silent_discards_every_waiting_press) {
    for (bool expires : {false, true}) {
        MapPlay p;
        p.s.advance(1s);
        p.hear(prompt_phone_open, frame);
        if (expires) p.s.advance(1184ms);
        p.wheel(3);
        CHECK(Hid::report.buttons == up);
        if (expires) CHECK(p.s.step());  // exactly 1200 ms since the last phone report
        else p.hear(prompt_phone_closed, frame);
        p.keys.shows(Context::Gameplay);
        for (int i = 0; i < 50; ++i) {
            CHECK(Hid::neutral());
            if (i == 10) p.wheel(1);
            else if (i == 20) p.hear(prompt_phone_open, frame);
            else CHECK(p.s.step());
        }
    }
}

TEST(phone_switches_between_apps_and_scrolling_and_logs_only_changes) {
    MapPlay p;
    const auto sees = [&](std::size_t count, bool phone, bool scrolls, bool scope) {
        const auto log = p.s.records("pad_sees");
        CHECK(log.size() == count);
        CHECK(field(log.back(), "phone", Json::Type::Boolean).boolean == phone);
        CHECK(field(log.back(), "scrolls", Json::Type::Boolean).boolean == scrolls);
        CHECK(field(log.back(), "scope", Json::Type::Boolean).boolean == scope);
    };
    CHECK(p.s.records("pad_sees").empty());
    p.hear(prompt_phone_open, frame);
    p.wheel(3);
    CHECK(Hid::report.buttons == up);
    sees(1, true, false, false);
    p.hear(prompt_phone_scrolls, frame);
    CHECK(Hid::neutral());
    p.wheel(255);
    CHECK(!Hid::report.buttons && Hid::report.right_y > 128);
    p.hear(prompt_phone_scrolls, frame);
    sees(2, true, true, false);
    p.hear(prompt_phone_open, frame);
    CHECK(Hid::neutral());
    sees(3, true, false, false);
    p.wheel(255);
    CHECK(Hid::report.buttons == down && Hid::report.right_y == 128);
    for (int i = 0; i < 40; ++i) CHECK(p.s.step() && !(Hid::report.buttons & up));
    p.hear(prompt_phone_closed, frame);
    sees(4, false, false, false);
    p.hear(prompt_scope_there, frame);
    sees(5, false, false, true);
    p.hear(prompt_scope_gone, frame);
    sees(6, false, false, false);
}

TEST(slow_triggers_the_last_report_counts_for_1200_ms_and_only_changes_are_logged) {
    MapPlay p;
    const auto sees = [&](std::size_t count, bool both) {
        const auto log = p.s.records("pad_sees");
        CHECK(log.size() == count && log.back().names.back() == "triggers");
        CHECK(field(log.back(), "triggers", Json::Type::Boolean).boolean == both);
        for (const auto* other : {"phone", "scrolls", "scope", "shop"}) CHECK(!field(log.back(), other, Json::Type::Boolean).boolean);
    };
    p.hear(prompt_triggers_both, 800ms);
    sees(1, true);
    p.hear(prompt_triggers_both, frame);
    const auto heard = Hid::now;
    p.s.pointer(3);
    CHECK(p.s.step() && Hid::report.r2 == 255 && Hid::report.l2 == 255);
    p.s.advance(320ms);
    CHECK(Hid::report.l2 == 255 && Hid::report.r2 == 255);
    p.s.pointer(0);
    p.hear(prompt_phone_closed, heard + 1192ms - Hid::now);
    CHECK(Hid::report.buttons == (l2_button | r2) && Hid::report.l2 == Hid::report.r2 && Hid::report.r2 > 0 && Hid::report.r2 < 255);
    sees(1, true);
    CHECK(p.s.step() && Hid::now == heard + 1200ms && Hid::neutral());
    sees(2, false);
    p.s.pointer(3);
    p.hear(prompt_triggers_both, 320ms);
    p.s.pointer(0);
    p.s.advance(80ms);
    CHECK(Hid::report.r2 > 0 && Hid::report.r2 < 255 && Hid::report.l2 == Hid::report.r2);
    sees(3, true);
    p.hear(prompt_triggers_gone, frame);
    CHECK(Hid::neutral());
    sees(4, false);
}

TEST(slow_triggers_two_separate_taps_stretched_by_the_pad_do_not_count_as_holding_both) {
    MapPlay p;
    p.hear(prompt_triggers_both, frame);
    p.s.pointer(1);
    p.s.advance(frame);
    p.s.pointer(0);
    p.s.advance(24ms);
    p.s.pointer(2);
    p.s.advance(frame);
    CHECK(Hid::report.buttons == (l2_button | r2));
    p.s.pointer(0);
    p.s.advance(48ms);
    CHECK(Hid::neutral());
    expect_idle(p.s, 24);
}

TEST(slow_triggers_at_eight_ms_per_frame_304_ms_between_releases_is_too_late) {
    for (Byte still_down : {Byte{1}, Byte{2}}) {
        MapPlay p;
        p.s.pointer(3);
        p.hear(prompt_triggers_both, 320ms);
        p.s.pointer(still_down);
        CHECK(p.s.step());
        const auto first = Hid::now;
        p.s.advance(296ms);
        CHECK(Hid::report.r2 && Hid::report.l2);
        p.s.pointer(0);
        CHECK(p.s.step() && Hid::now - first == 304ms && Hid::neutral());
        expect_idle(p.s, 24);
    }
}

TEST(slow_triggers_a_stall_or_failed_send_during_release_returns_to_neutral_without_a_late_press) {
    for (bool stall : {false, true}) {
        MapPlay p;
        p.s.pointer(3);
        p.hear(prompt_triggers_both, 320ms);
        p.s.pointer(0);
        p.s.advance(80ms);
        CHECK(Hid::report.l2 > 0 && Hid::report.l2 < 255 && Hid::report.r2 == Hid::report.l2);
        if (stall) {
            CHECK(p.s.step(150ms) && Hid::neutral());
        } else {
            Hid::refuse_insert = EIO;
            CHECK(p.s.step() && p.s.pad.counters().failed == 1);
            Hid::refuse_insert = 0;
        }
        expect_idle(p.s, 24);
    }
}

TEST(slow_triggers_unplugging_the_mouse_ends_both_presses_or_a_release_at_once) {
    for (bool releasing : {false, true}) {
        MapPlay p;
        p.s.pointer(3);
        p.hear(prompt_triggers_both, 320ms);
        CHECK(Hid::report.l2 == 255 && Hid::report.r2 == 255);
        if (releasing) {
            p.s.pointer(0);
            p.s.advance(80ms);
            CHECK(Hid::report.l2 > 0 && Hid::report.l2 < 255 && Hid::report.r2 == Hid::report.l2);
        }
        p.s.mouse.plugged = false;
        CHECK(p.s.step() && !p.s.mouse.initialised);
        CHECK(Hid::neutral());
        expect_idle(p.s, 24);
    }
}

TEST(slow_triggers_a_weapon_wheel_selection_must_not_turn_into_fire_when_the_wheel_closes) {
    for (bool slow : {false, true}) {
        MapPlay p;
        p.s.keys(tab);
        p.hear(slow ? prompt_triggers_both : prompt_triggers_gone, 360ms);
        CHECK(Hid::report.buttons == l1);
        p.s.keys(tab, 0x08);  // E selects the next item. No press of Fire.
        p.s.advance(200ms);
        CHECK(Hid::report.buttons == (l1 | r2));
        p.s.keys();
        for (int i = 0; i < 32; ++i) {
            CHECK(p.s.step());
            CHECK((Hid::report.buttons & l1) || (!Hid::report.r2 && !(Hid::report.buttons & r2)));
        }
        CHECK(Hid::neutral());
    }
}

TEST(slow_triggers_f10_and_stop_end_a_release_with_just_the_neutral_report) {
    for (bool by_key : {false, true}) {
        MapPlay p;
        p.s.pointer(3);
        p.hear(prompt_triggers_both, 320ms);
        p.s.pointer(0);
        p.s.advance(80ms);
        CHECK(Hid::report.l2 > 0 && Hid::report.l2 < 255 && Hid::report.r2 == Hid::report.l2);
        if (by_key) p.s.keys(f10);
        else p.s.input = stop_line;
        const auto sent = Hid::inserted;
        CHECK(!p.s.step() && Hid::inserted == sent + 1);
        p.s.cleaned();
        p.keys.stopped();
    }
}

TEST(scope_wheel_holds_zoom_reverses_at_once_and_stops_when_aim_or_scope_ends) {
    MapPlay p;
    p.s.advance(1s);
    p.s.pointer(2);
    p.s.advance(96ms);
    p.keys.shows(Context::Gameplay, Layer::Aim);
    p.wheel(1, 2);
    CHECK(Hid::report.buttons == l2_button);  // Up without a scope would take out the phone
    p.hear(prompt_scope_there, frame);
    CHECK(Hid::report.buttons == l2_button);
    p.wheel(127, 2);
    for (int i = 0; i < 20; ++i) {
        CHECK(Hid::report.buttons == (l2_button | up) && Hid::report.l2 == 255 && !Hid::report.r2);
        CHECK(p.s.step());
    }
    p.wheel(255, 2);
    CHECK(Hid::report.buttons == (l2_button | down));
    p.hear(prompt_scope_gone, frame);
    CHECK(Hid::report.buttons == l2_button);
    p.wheel(1, 2);
    CHECK(Hid::report.buttons == l2_button);
    p.hear(prompt_scope_there, frame);
    p.wheel(3, 2);
    CHECK(Hid::report.buttons == (l2_button | up));
    p.s.pointer();
    CHECK(p.s.step() && Hid::neutral());
    p.keys.shows(Context::Gameplay);
    p.wheel(1);
    CHECK(Hid::neutral());
    p.s.pointer(2);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == l2_button);  // no unfinished zoom on aiming again
    p.wheel(128, 2);
    CHECK(Hid::report.buttons == (l2_button | down));
    p.s.advance(500ms);
    CHECK(Hid::report.buttons == l2_button);  // even a fast spin runs out before the scope expires
}

TEST(scope_wheel_never_presses_the_dpad_in_a_vehicle) {
    MapPlay p(Context::Vehicle);
    p.s.advance(1s);
    p.hear(prompt_scope_there, frame);
    p.keys.shows(Context::Vehicle);
    for (Byte button : {Byte{0}, Byte{2}}) {
        p.s.pointer(button);
        p.s.advance(80ms);
        for (auto notch : {Byte{3}, Byte{253}}) {
            p.wheel(notch, button);
            for (int i = 0; i < 12; ++i) {
                CHECK(!(Hid::report.buttons & (up | down)));
                CHECK(p.s.step());
            }
        }
    }
}

TEST(scope_wheel_expires_1200_ms_after_the_last_scope_report) {
    MapPlay p;
    p.s.pointer(2);
    p.hear(prompt_scope_there, 800ms);
    p.hear(prompt_scope_there, frame);
    const auto heard = Hid::now;
    p.hear(prompt_phone_closed, 1184ms);
    p.wheel(1, 2);
    CHECK(Hid::now == heard + 1192ms && Hid::report.buttons == (l2_button | up));
    CHECK(p.s.step() && Hid::now == heard + 1200ms && Hid::report.buttons == l2_button);
    p.wheel(1, 2);
    CHECK(Hid::report.buttons == l2_button);
    const auto log = p.s.records("pad_sees");
    CHECK(log.size() == 2 && !field(log.back(), "scope", Json::Type::Boolean).boolean);
}

TEST(scope_custom_zoom_in_replaces_wheel_up_in_both_the_prompt_and_play) {
    MapPlay p;
    p.s.input = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.aiming]\nzoom_in = J\n"})" "\n";
    p.s.advance(1s);
    CHECK(field(p.s.records("pad_config").back(), "ok", Json::Type::Boolean).boolean);
    auto changed = default_config();
    changed.edit(Layer::Aim, Action::ZoomIn) = {Key::J};
    p.s.pointer(2);
    p.s.advance(96ms);
    p.hear(prompt_scope_there, frame);
    p.keys.shows(Context::Gameplay, Layer::Aim, changed);
    p.wheel(1, 2);
    CHECK(Hid::report.buttons == l2_button);
    p.s.keys(0x0d);  // J
    for (int i = 0; i < 50; ++i) CHECK(p.s.step() && Hid::report.buttons == (l2_button | up));
    p.hear(prompt_scope_gone, frame);
    CHECK(Hid::report.buttons == l2_button);
    p.s.keys();
    p.s.advance(80ms);
    p.s.keys(0x0d);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == l2_button);
}

TEST(phone_wheel_pushes_only_the_right_stick_in_play_and_stops_on_close) {
    for (auto context : {Context::Gameplay, Context::Vehicle}) {
        MapPlay p(context);
        p.s.advance(1s);
        p.wheel(1);
        CHECK(Hid::neutral());
        p.hear(prompt_phone_scrolls, frame);
        p.keys.phone(context);
        const bool walking = context == Context::Gameplay;
        if (walking) p.s.keys(w);
        p.s.advance(80ms);
        for (auto notch : {Byte{1}, Byte{255}}) {
            p.wheel(notch);
            for (int i = 0; i < 4; ++i) {
                CHECK(Hid::report.left_y == (walking ? 0 : 128) && Hid::report.left_x == 128);
                CHECK(!Hid::report.buttons && Hid::report.right_x == 128);
                CHECK(notch == 1 ? Hid::report.right_y < 128 : Hid::report.right_y > 128);
                CHECK(p.s.step());
            }
        }
        p.hear(prompt_phone_closed, frame);  // stop even the unfinished pull
        p.keys.shows(context);
        CHECK(Hid::report.right_y == 128 && Hid::report.left_y == (walking ? 0 : 128));
        p.s.keys();
        p.wheel(255);
        CHECK(Hid::neutral());
        p.hear(prompt_phone_scrolls, frame);
        CHECK(Hid::neutral());  // no motion carried over
    }
}

TEST(phone_wheel_and_hint_expire_1200_ms_after_the_last_open_report) {
    MapPlay p;
    p.s.advance(1s);
    p.hear(prompt_phone_scrolls, 800ms);
    p.hear(prompt_phone_scrolls, frame);
    const auto heard = Hid::now;
    p.hear(prompt_map_closed, 1184ms);
    p.wheel(1);
    CHECK(Hid::now == heard + 1192ms && Hid::report.right_y < 128);
    p.keys.phone(Context::Gameplay);
    CHECK(p.s.step() && Hid::neutral());
    CHECK(p.keys.sent.back().first == heard + 1200ms);
    p.keys.shows(Context::Gameplay);
    p.wheel(255);
    CHECK(Hid::neutral());
    p.s.advance(800ms);
    p.keys.shows(Context::Gameplay);
}

TEST(phone_wheel_is_available_with_empty_hands) {
    MapPlay p;
    p.camera.gun_in_hand = false;
    p.s.advance(1s);
    p.hear(prompt_phone_scrolls);
    CHECK(has(p.s.records("pad_live").back(), "layers", "no_gun"));
    p.keys.phone(Context::Gameplay);
    p.wheel(1);
    CHECK(Hid::report.right_y < 128);
}

TEST(phone_never_takes_the_wheel_from_a_layer_menu_map_or_minigame) {
    enum class Place { Wheel, Radio, Categories, Talk, Aim, Menu, Map, Minigame };
    for (auto where : {Place::Wheel, Place::Radio, Place::Categories, Place::Talk, Place::Aim,
                       Place::Menu, Place::Map, Place::Minigame}) {
        const bool car = where == Place::Radio || where == Place::Categories || where == Place::Talk;
        MapPlay p(car ? Context::Vehicle : Context::Gameplay);
        p.s.advance(1s);
        p.hear(prompt_phone_open, frame);
        p.keys.phone(car ? Context::Vehicle : Context::Gameplay);
        switch (where) {
            case Place::Wheel: p.s.keys(tab); break;
            case Place::Radio: case Place::Categories: p.s.keys(q); break;
            case Place::Talk: p.s.keys(0x08); break;  // E
            case Place::Aim: p.s.pointer(2); break;
            case Place::Menu: p.pause(); break;
            case Place::Map: p.pause(); p.hear(prompt_map_open); break;
            case Place::Minigame: p.s.choose(f4); break;
        }
        p.s.advance(320ms);
        if (where == Place::Categories) { p.s.pointer(2); p.s.advance(80ms); }
        const auto live = p.s.records("pad_live").back();
        switch (where) {
            case Place::Wheel: CHECK(has(live, "layers", "weapon_wheel")); break;
            case Place::Radio: CHECK(has(live, "layers", "radio")); break;
            case Place::Categories: CHECK(has(live, "layers", "radio_categories")); break;
            case Place::Talk: CHECK(has(live, "layers", "talking")); break;
            case Place::Aim: CHECK(has(live, "layers", "aiming")); break;
            case Place::Menu: CHECK(p.in(Context::Menu)); break;
            case Place::Map: CHECK(p.in(Context::Map)); break;
            case Place::Minigame: CHECK(p.in(Context::Minigame, "player")); break;
        }
        p.hear(prompt_phone_open, frame);
        PromptListener listener;
        CHECK(listener.take(p.keys.sent.back().second, Hid::now) && !listener.wheel());
        for (auto notch : {Byte{1}, Byte{255}}) {
            p.wheel(notch, where == Place::Aim || where == Place::Categories ? 2 : 0);
            for (int i = 0; i < 8; ++i) {
                CHECK(Hid::report.right_y == 128);
                if (where == Place::Aim) CHECK(Hid::report.buttons == l2_button);
                CHECK(p.s.step());
            }
        }
    }
}

TEST(play_prompts_options_without_a_pause_returns_to_gameplay_after_one_second_without_changing_input) {
    MapPlay p;
    p.keys.shows(Context::Gameplay);  // no menu came before it
    const auto changes = p.s.records("pad_context").size();
    p.s.keys(w);
    p.s.advance(80ms);
    p.keys.shows(Context::Gameplay);
    p.s.keys(w, esc);
    CHECK(p.s.step());
    const auto start = Hid::now;
    CHECK(Hid::report.buttons == options && Hid::report.left_y == 0);
    p.keys.soon(Context::Menu);
    p.s.keys(w);
    while (Hid::now < start + 1s) {
        CHECK(p.s.step());
        auto report = Hid::report;
        CHECK(report.left_y == 0);
        report.left_y = 128;
        if (Hid::now < start + 40ms && report.buttons == options) report.buttons = 0;
        CHECK(Hid::is_neutral(report));
    }
    p.keys.soon(Context::Menu);
    CHECK(p.s.step());
    p.keys.shows(Context::Gameplay);
    CHECK(p.in(Context::Gameplay) && p.s.records("pad_context").size() == changes);
    CHECK(Hid::report.buttons == 0 && Hid::report.left_y == 0);
    p.s.keys();
    expect_idle(p.s, 12);
}

TEST(play_prompts_closing_menu_keeps_soon_for_one_second_from_the_last_menu_frame) {
    MapPlay p;
    p.pause();
    p.s.keys(esc);
    p.s.advance(64ms);
    CHECK(Hid::report.buttons == circle_button);
    p.keys.shows(Context::Menu);
    p.s.keys();
    const auto last_menu = Hid::now;
    p.camera.running = true;
    CHECK(p.s.step() && Hid::neutral());
    const auto settling = p.s.records("pad_context").back();
    CHECK(settling.find("context")->is(Json::Type::Null) && str(settling, "no_context") == "settling");
    p.keys.soon(Context::Gameplay);
    const auto pending = p.keys.sent.back().second;
    while (Hid::now < last_menu + 120ms) {
        CHECK(p.s.step() && Hid::neutral());
        CHECK(p.keys.sent.back().second == pending);
    }
    CHECK(p.in(Context::Gameplay));
    p.s.keys(w);  // the pad is already in play while the last menu pictures fade
    while (Hid::now < last_menu + 1s) {
        CHECK(p.s.step());
        auto report = Hid::report;
        CHECK(report.left_y == 0);
        report.left_y = 128;
        CHECK(Hid::is_neutral(report));
        if (Hid::now < last_menu + 1s) CHECK(p.keys.sent.back().second == pending);
    }
    CHECK(p.keys.sent.back().first == last_menu + 1s);
    p.keys.shows(Context::Gameplay);
    p.s.keys();
    expect_idle(p.s, 12);
}

TEST(play_prompts_opening_the_wheel_half_a_second_after_pause_ends_the_hold) {
    MapPlay p;
    p.pause();
    const auto last_menu = Hid::now;
    p.camera.running = true;
    const auto hold = std::chrono::milliseconds(default_config().gestures.hold_ms);
    p.s.advance(500ms - hold - frame);
    CHECK(p.in(Context::Gameplay) && Hid::neutral());
    p.keys.soon(Context::Gameplay);
    const auto pending = p.keys.sent.back().second;
    p.s.keys(tab);
    while (Hid::now + frame < last_menu + 500ms) {
        CHECK(p.s.step() && Hid::neutral());
        CHECK(p.keys.sent.back().second == pending);
    }
    CHECK(p.s.step() && Hid::report.buttons == l1);
    CHECK(p.keys.sent.back().first == Hid::now);
    p.keys.shows(Context::Gameplay, Layer::WeaponWheel);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == l1);
    p.s.keys();
    p.s.advance(80ms);
    CHECK(Hid::neutral());
    // The wheel's Triangle is F. Keeping it on release would hide the return to E.
    PromptListener released;
    CHECK(released.take(p.keys.sent.back().second, Hid::now));
    CHECK(released.keys()[index(PadOutput::Triangle)] == Binding{Key::E});
    CHECK(!released.soon());
    p.keys.shows(Context::Gameplay);
}

TEST(play_prompts_reopening_the_menu_within_one_second_starts_a_fresh_hold_on_close) {
    MapPlay p;
    p.pause();
    const auto first = Hid::now;
    p.camera.running = true;
    p.s.advance(512ms);
    CHECK(p.in(Context::Gameplay) && Hid::neutral());
    p.keys.soon(Context::Gameplay);
    p.s.keys(esc);
    CHECK(p.s.step() && Hid::report.buttons == options);
    p.keys.soon(Context::Menu);
    p.s.keys();
    p.pause();
    CHECK(Hid::neutral());
    p.keys.shows(Context::Menu);
    p.s.keys(w);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == up);
    p.s.keys();
    p.s.advance(80ms);
    CHECK(Hid::neutral());
    const auto second = Hid::now;
    CHECK(second < first + 1s);
    p.camera.running = true;
    p.s.advance(first + 1s - Hid::now);
    CHECK(p.in(Context::Gameplay) && Hid::neutral());
    p.keys.soon(Context::Gameplay);
    p.s.advance(second + 1s - frame - Hid::now);
    p.keys.soon(Context::Gameplay);
    CHECK(p.s.step() && Hid::neutral());
    p.keys.shows(Context::Gameplay);
}

TEST(mapkeys_pause_to_map_and_back_changes_the_keys_displayed_on_each_page) {
    MapPlay p;
    p.pause();
    p.keys.shows(Context::Menu);
    p.hear(prompt_map_open, frame);
    p.keys.soon(Context::Map);
    p.s.advance(120ms);
    CHECK(p.in(Context::Map));
    p.keys.shows(Context::Map);
    p.hear(prompt_map_closed);
    CHECK(p.in(Context::Menu));
    p.keys.shows(Context::Menu);
    p.hear(prompt_map_open);
    CHECK(p.in(Context::Map));
    const auto last_map = Hid::now;
    p.camera.running = true;
    p.hear(prompt_map_open);  // the camera wins even if the last line is still on the screen
    CHECK(p.in(Context::Gameplay));
    p.keys.soon(Context::Gameplay);
    p.s.advance(last_map + 1s - frame - Hid::now);
    p.keys.soon(Context::Gameplay);
    CHECK(p.s.step());
    p.keys.shows(Context::Gameplay);
}

TEST(mapkeys_only_the_last_open_report_buys_two_seconds_in_the_pause_menu) {
    MapPlay p;
    p.pause();
    p.hear(prompt_map_open, 1500ms);
    CHECK(p.in(Context::Map));
    p.hear(prompt_map_open, 2s);
    CHECK(p.in(Context::Map));  // last read was one pad frame after the second message was queued
    p.s.advance(frame);
    p.keys.soon(Context::Menu);
    p.s.advance(120ms);
    CHECK(p.in(Context::Menu));
    p.keys.shows(Context::Menu);
    p.hear(prompt_map_open);
    CHECK(p.in(Context::Map));
}

TEST(mapkeys_damaged_and_unrelated_replies_neither_switch_nor_refresh_the_page) {
    MapPlay p;
    p.pause();
    const auto unrelated = {
        std::string("{"), std::string(prompt_stop), p.keys.sent.back().second,
        std::string("{\"prompts\":2,\"op\":\"map\",\"open\":true}\n"),
        std::string("{\"prompts\":1,\"op\":\"other\",\"open\":false}\n"),
        std::string(prompt_map_open) + "trailing", std::string(prompt_map_closed) + '\0',
        std::string(prompt_map_open).substr(0, 24), std::string(prompt_map_closed).substr(0, 24)
    };
    for (const auto& message : unrelated) {
        p.hear(message);
        CHECK(p.in(Context::Menu));
    }
    p.hear(prompt_map_open, 800ms);
    for (const auto& message : unrelated) {
        p.hear(message);
        CHECK(p.in(Context::Map));
    }
    p.s.advance(300ms);
    CHECK(p.in(Context::Menu));
}

TEST(mapkeys_m_stays_in_the_map_until_the_camera_runs_even_when_prompts_are_late) {
    for (bool from_pause : {false, true}) for (bool replies : {false, true}) {
        MapPlay p;
        if (from_pause) p.pause();
        if (replies) p.hear(prompt_map_closed);
        p.s.keys(key_m);
        p.s.advance(40ms);
        if (from_pause) CHECK(Hid::neutral());
        else {
            CHECK(Hid::report.buttons == touchpad);
            p.keys.soon(Context::Map);
        }
        p.camera.running = false;
        if (replies) p.reply = prompt_map_closed;
        p.s.advance(160ms);
        CHECK(p.in(Context::Map) && Hid::neutral());
        p.s.keys();
        if (replies) {
            p.hear(prompt_map_open);
            p.hear(prompt_map_closed);  // another tab, same pause
        }
        p.s.advance(2400ms);
        CHECK(p.in(Context::Map) && Hid::neutral());
        p.keys.shows(Context::Map);
        p.camera.running = true;
        p.s.advance(120ms);
        CHECK(p.in(Context::Gameplay));
        p.pause();
    }
}

TEST(mapkeys_manual_choices_win_until_f5) {
    struct Choice { Byte key; Context expected; };
    for (const auto [key, expected] : {Choice{f1, Context::Menu}, Choice{f2, Context::Gameplay},
                                       Choice{f3, Context::Vehicle}, Choice{f4, Context::Minigame}}) {
        MapPlay p;
        p.pause();
        p.s.choose(key);
        CHECK(p.in(expected, "player"));
        const auto count = p.s.records("pad_context").size();
        p.hear(prompt_map_open);
        p.camera.running = true;
        p.hear(prompt_map_closed);
        p.camera.running = false;
        p.hear(prompt_map_open);
        CHECK(p.s.records("pad_context").size() == count && p.in(expected, "player"));
        p.s.choose(f5);
        p.s.advance(120ms);
        CHECK(p.in(Context::Map));
    }
}

TEST(mapkeys_held_w_resumes_as_pan_only_after_the_menu_releases_up) {
    MapPlay p;
    p.pause();
    p.s.keys(w);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == up);
    p.reply = prompt_map_open;
    for (int i = 0; i < 24; ++i) {
        p.s.advance(frame);
        auto report = Hid::report;
        if (report.left_y == 0) report.left_y = 128;  // continuous movement can resume
        CHECK(Hid::is_neutral(report));
    }
    CHECK(p.in(Context::Map));
    CHECK(Hid::report.left_y == 0);
    p.s.keys();
    expect_idle(p.s, 12);
}

TEST(mapkeys_a_held_click_cannot_set_a_waypoint_or_select_a_menu_item) {
    MapPlay p;
    p.pause();
    p.s.pointer(1);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == cross);
    p.reply = prompt_map_open;
    expect_idle(p.s, 24);
    CHECK(p.in(Context::Map));
    p.s.pointer();  // no waypoint on releasing the menu click
    expect_idle(p.s, 24);
    p.s.keys(w);
    p.s.pointer(5);  // a marker and an unfinished click
    p.s.advance(80ms);
    CHECK(Hid::report.left_y == 0 && Hid::report.buttons == square_button);
    p.reply = prompt_map_closed;
    expect_idle(p.s, 24);
    CHECK(p.in(Context::Menu));
    p.s.keys();
    p.s.pointer();
    expect_idle(p.s, 24);
    p.s.keys(w);
    p.s.pointer(1);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == (up | cross));
}

TEST(mapkeys_leaving_the_map_with_a_click_held_cannot_fire_a_shot) {
    MapPlay p;
    p.pause();
    p.hear(prompt_map_open);
    CHECK(p.in(Context::Map));
    p.s.pointer(1);
    p.s.advance(80ms);
    p.camera.running = true;
    expect_idle(p.s, 24);
    CHECK(p.in(Context::Gameplay));
    p.s.pointer();
    expect_idle(p.s, 24);
    p.s.pointer(1);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == r2 && Hid::report.r2 == 255);
}

namespace {
using RowWay = RowAnswer::Way;
enum class ClickPhase { Asking, Moving, Gap, Confirming, Finishing };
constexpr std::array click_phases{ClickPhase::Asking, ClickPhase::Moving, ClickPhase::Gap,
                                  ClickPhase::Confirming, ClickPhase::Finishing};

// Stop at a particular point in a click. Supply answers by hand so the timing of
// each reply relative to the simulated controller report is explicit.
struct RowClick : ClickedList {
    MenuClick first;
    explicit RowClick(ClickPhase phase = ClickPhase::Asking) {
        answers = false;
        p.s.pointer(1);
        p.s.advance(16ms);
        first = request();
        CHECK(first.step == 0 && !Hid::report.buttons);
        p.s.pointer();
        CHECK(p.s.step());
        if (phase == ClickPhase::Asking) return;
        const bool confirming = phase == ClickPhase::Confirming || phase == ClickPhase::Finishing;
        answer(first, confirming ? RowWay::Here : RowWay::Down);
        CHECK(Hid::report.buttons == (confirming ? cross : down));
        if (phase == ClickPhase::Gap || phase == ClickPhase::Finishing) {
            p.s.advance(40ms);
            CHECK(!Hid::report.buttons);
        }
    }
    MenuClick request() const {
        const auto at = p.keys.pointer();
        CHECK(at.shown && at.click);
        return *at.click;
    }
    void answer(MenuClick at, RowWay way, std::uint32_t row = 1) {
        p.hear(prompt_row({at.id, at.step, way, row}), frame);
    }
    void no_cross(int frames) {
        for (int i = 0; i < frames; ++i) CHECK(p.s.step() && !(Hid::report.buttons & cross));
    }
};
}  // namespace

TEST(click_here_on_the_frame_that_leaves_the_menu_does_not_confirm_in_play) {
    RowClick l;
    l.p.s.keys(f2);
    l.answer(l.first, RowWay::Here);
    CHECK(l.p.in(Context::Gameplay, "player"));
    CHECK(!(Hid::report.buttons & cross));
    l.no_cross(12);
}

TEST(click_here_on_the_frame_that_opens_the_map_cannot_place_a_waypoint) {
    RowClick l;
    l.p.s.keys(key_m);
    l.answer(l.first, RowWay::Here);
    CHECK(!(Hid::report.buttons & cross));
    l.no_cross(20);
    CHECK(l.p.in(Context::Map));
}

TEST(click_here_while_the_game_returns_to_play_cannot_confirm_during_settling) {
    RowClick l;
    l.p.camera.running = true;
    l.answer(l.first, RowWay::Here);
    CHECK(str(l.p.s.records("pad_context").back(), "no_context") == "settling");
    CHECK(!(Hid::report.buttons & cross));
    l.no_cross(20);
    CHECK(l.p.in(Context::Gameplay));
}

TEST(click_a_direction_key_on_the_here_frame_wins_without_cross) {
    RowClick l;
    l.p.s.keys(0x52);
    l.answer(l.first, RowWay::Here);
    CHECK(Hid::report.buttons == up);
    l.p.s.keys();
    l.no_cross(12);
    CHECK(l.result() == "keys");
}

TEST(click_an_unfinished_press_is_neutral_on_the_first_frame_in_a_new_context) {
    for (auto phase : {ClickPhase::Moving, ClickPhase::Confirming}) {
        RowClick l(phase);
        l.p.s.keys(f3);
        CHECK(l.p.s.step() && l.p.in(Context::Vehicle, "player"));
        CHECK(Hid::neutral());
        l.no_cross(12);
    }
}

TEST(click_guard_drops_the_request_at_every_stage_including_a_held_cross) {
    for (auto phase : click_phases) {
        RowClick l(phase);
        Hid::now += 110ms;
        l.p.s.pad.watch();
        CHECK(Hid::neutral());
        l.answer(l.first, RowWay::Here);
        CHECK(Hid::neutral());
        l.no_cross(25);
        CHECK(!l.p.keys.pointer().click);
    }
}

TEST(click_f10_removes_a_neutral_pad_at_every_stage_even_with_here_waiting) {
    for (auto phase : click_phases) {
        RowClick l(phase);
        l.p.reply = prompt_row({l.first.id, l.first.step, RowWay::Here, 1});
        l.p.s.keys(f10);
        CHECK(!l.p.s.step());
        l.p.s.cleaned();
        l.p.keys.stopped();
        CHECK(str(l.p.s.records("pad_end").back(), "reason") == "f10");
    }
}

TEST(click_missing_replies_repeat_the_original_spot_and_a_late_here_cannot_revive_it) {
    RowClick l;
    const auto sent = l.p.keys.pointers.back().first;
    const auto before = l.p.keys.pointers.size();
    CHECK(l.first.x == 970 && l.first.y == 540);
    l.p.s.pointer(0, 20, 10);
    l.no_cross(1);
    CHECK(l.p.keys.pointer().x == 990 && l.p.keys.pointer().y == 550);
    CHECK(l.request() == l.first);
    while (Hid::now + frame < sent + 2s) {
        l.no_cross(1);
        CHECK(l.request() == l.first);
    }
    const auto& messages = l.p.keys.pointers;
    CHECK(messages.size() > before + 15);
    for (auto i = before + 1; i < messages.size(); ++i)
        CHECK(messages[i].first - messages[i - 1].first == 104ms);
    l.answer(l.first, RowWay::Here);
    CHECK(Hid::now == sent + 2s && !Hid::report.buttons && l.result() == "no_answer");
    CHECK(!l.p.keys.pointer().click);
    for (int i = 0; i < 10; ++i) {
        l.answer(l.first, RowWay::Here);
        CHECK(!Hid::report.buttons);
    }
}

TEST(click_wrong_malformed_or_repeated_here_cannot_press_on_a_different_step) {
    RowClick l;
    const auto a = l.first;
    for (auto bad : {MenuClick{a.id + 1, 0}, MenuClick{a.id - 1, 0}, MenuClick{a.id, 1}, MenuClick{a.id, most_clicks}}) {
        l.answer(bad, RowWay::Here);
        CHECK(!Hid::report.buttons && l.request() == a);
    }
    for (const auto* suffix : {R"("chosen":-1})", R"("chosen":4294967296})", R"("chosen":false})",
                              R"("chosen":0.5})", R"("chosen":1,"step":0})", R"("chosen":1)", R"("other":1})"}) {
        l.p.hear("{\"prompts\":1,\"op\":\"row\",\"click\":" + std::to_string(a.id) +
                 ",\"step\":0,\"way\":\"here\"," + suffix, frame);
        CHECK(!Hid::report.buttons && l.request() == a);
    }
    l.answer(a, RowWay::Down);
    CHECK(Hid::report.buttons == down);
    const auto pressed = Hid::now;
    // Both old and premature future answers must drain before the next question.
    for (unsigned i = 1; i <= 10; ++i) {
        l.answer({a.id, i % 2}, RowWay::Here);
        CHECK(Hid::report.buttons == (i < 5 ? down : 0));
    }
    const auto b = l.request();
    CHECK(Hid::now == pressed + 80ms && b.id == a.id && b.step == 1);
    l.answer(a, RowWay::Here);
    CHECK(!Hid::report.buttons);
    l.answer(b, RowWay::Wait);
    CHECK(!Hid::report.buttons);
    l.answer(b, RowWay::Here, 2);
    CHECK(Hid::report.buttons == cross && !l.p.keys.pointer().click);
    for (int i = 1; i <= 20; ++i) {
        l.answer(b, RowWay::Here, 2);
        CHECK(Hid::report.buttons == (i < 5 ? cross : 0));
    }
    CHECK(l.result() == "done" && l.p.s.records("pad_click").size() == 1);
}

TEST(click_second_press_at_every_stage_rejects_the_previous_here_and_starts_fresh) {
    for (auto phase : click_phases) {
        RowClick l(phase);
        l.p.s.pointer(1);
        l.answer(l.first, RowWay::Here);
        CHECK(!Hid::report.buttons);
        const auto second = l.request();
        CHECK(second.id != l.first.id && second.step == 0);
        l.p.s.pointer();
        for (int i = 0; i < 12; ++i) {
            l.answer(l.first, RowWay::Here);
            CHECK(!Hid::report.buttons);
        }
        const auto ready = l.request();
        CHECK(ready.id == second.id);
        l.answer(ready, RowWay::Here);
        CHECK(Hid::report.buttons == cross);
        l.p.s.advance(40ms);
        CHECK(!Hid::report.buttons);
        l.no_cross(20);
        const auto log = l.p.s.records("pad_click");
        CHECK(log.size() == 2 && str(log.front(), "result") == "another" && str(log.back(), "result") == "done");
        CHECK(number(log.front(), "id") == l.first.id && number(log.back(), "id") == second.id);
    }
}

TEST(click_guard_that_times_out_inside_send_does_not_replay_a_suppressed_here) {
    RowClick l;
    // No watch() call between frames. The pad itself substitutes a neutral report for a late frame.
    Hid::now += 110ms;
    l.answer(l.first, RowWay::Here);
    CHECK(Hid::neutral());
    l.no_cross(25);
}

TEST(click_cross_releases_by_ten_seconds_even_when_the_left_button_never_comes_up) {
    ClickedList l;
    l.answers = false;
    l.p.s.pointer(1);
    l.go(4);
    const auto at = l.p.keys.pointer().click;
    CHECK(at);
    l.p.hear(prompt_row({at->id, at->step, RowWay::Here, 7}), frame);
    const auto start = Hid::now;
    CHECK(Hid::report.buttons == cross);
    while (Hid::now < start + 10s) {
        l.p.hear(prompt_pointer_drawn, frame);
        CHECK(Hid::report.buttons == (Hid::now < start + 10s ? cross : 0));
    }
    l.go(40);
    CHECK(!Hid::report.buttons && l.result() == "done");
    l.p.s.pointer();
    expect_idle(l.p.s, 10);
}

TEST(click_middle_drag_moves_only_the_stick_and_keeps_the_same_question) {
    RowClick l;
    const auto at = l.p.keys.pointer();
    l.p.s.pointer(4);
    CHECK(l.p.s.step());
    l.p.s.pointer(4, 60, 12);
    CHECK(l.p.s.step() && Hid::report.right_x > 128 && !(Hid::report.buttons & cross));
    l.no_cross(16);
    CHECK(l.p.keys.pointer() == at && l.request() == l.first);
    l.p.s.pointer();
    l.no_cross(8);
    l.answer(l.first, RowWay::None);
    CHECK(l.result() == "nothing" && !Hid::report.buttons);
}

TEST(click_wheel_before_confirmation_cancels_the_click_and_never_uses_here) {
    for (auto phase : {ClickPhase::Asking, ClickPhase::Moving, ClickPhase::Gap}) {
        RowClick l(phase);
        l.p.reply = prompt_row({l.first.id, l.first.step, RowWay::Here, 1});
        l.p.wheel(1);
        CHECK(!(Hid::report.buttons & cross) && l.result() == "wheel");
        CHECK(Hid::report.buttons == up && !l.p.keys.pointer().click);
        for (int i = 0; i < 16; ++i) {
            l.answer(l.first, RowWay::Here);
            CHECK(!(Hid::report.buttons & cross));
        }
        CHECK(Hid::neutral());
    }
}

TEST(click_held_cross_is_not_replayed_when_the_guard_interrupts_without_watch) {
    ClickedList l;
    l.p.s.pointer(1);
    l.go(5);
    CHECK(Hid::report.buttons == cross);
    Hid::now += 110ms;
    CHECK(l.p.s.step() && Hid::neutral());
    for (int i = 0; i < 10; ++i) CHECK(l.p.s.step() && Hid::neutral());
    l.p.s.pointer();
    expect_idle(l.p.s, 10);
}

TEST(click_leaving_and_returning_between_pad_frames_discards_the_pending_here) {
    for (auto phase : click_phases) {
        RowClick l(phase);
        l.p.s.keys(f2);
        CHECK(l.p.s.step(1ms));
        l.p.s.keys(f1);
        CHECK(l.p.s.step(1ms));
        l.p.s.keys();
        l.answer(l.first, RowWay::Here);
        CHECK(l.p.in(Context::Menu, "player") && Hid::neutral());
        CHECK(!l.p.keys.pointer().click);
        l.no_cross(15);
    }
}

TEST(click_messages_keep_the_original_point_and_discard_a_damaged_question) {
    PromptListener listener;
    const MenuPointer plain{21, 43, true, 2};
    auto at = plain;
    at.click = MenuClick{most_clicks - 1, most_clicks - 1, 1919, 1079};
    CHECK(!listener.take(prompt_pointer(at), 1s));
    CHECK(listener.pointer(1s) == at && !listener.pointer(1s + pointer_silence));
    for (const auto* bad : {"null", "[]", "[1,2,3]", "[1,2,3,4,5]", "[-1,0,1,1]", "[1048576,0,1,1]",
                            "[1,1048576,1,1]", "[1,true,1,1]", "[1,0,2.5,1]", "[1,0,1920,1]", "[1,0,1,1080]"}) {
        CHECK(!listener.take(prompt_pointer(at), 3s));
        CHECK(listener.pointer(3s) == at);
        CHECK(!listener.take(std::string{R"({"prompts":1,"op":"pointer","x":21,"y":43,"shown":true,"layer":2,"click":)"} + bad + "}", 3s));
        CHECK(listener.pointer(3s) == plain);
    }
    CHECK(!listener.take(prompt_pointer({}), 3s));
    CHECK(!listener.pointer(3s));
}

TEST(click_each_new_step_needs_its_own_here_after_a_wrap_or_a_skipped_row) {
    RowClick l;
    // The choice wraps 7 -> 0, skips 1, then passes the target and comes back.
    struct Move { unsigned chosen; RowWay way; unsigned button; };
    constexpr Move moves[] = {{7, RowWay::Down, down}, {0, RowWay::Down, down}, {2, RowWay::Down, down},
                              {5, RowWay::Up, up}, {4, RowWay::Right, right}, {6, RowWay::Left, left}};
    unsigned step = 0;
    for (auto move : moves) {
        const auto at = l.request();
        CHECK(at.id == l.first.id && at.step == step);
        l.answer(at, move.way, move.chosen);
        CHECK(Hid::report.buttons == move.button);
        l.no_cross(10);
        CHECK(l.request().step == ++step);
        l.answer(at, RowWay::Here, move.chosen);
        CHECK(Hid::neutral());
    }
    l.answer(l.request(), RowWay::Here, 3);
    CHECK(Hid::report.buttons == cross);
    l.p.s.advance(40ms);
    CHECK(Hid::neutral());
    l.no_cross(15);
    CHECK(l.result() == "done");
}

TEST(click_lists_that_always_skip_the_target_or_wrap_stop_without_cross) {
    for (const bool skips : {true, false}) {
        RowClick l;
        const unsigned limit = skips ? 3 : 60;
        for (unsigned i = 0; i <= limit; ++i) {
            const auto at = l.request();
            CHECK(at.id == l.first.id && at.step == i);
            const bool backwards = skips && i % 2;
            l.answer(at, backwards ? RowWay::Up : RowWay::Down, skips ? 1 + 2 * (i % 2) : i % 3);
            CHECK(Hid::report.buttons == (i == limit ? 0 : backwards ? up : down));
            l.no_cross(10);
        }
        CHECK(l.result() == (skips ? "missed" : "too_far"));
        CHECK(!l.p.keys.pointer().click);
        l.answer(l.first, RowWay::Here);
        CHECK(Hid::neutral());
    }
}

TEST(click_a_lost_frame_while_waiting_invalidates_the_late_answer) {
    for (const bool timeout : {false, true}) {
        RowClick l;
        if (timeout) Hid::now += 110ms;
        else Hid::refuse_insert = EIO;
        CHECK(l.p.s.step());
        Hid::refuse_insert = 0;
        CHECK(Hid::neutral());
        l.answer(l.first, RowWay::Here);
        CHECK(Hid::neutral() && !l.p.keys.pointer().click);
        l.no_cross(15);
    }
}

TEST(click_changing_the_pointer_layer_cancels_the_old_question_at_every_stage) {
    for (auto phase : click_phases) {
        RowClick l(phase);
        l.p.s.keys(f7);
        l.answer(l.first, RowWay::Here);
        CHECK(Hid::neutral() && !l.p.keys.pointer().click);
        l.p.s.keys();
        l.no_cross(15);
        CHECK(l.result() == "keys");
    }
}

TEST(click_wheel_during_confirmation_cannot_repeat_or_extend_cross) {
    for (auto phase : {ClickPhase::Confirming, ClickPhase::Finishing}) {
        RowClick l(phase);
        for (int i = 1; i <= 5; ++i) {
            l.p.wheel(1);
            CHECK(Hid::report.buttons == (phase == ClickPhase::Confirming && i < 5 ? cross : 0));
        }
        expect_idle(l.p.s, 12);
        CHECK(l.result() == "done");
    }
}

namespace {
// The settings tab and the web page can speak independently on the same controller frame.
struct SensitivityPlay {
    PromptMessages messages;
    std::string incoming;
    std::vector<Config> kept;
    Session s;
    explicit SensitivityPlay(const Config& initial = play_defaults()) : s(options(initial)) {}
    PadTestOptions options(const Config& initial) {
        auto opt = messages.options();
        opt.config = initial;
        opt.keep = [this](const Config& c) { kept.push_back(c); };
        opt.from_prompts = [this] { return std::exchange(incoming, {}); };
        return opt;
    }
    void web() { s.input = R"({"play":1,"id":82,"op":"sensitivity","normal":1.7,"aim":2.5})" "\n"; }
    void hear(SensitivityWish value) {
        incoming = prompt_sensitivity(value);
        CHECK(s.step() && incoming.empty());
    }
    Sensitivity said() const {
        CHECK(!messages.sensitivities.empty());
        const auto value = read_sensitivity(messages.sensitivities.back().second);
        CHECK(value && value->normal && value->aim);
        return {*value->normal, *value->aim};
    }
};

void sensitivity_while_held(Activity a, bool web) {
    SensitivityPlay p;
    p.s.engage(a);
    const auto held = Hid::report;
    if (web) {
        p.web();
        CHECK(p.s.step());
    } else p.hear({{}, 2.5});
    CHECK(p.said() == Sensitivity{1.7, 2.5} && p.kept.size() == 1);
    for (int i = 0; i < 32; ++i) {
        CHECK(Hid::report.buttons == held.buttons && Hid::report.r2 == held.r2);
        CHECK(p.s.step());
    }
    p.s.keys();
    p.s.pointer();
    expect_idle(p.s, 24);
}
}  // namespace

TEST(play_sensitivity_slider_keeps_the_held_pedal_until_release) { sensitivity_while_held(Activity::Drive, false); }
TEST(play_sensitivity_slider_keeps_the_held_mouse_button_until_release) { sensitivity_while_held(Activity::Shoot, false); }
TEST(play_sensitivity_slider_keeps_the_wheel_key_until_release) { sensitivity_while_held(Activity::Wheel, false); }
TEST(play_sensitivity_slider_keeps_the_radio_key_until_release) { sensitivity_while_held(Activity::Radio, false); }
TEST(play_sensitivity_web_change_keeps_held_controls_until_release) {
    for (const auto a : activities) sensitivity_while_held(a, true);
}

TEST(play_sensitivity_a_web_edit_and_a_slider_edit_on_the_same_frame_keep_both_values) {
    SensitivityPlay p;
    p.web();  // Aiming to 2.5
    p.hear({3, {}});  // Normal to 3
    CHECK(p.said() == Sensitivity{3, 2.5});
    CHECK(!p.kept.empty());
    CHECK_NEAR(p.kept.back().mouse.sensitivity * p.kept.back().mouse.ads_sensitivity, 2.5);
}

TEST(play_sensitivity_limits_survive_saved_settings_and_a_mod_restart) {
    for (const auto ends : {Sensitivity{0.1, 5}, Sensitivity{5, 0.1}}) {
        auto saved = play_defaults();
        {
            SensitivityPlay p;
            p.hear({ends.normal, {}});
            CHECK(p.said() == Sensitivity{ends.normal, 1.2});
            p.hear({{}, ends.aim});
            CHECK(p.said() == ends && p.kept.size() == 2);
            saved = p.kept.back();
            CHECK_NEAR(saved.mouse.sensitivity, ends.normal);
            CHECK_NEAR(saved.mouse.ads_sensitivity, ends.aim / ends.normal);
            p.s.keys(f10);
            CHECK(!p.s.step());
            p.s.cleaned();
        }
        SensitivityPlay restarted(saved);
        CHECK(restarted.said() == ends);
        restarted.messages.sensitivities.clear();  // the first announcements never arrived
        restarted.s.advance(1100ms);
        CHECK(restarted.messages.sensitivities.size() >= 2 && restarted.said() == ends);
        restarted.hear({ends.normal, ends.aim});
        CHECK(restarted.kept.empty() && restarted.said() == ends);
    }
}

TEST(play_sensitivity_lost_answer_gets_a_reply_without_saving_or_rounding_the_other_value_again) {
    auto initial = play_defaults();
    initial.mouse.sensitivity = 2;
    initial.mouse.ads_sensitivity = 0.617283;
    SensitivityPlay p(initial);
    p.hear({3, {}});
    CHECK(p.kept.size() == 1);
    CHECK_NEAR(p.kept.front().mouse.ads_sensitivity * 3, 1.234566);
    p.messages.sensitivities.clear();
    p.hear({3, {}});
    CHECK(p.said() == Sensitivity{3, 1.2346} && p.kept.size() == 1);
    CHECK(p.s.records("pad_sensitivity").size() == 2);
}

TEST(play_sensitivity_outside_the_slider_limits_neither_half_of_a_pair_is_saved) {
    SensitivityPlay p;
    for (const double bad : {0.0999, 5.0001, 20.0}) {
        p.hear({bad, 2.0});
        p.hear({3.0, bad});
    }
    CHECK(p.kept.empty() && p.said() == Sensitivity{1.7, 1.2});
    CHECK(p.s.records("pad_sensitivity").size() == 1);
}

TEST(play_sensitivity_a_partial_question_is_not_a_mod_answer) {
    PromptListener listener;
    const auto both = prompt_sensitivity(Sensitivity{5, 0.1});
    CHECK(!listener.take(both, 1s));
    CHECK(listener.sensitivity() && listener.sensitivity()->is == Sensitivity{5, 0.1});
    const auto count = listener.sensitivity()->times;
    for (const auto& only : {SensitivityWish{1, {}}, SensitivityWish{{}, 2}}) {
        const auto message = prompt_sensitivity(only);
        const auto request = read_sensitivity(message);
        CHECK(request && request->normal == only.normal && request->aim == only.aim);
        CHECK(!listener.take(message, 2s));
    }
    for (const auto* bad : {R"("normal":1,"normal":2)", R"("normal":2,"aim":false)", R"("normal":null,"aim":2)",
                            R"("aim":-1)", R"("normal":0)", R"("normal":1e9999)", R"("normal":2,"aim":10001)"}) {
        const auto message = std::string{R"({"prompts":1,"op":"sensitivity",)"} + bad + "}\n";
        CHECK(!read_sensitivity(message) && !listener.take(message, 2s));
    }
    CHECK(listener.sensitivity()->times == count && listener.sensitivity()->is == Sensitivity{5, 0.1});
    CHECK(!listener.take(both, 3s));
    CHECK(listener.sensitivity()->times == count + 1);
}

TEST(play_sensitivity_five_seconds_of_sliding_does_not_restart_a_hold_or_delay_its_release) {
    // Compare every controller report with the same press and release without any slider messages.
    const auto run = [](bool moving) {
        SensitivityPlay p;
        p.s.choose(f2);
        p.s.keys(tab);
        std::vector<unsigned> buttons;
        for (int i = 0; i < 650; ++i) {
            if (i == 625) p.s.keys();
            if (moving && i % 13 == 0) p.hear({0.1 + (i / 13) * 0.05, {}});
            else CHECK(p.s.step());
            buttons.push_back(Hid::report.buttons);
        }
        CHECK(buttons[40] == l1 && buttons[624] == l1 && Hid::neutral());
        CHECK(p.kept.size() == (moving ? 50u : 0u));
        return buttons;
    };
    const auto still = run(false);
    CHECK(run(true) == still);
}

namespace {
// The mod while our tab in the game's Settings is open.
struct TabPlay {
    PromptMessages messages;
    std::deque<std::string> incoming;
    std::vector<Config> kept;
    Session s;
    std::uint32_t number = 100;
    TabPlay() : s(options()) { s.choose(f1); s.advance(100ms); }
    PadTestOptions options() {
        messages.with_pointer = false;
        auto opt = messages.options();
        opt.keep = [this](const Config& c) { kept.push_back(c); };
        opt.from_prompts = [this] { if (incoming.empty()) return std::string{}; auto one = incoming.front(); incoming.pop_front(); return one; };
        return opt;
    }
    TabKeyState said() const {
        PromptListener listener;
        listener.take(messages.names, 1s);
        CHECK(listener.tab());
        return *listener.tab();
    }
    static Byte usage(Key k) {
        for (unsigned u = 4; u < 0x100; ++u) if (key_from_hid_usage(u) == k) return static_cast<Byte>(u);
        CHECK(false);
        return 0;
    }
    static std::uint32_t row(Scope scope, Action action) {
        for (std::uint32_t i = 0; i < tab_key_count(); ++i) if (tab_key(i)->scope == scope && tab_key(i)->action == action) return i;
        CHECK(false);
        return 0;
    }
    TabAsk last;
    void ask(TabAsk::What what, std::uint32_t slot = tab_no_slot) {
        last = {what, ++number, last.row, slot, said().revision, said().typed};
        incoming.push_back(tab_ask(last));
        s.advance(24ms);
        CHECK(said().asked == number);
    }
    // As the program with the tab does while the page is shown.
    void stay(Time time) {
        for (Time t{0}; t < time; t += 96ms) {
            incoming.push_back(tab_ask(last));
            s.advance(96ms);
        }
    }
    void page(std::uint32_t which) {
        incoming.push_back(tab_page_ask({which}));
        s.advance(24ms);
        CHECK(said().page == which && said().names.size() == tab_keys().at(which).keys.size());
    }
    void open(Action a, Scope scope = Context::Gameplay) {
        last.row = row(scope, a);
        std::uint32_t which = 0;
        while (last.row >= tab_first_key(which + 1)) ++which;
        if (said().page != which) page(which);
        ask(TabAsk::What::At);
        CHECK(said().row == last.row && !said().waiting);
    }
    void press(Key key) {
        s.keys(usage(key));
        expect_idle(s, 2);
        s.keys();
        expect_idle(s, 2);
    }
    // The tab hears that something was typed, and says what for.
    void take(std::uint32_t slot) { ask(TabAsk::What::Take, slot); }
    void put(Key key, std::uint32_t slot = tab_no_slot) {
        ask(TabAsk::What::Key, slot);
        CHECK(said().waiting);
        const auto before = said().typed;
        press(key);
        CHECK(said().waiting && said().typed == before + 1 && said().calm);
        take(slot);
    }
    void remove(std::uint32_t slot, Key key = Key::Backspace) {
        ask(TabAsk::What::At);
        const auto before = said().typed;
        press(key);
        CHECK(!said().waiting && said().typed == before + 1);
        take(slot);
    }
    std::string name(Action a, Scope scope = Context::Gameplay) const {
        const auto state = said();
        return state.names.at(row(scope, a) - tab_first_key(state.page));
    }
};
}  // namespace
TEST(play_scheme_changes_when_the_tab_accepts_a_key_and_not_when_it_is_typed) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key, 0);
    p.press(Key::J);
    const auto& sent = p.messages.schemes;
    CHECK(sent.size() == 1 && p.kept.empty());
    p.incoming.push_back(tab_ask({TabAsk::What::Take, ++p.number, p.last.row, 0, p.said().revision, p.said().typed}));
    for (int i = 0; i < 3 && p.kept.empty(); ++i) {
        CHECK(sent.size() == 1);
        CHECK(p.s.step());
    }
    CHECK(p.kept.size() == 1 && p.kept.back().keys(Context::Gameplay, Action::Jump) == std::vector<Binding>{Key::J});
    CHECK(sent.size() == 2 && sent.back().first == Hid::now && sent.back().second == scheme_message(scheme_texts(p.kept.back())));
    p.s.advance(2s - frame);
    CHECK(sent.size() == 2);
    CHECK(p.s.step());
    CHECK(sent.size() == 3 && sent.back().first == sent[1].first + 2s && sent.back().second == sent[1].second);
}

TEST(play_tab_keys_are_those_a_button_is_known_for) {
    CHECK(tab_keys().size() == 35 && tab_key_count() == 324);
    std::size_t n = 0;
    for (const auto& page : tab_keys()) {
        CHECK(!page.keys.empty() && page.keys.size() <= tab_most_actions);
        for (const auto& row : page.keys) {
            CHECK(action_available(row.action, row.scope));
            CHECK(TabPlay::row(row.scope, row.action) == n++);
            if (row.also) {
                CHECK(action_available(row.action, *row.also));
                if (row.scope == Scope{Layer::WeaponWheel}) CHECK(*row.also == Scope{Layer::Radio} && is_raw(row.action));
                else if (row.scope == Scope{Context::Gameplay}) CHECK(*row.also == Scope{Context::Parachute});
                else CHECK(row.scope == Scope{Context::Motorcycle} && *row.also == Scope{Context::Bicycle});
            }
        }
    }
    CHECK(n == tab_key_count() && !tab_key(n));
    CHECK(tab_key_words({Binding(Key::Tab, Trigger::Hold)}, 31) == "Hold Tab" && tab_key_words(std::vector<Binding>{}, 31) == "No key" && tab_key_words({Binding(Key::MouseMiddle), Binding(Key::C)}, 31) == "Middle mouse / C");
    auto config = default_config();
    for (std::size_t i = 0; i < tab_key_count(); ++i) {
        const auto row = *tab_key(i);
        for (std::size_t k = 0; k < key_count; ++k) for (const auto t : {Trigger::Press, Trigger::Hold}) {
            config.edit(row.scope, row.action).assign(4, Binding(static_cast<Key>(k), t));
            CHECK(tab_row_words(config, row).size() <= tab_longest);
        }
    }
}
TEST(play_tab_shared_rows_identify_exclusive_keys_and_only_offer_common_alternatives) {
    auto config = default_config();
    const TabKey phone{Context::Gameplay, Action::Phone, Context::Parachute};
    config.edit(Context::Gameplay, Action::Phone) = {Key::J, Key::N};
    config.edit(Context::Parachute, Action::Phone) = {Key::K, Key::N};
    CHECK(tab_binding_words(config, phone, Key::J) == "J (on foot)");
    CHECK(tab_binding_words(config, phone, Key::K) == "K (parachute)");
    CHECK(tab_binding_words(config, phone, Key::N) == "N");
    CHECK(tab_key_words(config, phone, 47) == "J (on foot) / N / K (parachute)");
    config.edit(Context::Parachute, Action::Phone) = {{Key::J, Trigger::Hold}, Key::N};
    CHECK(tab_binding_words(config, phone, Key::J) == "J (varies)");
    CHECK(tab_binding_words(config, phone, {Key::J, Trigger::Hold}) == "J (varies)");
    const TabKey wheels{Layer::WeaponWheel, Action::TapCross, Layer::Radio};
    config.edit(Layer::WeaponWheel, Action::TapCross) = {Key::J};
    CHECK(tab_binding_words(config, wheels, Key::J) == "J (wheel)");
    for (const auto& page : tab_keys()) for (const auto& row : page.keys) if (row.also) {
        const Binding longest{Key::MouseMiddle, Trigger::Toggle, Key::MouseMiddle};
        auto only = default_config();
        only.edit(row.scope, row.action) = {longest};
        only.edit(*row.also, row.action).clear();
        CHECK(tab_binding_words(only, row, longest).size() <= 47);
        CHECK(tab_row_words(only, row).size() <= 47);
    }
    const TabKey fire{Context::Motorcycle, Action::Fire, Context::Bicycle};
    config.edit(Context::Motorcycle, Action::Fire) = {Key::J};
    config.edit(Context::Bicycle, Action::Fire) = {Key::K};
    CHECK(tab_binding_words(config, fire, Key::J) == "J (motorcycle)");
    CHECK(tab_binding_words(config, fire, Key::K) == "K (bicycle)");
    config.edit(Context::Motorcycle, Action::TapR1) = {Key::F8};
    CHECK(other_keys(config, fire).empty());
    CHECK(tab_row_words(config, fire).find("also") == std::string::npos);
    config.edit(Context::Bicycle, Action::TapR1) = {Key::F8};
    const auto both = other_keys(config, fire);
    CHECK(both.size() == 1 && both.front().key == Binding{Key::F8});
    CHECK(tab_row_words(config, fire).ends_with("(also F8)"));
}

TEST(play_tab_shared_rows_edit_both_scopes_and_page_or_section_reset_leaves_every_other_binding_alone) {
    const auto& pages = tab_keys();
    const auto usual = default_config();
    auto edited = usual;
    std::size_t paired = 0;
    for (const auto& page : pages) for (const auto& row : page.keys) {
        edited.edit(row.scope, row.action) = {Key::F8};
        if (!row.also) continue;
        ++paired;
        edited.edit(*row.also, row.action) = {Key::F8};
        auto two = usual;
        for (const auto scope : {row.scope, *row.also}) two.edit(scope, row.action) = {Key::J, Key::K};
        const auto replace = put_key(two, row, 0, Key::F8);
        for (const auto scope : {row.scope, *row.also}) two.edit(scope, row.action) = {Key::F8, Key::K};
        CHECK(replace.config == two);
        const auto remove = remove_key(two, row, 1);
        for (const auto scope : {row.scope, *row.also}) two.edit(scope, row.action) = {Key::F8};
        CHECK(remove.config == two);
        CHECK(reset_keys(two, row).config == usual);
    }
    CHECK(paired == 91);
    // Independent section boundaries, including the three branches below Vehicles.
    constexpr std::size_t first[]{0, 8, 15, 23, 29, 35};
    CHECK(std::size(pages) == first[5]);
    for (std::size_t section = 0; section < 5; ++section)
        for (std::size_t page = first[section]; page < first[section + 1]; ++page)
            for (const bool group : {false, true}) {
                auto expected = edited;
                for (std::size_t i = group ? first[section] : page; i < (group ? first[section + 1] : page + 1); ++i)
                    for (const auto& row : pages[i].keys) {
                        expected = reset_bindings(expected, row.scope, row.action);
                        if (row.also) expected = reset_bindings(expected, *row.also, row.action);
                    }
                CHECK(reset_page(edited, page, group) == expected);
            }
}

TEST(play_tab_does_not_remove_the_last_pause_key_of_either_scope_in_a_shared_row) {
    TabPlay p;
    p.s.input = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[keyboard]\neach_vehicle = true\n[bindings.gameplay]\npause = Esc\n[bindings.parachute]\npause = P\n"})" "\n";
    p.s.advance(80ms);
    CHECK(p.kept.size() == 1);
    p.open(Action::Pause);
    const auto both = p.said().keys;
    CHECK(both.size() == 2);
    for (unsigned slot : {0u, 1u}) {
        p.remove(slot);
        CHECK(p.kept.size() == 1 && p.said().keys == both);
        CHECK(p.said().how == "needed");
    }
}

TEST(play_tab_a_key_is_added_replaced_and_removed) {
    TabPlay p;
    p.open(Action::Interact);
    p.put(Key::F);
    CHECK(!p.said().waiting && p.said().how == "added" && p.said().slot == 1 && p.said().keys == std::vector<std::string>({"E", "F"}) && p.said().own);
    CHECK(p.name(Action::Interact) == "Interact: E / F" && p.kept.size() == 1);
    p.put(Key::J, 0);
    CHECK(p.said().how == "replaced" && p.name(Action::Interact) == "Interact: J / F");
    p.remove(0);
    CHECK(p.said().how == "removed" && p.said().slot == 0 && p.name(Action::Interact) == "Interact: F");
    p.ask(TabAsk::What::Default);
    CHECK(p.said().how == "default" && !p.said().own && p.name(Action::Interact) == "Interact: E (also F)" && p.kept.size() == 4);
    CHECK(p.kept.back() == default_config());
}
TEST(play_tab_the_mod_gives_up_when_the_page_is_gone_without_a_word) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key);
    p.stay(5s);
    CHECK(p.said().waiting);
    p.s.advance(700ms);
    CHECK(!p.said().waiting && !p.said().row && p.kept.empty());
    p.s.keys(TabPlay::usage(Key::Down));
    p.s.advance(24ms);
    CHECK(Hid::report.buttons == down);  // the menu gets the keys again
}

TEST(play_tab_every_action_accepts_each_free_key_and_refuses_reserved_and_duplicate_keys) {
    const auto initial = default_config();
    for (std::size_t i = 0; i < tab_key_count(); ++i) {
        const auto row = *tab_key(i);
        const auto& before = initial.keys(row.scope, row.action);
        for (std::size_t k = 0; k < key_count; ++k) {
            const auto key = static_cast<Key>(k);
            if (key == Key::Escape) continue;  // cancels before the editor sees it
            const auto result = put_key(initial, row, tab_no_slot, key);
            const bool reserved = (key >= Key::F1 && key <= Key::F6) || key == Key::F10;
            const bool duplicate = std::any_of(before.begin(), before.end(), [key](const auto& b) { return b.key == key && b.with == Key::Count; });
            if (reserved || duplicate) {
                CHECK(!result.config && std::string_view(result.how) == (reserved ? "reserved" : "same"));
                continue;
            }
            auto expected = initial;
            expected.edit(row.scope, row.action).emplace_back(key);
            if (row.also) expected.edit(*row.also, row.action).emplace_back(key);
            CHECK(std::string_view(result.how) == "added" && result.slot == before.size());
            CHECK(result.config == expected && !has_errors(validate(*result.config)));
        }
    }
}

TEST(play_tab_four_keys_allow_replacement_and_removal_but_not_a_fifth) {
    TabPlay p;
    p.open(Action::Jump);
    for (const auto key : {Key::J, Key::K, Key::L}) p.put(key);
    CHECK(p.said().keys == std::vector<std::string>{"Space", "J", "K", "L"});
    p.ask(TabAsk::What::Key);
    CHECK(!p.said().waiting && p.said().how == "full" && p.kept.size() == 3);
    p.put(Key::O, 2);
    CHECK(p.said().how == "replaced" && p.said().keys[2] == "O");
    p.remove(3, Key::Delete);
    CHECK(p.said().how == "removed" && p.said().slot == 2);
    p.put(Key::K);
    CHECK(p.said().keys == std::vector<std::string>{"Space", "J", "O", "K"} && p.kept.size() == 6);
}

TEST(play_tab_pause_keeps_its_last_key_on_foot_and_in_the_car) {
    TabPlay p;
    p.s.input = R"({"play":1,"id":93,"op":"keys","text":"version = 2\n[bindings.gameplay]\npause = P\n[bindings.vehicle]\npause = P\n"})" "\n";
    p.s.advance(40ms);
    CHECK(p.kept.size() == 1);
    for (const auto scope : {Context::Gameplay, Context::Vehicle}) {
        const auto before = p.kept.size();
        for (const auto key : {Key::Backspace, Key::Delete}) {
            p.open(Action::Pause, scope);
            p.remove(0, key);
            CHECK(p.said().how == "needed" && p.said().keys == std::vector<std::string>{"P"} && p.kept.size() == before);
        }
        p.put(Key::J, 0);
        CHECK(p.said().how == "replaced" && p.said().keys == std::vector<std::string>{"J"} && p.kept.size() == before + 1);
    }
}

TEST(play_tab_mouse_buttons_and_both_scroll_directions_are_captured_once) {
    struct MouseKey { Byte button, wheel; Key key; };
    for (const auto& k : std::array<MouseKey, 7>{{
             {1, 0, Key::MouseLeft}, {2, 0, Key::MouseRight}, {4, 0, Key::MouseMiddle},
             {8, 0, Key::Mouse4}, {16, 0, Key::Mouse5}, {0, 1, Key::WheelUp}, {0, 255, Key::WheelDown}}}) {
        TabPlay p;
        p.open(Action::Jump);
        p.ask(TabAsk::What::Key);
        p.s.mouse.waiting[0x81].push_back({k.button, 0, 0, k.wheel, 0, 0, 0, 0});
        expect_idle(p.s, 12);
        p.s.pointer();
        expect_idle(p.s, 12);
        p.take(tab_no_slot);
        CHECK(!p.said().waiting && p.said().how == "added" && p.said().keys == std::vector<std::string>{"Space", key_words(k.key)});
        CHECK(p.kept.size() == 1 && p.kept.back().keys(Context::Gameplay, Action::Jump) == std::vector{Binding(Key::Space), Binding(k.key)});
    }
}

TEST(play_tab_navigation_and_editing_keys_are_normal_bindings_during_capture) {
    for (const auto key : {Key::Up, Key::Down, Key::Left, Key::Right, Key::Backspace, Key::Delete, Key::Enter}) {
        TabPlay p;
        p.open(Action::Jump);
        p.put(key, 0);
        CHECK(p.said().how == "replaced" && !p.said().waiting && p.said().keys == std::vector<std::string>{key_words(key)});
        CHECK(p.kept.size() == 1 && p.kept.back().keys(Context::Gameplay, Action::Jump) == std::vector{Binding(key)});
    }
}

TEST(play_tab_enter_can_stay_held_while_the_next_key_is_chosen) {
    const auto enter = TabPlay::usage(Key::Enter);
    TabPlay p;
    p.open(Action::Jump);
    p.s.keys(enter);
    p.s.advance(80ms);
    CHECK(Hid::report.buttons == cross);
    p.ask(TabAsk::What::Key);
    p.s.keys(enter);
    expect_idle(p.s, 20);
    CHECK(p.said().waiting && p.kept.empty());
    p.s.keys(enter, TabPlay::usage(Key::J));
    expect_idle(p.s, 12);
    p.take(tab_no_slot);
    CHECK(!p.said().waiting && p.said().keys == std::vector<std::string>{"Space", "J"} && p.kept.size() == 1);
    p.s.keys(enter);
    expect_idle(p.s, 8);
    p.s.keys();
    expect_idle(p.s, 8);
    p.s.keys(enter);
    CHECK(p.s.step() && Hid::report.buttons == cross);
}

TEST(play_tab_a_web_edit_while_waiting_cancels_the_choice_and_stale_edits) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key, 0);
    const auto old = p.last;
    p.s.input = R"({"play":1,"id":91,"op":"keys","text":"version = 2\n[bindings.gameplay]\njump = J\nfire = F8\n"})" "\n";
    expect_idle(p.s, 8);
    CHECK(!p.said().waiting && p.said().how == "changed" && p.said().revision != old.seen);
    CHECK(p.name(Action::Jump) == "Jump: J");
    p.page(1);  // Combat has its own list, the open action still has its keys
    CHECK(p.said().keys == std::vector<std::string>{"J"} && p.name(Action::Fire) == "Fire: F8" && p.kept.size() == 1);
    for (auto what : {TabAsk::What::Key, TabAsk::What::Default}) {
        p.incoming.push_back(tab_ask({what, ++p.number, old.row, 0, old.seen}));
        expect_idle(p.s, 4);
        CHECK(p.said().asked == p.number && !p.said().waiting && p.said().how == "changed");
    }
    p.press(Key::K);
    CHECK(p.kept.size() == 1 && p.kept.back().keys(Context::Gameplay, Action::Jump) == std::vector{Binding(Key::J)});
}

TEST(play_tab_captured_keys_end_at_600_ms_without_a_heartbeat) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key);
    p.incoming.push_back(tab_ask(p.last));
    for (int i = 0; i < 16 && !p.incoming.empty(); ++i) CHECK(p.s.step(1ms));
    CHECK(p.incoming.empty());
    p.s.advance(599ms);
    CHECK(p.said().waiting && p.kept.empty());
    p.s.advance(1ms);
    CHECK(!p.said().row && !p.said().waiting && p.kept.empty());
    p.s.keys(TabPlay::usage(Key::Down));
    p.s.advance(16ms);
    CHECK(Hid::report.buttons == down);
}

TEST(play_tab_a_late_or_repeated_request_neither_reopens_nor_cancels_a_choice) {
    TabPlay p;
    p.open(Action::Jump);
    const auto old = p.last;
    p.ask(TabAsk::What::Key);
    const auto waiting = p.said();
    for (int i = 0; i < 3; ++i) {
        p.incoming.push_back(tab_ask(old));
        p.incoming.push_back(tab_ask(p.last));
        expect_idle(p.s, 4);
        CHECK(p.said() == waiting);
    }
    p.press(Key::J);
    p.take(tab_no_slot);
    const auto done = p.said();
    p.stay(1200ms);
    CHECK(p.said() == done && !done.waiting && done.how == "added" && p.kept.size() == 1);
    const auto key = p.last;
    p.ask(TabAsk::What::Leave);
    p.incoming.push_back(tab_ask(key));
    expect_idle(p.s, 4);
    CHECK(!p.said().row && !p.said().waiting);
}

TEST(play_tab_timeout_and_escape_leave_the_saved_keys_alone) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key);
    p.stay(16s);
    CHECK(!p.said().waiting && p.said().how == "timeout" && p.kept.empty());
    p.ask(TabAsk::What::Key);
    p.press(Key::Escape);
    CHECK(!p.said().waiting && p.said().how == "cancelled" && p.kept.empty());
}

TEST(play_tab_a_controller_connected_and_removed_while_waiting_does_not_supply_a_key) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key);
    auto& pad = p.s.bus.devices["gamepad"];
    pad = simulated_keyboard();
    pad.identity = {0x1209, 0x0080};
    pad.configuration[15] = pad.configuration[16] = 0;  // HID, no boot keyboard or mouse protocol
    pad.descriptions[0] = {5, 1, 9, 5, 0xa1, 1, 9, 0x30, 9, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 8, 0x95, 2, 0x81, 2, 0xc0};
    pad.configuration[25] = static_cast<Byte>(pad.descriptions[0].size());
    pad.waiting[0x81].push_back({12, 34});
    p.stay(1280ms);
    CHECK(pad.descriptions_read && !pad.detached && !pad.initialised && pad.drivers[0]);
    pad.plugged = false;
    p.stay(1280ms);
    CHECK(p.said().waiting && p.kept.empty());
    p.s.keys(TabPlay::usage(Key::J));
    expect_idle(p.s, 4);
    p.take(tab_no_slot);
    CHECK(!p.said().waiting && p.name(Action::Jump) == "Jump: Space / J");
}

TEST(play_tab_usb_loss_and_reconnect_never_assign_a_key_already_held) {
    for (const bool keyboard : {true, false}) {
        TabPlay p;
        p.open(Action::Jump);
        p.ask(TabAsk::What::Key);
        auto& device = keyboard ? p.s.keyboard : p.s.mouse;
        device.plugged = false;
        expect_idle(p.s, 2);
        CHECK(!device.initialised && p.kept.empty());
        reconnect(device);
        if (keyboard) p.s.keys(TabPlay::usage(Key::J));
        else p.s.pointer(1);
        p.stay(1280ms);
        CHECK(device.initialised && p.kept.empty());
        p.s.keys();
        p.s.pointer();
        expect_idle(p.s, 4);
        if (!p.said().waiting) p.ask(TabAsk::What::Key);
        p.s.keys(TabPlay::usage(Key::K));
        expect_idle(p.s, 4);
        p.take(tab_no_slot);
        CHECK(!p.said().waiting && p.name(Action::Jump) == "Jump: Space / K" && p.kept.size() == 1);
    }
}

TEST(play_tab_ending_by_f10_or_the_pc_while_waiting_does_not_keep_or_press_anything) {
    for (const bool by_key : {true, false}) {
        TabPlay p;
        p.open(Action::Jump);
        p.ask(TabAsk::What::Key);
        CHECK(p.said().waiting);
        if (by_key) p.s.keys(f10);
        else p.s.input = stop_line;
        CHECK(!p.s.step() && p.kept.empty());
        p.s.cleaned();
        p.messages.stopped();
    }
}

TEST(play_tab_damaged_questions_cannot_change_or_end_a_wait) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key);
    const auto waiting = p.said();
    const auto next = tab_ask({TabAsk::What::Leave, 103, 6, 0, 1});
    for (const auto& [good, bad] : std::array<std::pair<std::string, std::string>, 11>{{
             {"103", "0"}, {"103", "103.5"}, {"103", "4294967296"}, {"leave", "unknown"},
             {"\"row\":6", "\"row\":" + std::to_string(tab_key_count())}, {"\"row\":6", "\"row\":false"}, {"\"slot\":0", "\"slot\":5"},
             {"\"seen\":1", "\"seen\":-1"}, {"\"typed\":0", "\"typed\":true"}, {",\"typed\":0", ""}, {"}", ""}}}) {
        auto damaged = next;
        const auto pos = damaged.find(good);
        CHECK(pos != std::string::npos);
        damaged.replace(pos, good.size(), bad);
        CHECK(!read_tab_ask(damaged));
        p.incoming.push_back(damaged);
    }
    expect_idle(p.s, 8);
    CHECK(p.incoming.empty() && p.said() == waiting && p.kept.empty());
    p.press(Key::J);
    p.take(tab_no_slot);
    CHECK(p.said().how == "added" && p.kept.size() == 1);
}

TEST(play_tab_partial_or_damaged_answers_leave_the_last_good_names_and_keys) {
    TabPlay p;
    p.open(Action::Jump);
    p.ask(TabAsk::What::Key);
    PromptListener listener;
    auto complete = p.said();
    complete.names[6] = std::string(45, 'X') + "\\\"";
    complete.keys.front() = std::string(45, 'V') + "\\\"";
    listener.take(tab_state(complete), 1s);
    CHECK(listener.tab() == complete);
    const auto rejects = [&](auto damage) {
        auto broken = complete;
        ++broken.events;
        damage(broken);
        listener.take(tab_state(broken), 2s);
        CHECK(listener.tab() == complete);
    };
    rejects([](auto& state) { state.names.pop_back(); });
    rejects([](auto& state) { state.names.push_back("Extra"); });
    rejects([](auto& state) { state.names[6] += "!"; });
    rejects([](auto& state) { state.keys[0] += "!"; });
    rejects([](auto& state) { state.keys[0].clear(); });
    rejects([](auto& state) { state.keys.resize(5, "J"); });
    rejects([](auto& state) { state.row.reset(); });
    rejects([](auto& state) { state.row = static_cast<std::uint32_t>(tab_key_count()); });
    rejects([](auto& state) { state.page = static_cast<std::uint32_t>(tab_keys().size()); });
    rejects([](auto& state) { state.page = 1; });  // this list has the wrong number of rows for Combat
    rejects([](auto& state) { state.others.resize(tab_most_others + 1, "J"); });
    rejects([](auto& state) { state.others.emplace_back(tab_longest + 1, 'J'); });
    rejects([](auto& state) { state.slot = 5; });
    listener.take(tab_state(p.said()).substr(0, 100), 3s);
    CHECK(listener.tab() == complete);
}

TEST(play_tab_return_to_play_cancels_the_choice_even_if_the_key_arrives_in_the_same_frame) {
    for (const bool together : {true, false}) {
        MapPlay p;
        p.pause();
        const auto row = TabPlay::row(Context::Gameplay, Action::Interact);
        PromptListener listener;
        p.hear(tab_ask({TabAsk::What::At, 50, row, tab_no_slot, 0}));
        listener.take(p.keys.names, Hid::now);
        CHECK(listener.tab() && listener.tab()->row == row);
        p.hear(tab_ask({TabAsk::What::Key, 51, row, 0, listener.tab()->revision}));
        listener.take(p.keys.names, Hid::now);
        CHECK(listener.tab()->waiting && listener.tab()->keys == std::vector<std::string>{"E"});
        const auto before = p.s.records("pad_keys").size();
        p.camera.running = true;
        if (together) p.s.keys(TabPlay::usage(Key::J));
        p.s.advance(120ms);
        CHECK(p.in(Context::Gameplay));
        listener.take(p.keys.names, Hid::now);
        CHECK(!listener.tab()->waiting && listener.tab()->how == "cancelled");
        CHECK(listener.tab()->keys == std::vector<std::string>{"E"} && p.s.records("pad_keys").size() == before);
        if (!together) {
            p.s.keys(w);
            p.s.advance(80ms);
            CHECK(Hid::report.left_y == 0);
        }
    }
}

TEST(play_tab_replacing_and_removing_a_chord_preserves_the_other_uses_of_that_key) {
    const TabKey row{Context::Gameplay, Action::Jump};
    auto initial = default_config();
    initial.edit(row.scope, row.action) = {{Key::J, Trigger::Hold}, {Key::J, Trigger::Short, Key::LCtrl},
                                          {Key::J, Trigger::Press, Key::LShift}, {Key::K, Trigger::Press, Key::J}};
    CHECK(!has_errors(validate(initial)));
    const auto removed = remove_key(initial, row, 1);
    auto expected = initial;
    auto& bindings = expected.edit(row.scope, row.action);
    bindings.erase(bindings.begin() + 1);
    CHECK(std::string_view(removed.how) == "removed" && removed.config == expected);
    const auto replaced = put_key(expected, row, 2, Key::O);
    bindings.back() = Binding(Key::O);
    CHECK(std::string_view(replaced.how) == "replaced" && replaced.config == expected);
}

TEST(play_tab_a_crowded_key_can_be_released_and_used_again_in_its_own_context) {
    auto config = default_config();
    std::vector<TabKey> actions;
    for (const auto& page : tab_keys()) for (const auto& row : page.keys)
        if (row.scope == Scope{Context::Gameplay}) actions.push_back(row);
    CHECK(actions.size() > max_actions_per_key);
    for (std::size_t i = 0; i < max_actions_per_key; ++i) config.edit(actions[i].scope, actions[i].action) = {Binding(Key::J)};
    const auto another = actions[max_actions_per_key];
    const auto full = put_key(config, another, tab_no_slot, Key::J);
    CHECK(!full.config && std::string_view(full.how) == "crowded");
    CHECK(put_key(config, {Context::Vehicle, Action::Horn}, tab_no_slot, Key::J).config);
    auto freed = remove_key(config, actions.front(), 0);
    CHECK(freed.config && put_key(*freed.config, another, tab_no_slot, Key::J).config);
}

TEST(play_tab_removing_the_hold_leaves_the_tap_and_other_contexts_alone) {
    const auto initial = default_config();
    const TabKey inventory{Context::Gameplay, Action::Inventory};
    const auto removed = remove_key(initial, inventory, 0);
    CHECK(removed.config && removed.config->keys(inventory.scope, inventory.action).empty());
    CHECK(removed.config->keys(Context::Gameplay, Action::PickUp) == std::vector{Binding(Key::Tab, Trigger::Short)});
    CHECK(removed.config->keys(Context::Vehicle, Action::Inventory) == std::vector{Binding(Key::Tab, Trigger::Hold)});
    const auto added = put_key(*removed.config, inventory, tab_no_slot, Key::Tab);
    CHECK(added.config && added.config->keys(Context::Gameplay, Action::Inventory) == std::vector{Binding(Key::Tab)});
}

TEST(play_tab_a_new_mod_does_not_begin_an_old_pages_repeated_key_request) {
    TabPlay p;
    p.last.row = TabPlay::row(Context::Gameplay, Action::Jump);
    p.ask(TabAsk::What::Key, 0);  // no earlier At in this run of the mod
    p.stay(1200ms);
    CHECK(!p.said().waiting && !p.said().typed && p.kept.empty());
    p.press(Key::J);
    CHECK(!p.said().typed && p.kept.empty());
    p.open(Action::Jump);
    p.put(Key::K, 0);
    CHECK(p.kept.size() == 1 && p.said().keys == std::vector<std::string>{"K"});
}

TEST(play_tab_the_typed_key_is_dropped_without_take_or_when_the_page_leaves) {
    for (const auto how : {TabAsk::What::At, TabAsk::What::Leave, TabAsk::What::Key}) {
        TabPlay p;
        p.open(Action::Jump);
        p.ask(TabAsk::What::Key);
        p.press(Key::J);
        CHECK(p.said().typed == 1 && p.said().waiting && p.kept.empty());
        if (how == TabAsk::What::Key) p.stay(550ms);  // heartbeat, no answer about this key
        else p.ask(how);
        CHECK(!p.said().waiting && p.kept.empty());
        p.take(tab_no_slot);  // too late
        CHECK(!p.said().waiting && p.kept.empty() && p.name(Action::Jump) == "Jump: Space");
    }
}

TEST(play_tab_web_edit_between_typing_and_take_keeps_the_web_assignment) {
    for (const bool remove : {true, false}) {
        TabPlay p;
        p.open(Action::Jump);
        if (!remove) p.ask(TabAsk::What::Key, 0);
        const auto old = p.said().revision;
        p.press(remove ? Key::Backspace : Key::K);
        CHECK(p.said().typed == 1 && p.kept.empty());
        p.s.input = R"({"play":1,"id":5,"op":"keys","text":"version = 2\n[bindings.gameplay]\njump = J\n"})" "\n";
        p.s.advance(40ms);
        CHECK(p.kept.size() == 1 && !p.said().waiting && p.said().revision != old);
        p.incoming.push_back(tab_ask({TabAsk::What::Take, ++p.number, p.last.row, 0, old, p.said().typed}));
        expect_idle(p.s, 4);
        CHECK(p.kept.size() == 1 && p.said().keys == std::vector<std::string>{"J"});
    }
}

TEST(play_tab_repeated_take_after_a_refusal_counts_once_and_still_accepts_the_next_key) {
    for (const auto key : {Key::F3, Key::Space}) {
        TabPlay p;
        p.open(Action::Jump);
        p.put(key);
        const auto refused = p.said();
        CHECK(refused.how == (key == Key::F3 ? "reserved" : "same") && refused.waiting);
        p.stay(1200ms);
        CHECK(p.said() == refused && p.kept.empty());
        p.press(Key::J);
        CHECK(p.said().typed == refused.typed + 1);
        p.take(tab_no_slot);
        CHECK(!p.said().waiting && p.said().how == "added" && p.kept.size() == 1);
    }
}

TEST(play_tab_a_delayed_take_for_an_expired_deletion_cannot_remove_the_wrong_key) {
    TabPlay p;
    p.open(Action::Interact);
    p.put(Key::F);
    p.ask(TabAsk::What::At);
    CHECK(p.said().keys == std::vector<std::string>{"E", "F"});
    p.press(Key::Delete);  // on E, but its Take does not arrive
    const auto first = p.said();
    const auto late = tab_ask({TabAsk::What::Take, ++p.number, p.last.row, 0, first.revision, first.typed});
    p.stay(500ms);  // only page heartbeats get through, so the first Delete expires
    p.press(Key::Delete);  // on F
    CHECK(p.said().typed == first.typed + 1 && p.kept.size() == 1);
    p.incoming.push_back(late);
    expect_idle(p.s, 2);
    CHECK(p.kept.size() == 1 && p.said().keys == std::vector<std::string>{"E", "F"});
    CHECK(p.said().asked == p.number && p.said().revision == first.revision);
    p.remove(1, Key::Delete);  // a fresh Delete and its own Take still work
    CHECK(p.kept.size() == 2 && p.said().keys == std::vector<std::string>{"E"});
}

TEST(play_tab_web_edit_on_the_page_request_cannot_leave_the_wrong_names_on_return) {
    for (const auto first : {0u, 4u}) {  // different sizes, then two full pages with identical sizes
        TabPlay p;
        p.page(first);
        const auto before = p.said().names;
        p.s.input = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = J\n"})" "\n";
        p.page(first + 1);
        CHECK(p.kept.size() == 1 && p.said().names.front().starts_with(first ? "Hold ~INPUT_SCRIPT_RDOWN~:" : "Fire:"));
        p.page(first);
        CHECK(p.said().names == before);
        p.page(first);
        CHECK(p.said().names == before);
    }
}

TEST(raw_tap_stays_short_and_a_second_press_after_80_ms_waits_for_the_rest) {
    for (bool repeat : {false, true}) {
        auto config = default_config();
        config.edit(Context::Gameplay, Action::TapCross) = {Key::J};
        Session s(600s, config);
        s.choose(f2);
        s.advance(80ms);
        for (int tick = 0; tick < 40; ++tick) {
            if (tick == 0 || (repeat && tick == 10)) s.keys(TabPlay::usage(Key::J));
            if (repeat && (tick == 3 || tick == 13)) s.keys();
            CHECK(s.step());
            // With 8 ms frames a tap ends at 64 ms and the second can start at 104 ms.
            const bool tapping = tick < 8 || (repeat && tick >= 13 && tick < 21);
            CHECK(Hid::report.buttons == (tapping ? cross : 0));
        }
        s.keys();
        s.advance(120ms);
        CHECK(Hid::neutral());
    }
}

TEST(raw_hold_is_at_least_550_ms_from_the_last_press_and_lasts_for_a_longer_key) {
    for (const auto release : {2, 90}) {
        auto config = default_config();
        config.edit(Context::Vehicle, Action::HoldCross) = {Key::J};
        Session s(600s, config);
        s.choose(f3);
        s.advance(80ms);
        for (int tick = 0; tick < 130; ++tick) {
            if (tick == 0 || tick == 20) s.keys(TabPlay::usage(Key::J));
            if (tick == 2 || tick == 20 + release) s.keys();
            CHECK(s.step());
            const bool held = tick < 20 + std::max(release, 69);  // first report at or after 550 ms
            CHECK(Hid::report.buttons == (held ? cross : 0));
        }
    }
}

TEST(raw_dpad_up_holds_for_550_ms_or_the_key_and_ends_with_either_wheel) {
    for (auto context : {Context::Gameplay, Context::Vehicle}) {
        const Byte radio = context == Context::Gameplay ? TabPlay::usage(Key::Left) : q;
        struct Case { Scope scope; Byte opener; unsigned button; };
        for (auto c : {Case{context, 0, 0}, Case{Layer::WeaponWheel, tab, l1}, Case{Layer::Radio, radio, left}}) {
            auto config = default_config();
            config.edit(c.scope, Action::HoldUp) = {Key::J};
            Session s(600s, config);
            s.choose(context == Context::Gameplay ? f2 : f3);
            s.keys(c.opener);
            s.advance(400ms);
            CHECK(Hid::report.buttons == c.button);
            const auto expect = [&](unsigned buttons, Time duration) {
                for (Time elapsed = frame; elapsed <= duration; elapsed += frame)
                    CHECK(s.step() && Hid::report.buttons == buttons);
            };
            const auto press = [&] {
                s.keys(c.opener, TabPlay::usage(Key::J));
                expect(c.button | up, frame);
            };
            press();
            s.keys(c.opener);
            expect(c.button | up, 550ms);
            expect(c.button, frame);  // first report after 550 ms, at 552 ms
            press();
            expect(c.button | up, 720ms);
            s.keys(c.opener);
            expect(c.button, 80ms);
            if (!c.scope.is_layer()) continue;
            press();
            s.keys(c.opener);
            expect(c.button | up, 80ms);
            s.keys();
            expect(0, 600ms);
        }
    }
}

TEST(ordinary_dpad_up_follows_the_key_without_the_raw_hold) {
    for (auto mode : {f2, f3}) {
        Session s;
        s.choose(mode);
        s.keys(TabPlay::usage(Key::Up));
        for (int tick = 0; tick < 10; ++tick) CHECK(s.step() && Hid::report.buttons == up);
        s.keys();
        for (int tick = 0; tick < 80; ++tick) CHECK(s.step() && Hid::neutral());
    }
}

TEST(raw_dpad_right_rejected_by_the_radio_never_cancels_its_opener) {
    for (auto mode : {f2, f3}) {
        auto config = default_config();
        config.edit(Layer::Radio, Action::HoldRight) = {Key::J};
        Session s(600s, config);
        s.choose(mode);
        const auto opener = mode == f2 ? TabPlay::usage(Key::Left) : q;
        s.keys(opener);
        s.advance(400ms);
        CHECK(Hid::report.buttons == left);
        s.keys(opener, TabPlay::usage(Key::J));
        for (int tick = 0; tick < 85; ++tick) {
            if (tick == 2) s.keys(opener);
            CHECK(s.step() && Hid::report.buttons == left);
        }
        s.keys();
        CHECK(s.step() && Hid::neutral());
    }
}

TEST(raw_dpad_extension_gives_way_to_an_opposite_key_and_does_not_return) {
    struct Case { Action hold, opposite; unsigned first, next; };
    for (auto c : {Case{Action::HoldUp, Action::PadDown, up, down}, Case{Action::HoldDown, Action::PadUp, down, up},
                   Case{Action::HoldLeft, Action::PadRight, left, right}, Case{Action::HoldRight, Action::PadLeft, right, left}}) {
        auto config = default_config();
        config.edit(Context::Gameplay, c.hold) = {Key::J};
        config.edit(Context::Gameplay, c.opposite) = {Key::K};
        Session s(600s, config);
        s.choose(f2);
        s.keys(TabPlay::usage(Key::J));
        CHECK(s.step() && Hid::report.buttons == c.first);
        s.keys();
        s.advance(80ms);
        CHECK(Hid::report.buttons == c.first);
        s.keys(TabPlay::usage(Key::K));
        for (int tick = 0; tick < 10; ++tick) CHECK(s.step() && Hid::report.buttons == c.next);
        s.keys();
        for (int tick = 0; tick < 80; ++tick) CHECK(s.step() && Hid::neutral());
    }
}

TEST(raw_hold_r2_in_the_wheel_cannot_become_a_shot_on_close_even_inside_the_minimum_press) {
    auto config = default_config();
    config.edit(Layer::WeaponWheel, Action::HoldR2) = {Key::J};
    Session s(600s, config);
    s.choose(f2);
    s.keys(tab);
    s.advance(560ms);
    CHECK(Hid::report.buttons == l1);
    s.keys(tab, TabPlay::usage(Key::J));
    s.advance(16ms);
    CHECK(Hid::report.buttons == (l1 | r2) && Hid::report.r2 == 255);
    s.keys(tab);
    CHECK(s.step() && Hid::report.buttons == (l1 | r2));
    s.keys();
    for (int i = 0; i < 80; ++i) CHECK(s.step() && Hid::neutral());
}

TEST(raw_buttons_do_not_make_the_weapon_wheel_take_over_look_behind) {
    const auto layout = candidate_layout();
    LayerSet wheel;
    wheel.set(index(Layer::WeaponWheel));
    const auto row = layout.row(Context::Gameplay, "", wheel);
    CHECK(row[index(Action::TapR3)].has(PadOutput::R3));
    CHECK(!layout.covered(Context::Gameplay, row, wheel, Action::LookBehind));
    CHECK(layout.covered(Context::Gameplay, row, wheel, Action::Fire));
    auto config = default_config();
    config.edit(Context::Gameplay, Action::LookBehind) = {Key::J};  // C already belongs to the wheel
    Session s(600s, config);
    s.choose(f2);
    s.keys(tab);
    s.advance(400ms);
    s.keys(tab, TabPlay::usage(Key::J));
    s.advance(80ms);
    CHECK(Hid::report.buttons == (l1 | 0x4));  // L1 and R3
}

TEST(raw_every_button_and_stick_direction_maps_in_play_and_the_wheels) {
    constexpr PadOutput buttons[]{PadOutput::Cross, PadOutput::Circle, PadOutput::Square, PadOutput::Triangle,
                                  PadOutput::L1, PadOutput::R1, PadOutput::L2, PadOutput::R2, PadOutput::L3,
                                  PadOutput::R3, PadOutput::Touchpad, PadOutput::Options};
    constexpr PadOutput sticks[]{PadOutput::LeftStickUp, PadOutput::LeftStickDown, PadOutput::LeftStickLeft, PadOutput::LeftStickRight,
                                 PadOutput::RightStickUp, PadOutput::RightStickDown, PadOutput::RightStickLeft, PadOutput::RightStickRight};
    const auto layout = candidate_layout();
    for (auto context : {Context::Gameplay, Context::Vehicle}) {
        for (auto layer : {Layer::Count, Layer::WeaponWheel, Layer::Radio}) {
            LayerSet layers;
            if (layer != Layer::Count) layers.set(index(layer));
            const auto row = layout.row(context, "", layers);
            const auto maps = [&](Action action, PadOutput button) {
                CHECK(row[index(action)].set.count() == 1 && row[index(action)].has(button));
                if (layer != Layer::Count) CHECK(layout.in_layer(context, layer, action));
            };
            for (std::size_t i = 0; i < std::size(buttons); ++i) {
                maps(static_cast<Action>(index(Action::TapCross) + i), buttons[i]);
                maps(static_cast<Action>(index(Action::HoldCross) + i), buttons[i]);
            }
            maps(Action::HoldUp, PadOutput::Up);
            maps(Action::HoldDown, PadOutput::Down);
            maps(Action::HoldLeft, PadOutput::Left);
            maps(Action::HoldRight, PadOutput::Right);
            for (std::size_t i = 0; i < std::size(sticks); ++i)
                maps(static_cast<Action>(index(Action::LeftStickUp) + i), sticks[i]);
        }
    }
}

TEST(raw_a_late_tap_after_a_long_key_press_still_gets_its_full_time) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::TapR3) = {Key::J};
    Session s(600s, config);
    s.choose(f2);
    s.advance(80ms);
    for (int tick = 0; tick < 130; ++tick) {
        if (tick == 0 || tick == 100) s.keys(TabPlay::usage(Key::J));
        if (tick == 75 || tick == 102) s.keys();
        CHECK(s.step());
        CHECK(Hid::report.buttons == (tick < 8 || (tick >= 100 && tick < 108) ? 0x4u : 0u));
    }
}

TEST(raw_an_unfinished_hold_cannot_start_a_new_action_when_aim_opens) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::HoldR1) = {Key::J};
    Session s(600s, config);
    s.choose(f2);
    s.advance(80ms);
    s.keys(TabPlay::usage(Key::J));
    CHECK(s.step() && Hid::report.buttons == r1);
    s.keys();
    CHECK(s.step() && Hid::report.buttons == r1);
    s.pointer(2);
    for (int i = 0; i < 80; ++i) CHECK(s.step() && Hid::report.buttons == l2_button);
}

TEST(phone_closing_discards_waiting_notches_even_when_up_was_held_at_close) {
    MapPlay p;
    p.hear(prompt_phone_open, frame);
    p.wheel(4);
    CHECK(Hid::report.buttons == up);
    p.s.keys(TabPlay::usage(Key::Up));
    p.s.advance(16ms);
    p.hear(prompt_phone_closed, frame);
    p.s.advance(16ms);
    p.s.keys();
    p.s.advance(40ms);
    for (int i = 0; i < 60; ++i) CHECK(p.s.step() && Hid::neutral());
}

TEST(phone_a_notch_bound_to_a_hold_is_one_continuous_press_and_stops_on_close) {
    for (auto button : {up, down}) {
        MapPlay p;
        // Bind the opposite direction so an extra phone step cannot hide behind the hold.
        p.s.input = button == up ? R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\nhold_up = WheelDown\n"})" "\n"
                                 : R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\nhold_down = WheelUp\n"})" "\n";
        p.s.advance(100ms);
        CHECK(field(p.s.records("pad_config").back(), "ok", Json::Type::Boolean).boolean);
        p.hear(prompt_phone_open, frame);
        const Byte notch = button == up ? 255 : 1;
        p.wheel(notch);
        for (int tick = 0; tick < 85; ++tick) {
            CHECK(Hid::report.buttons == (frame * tick < 550ms ? button : 0));
            CHECK(p.s.step());
        }
        p.wheel(notch);
        CHECK(Hid::report.buttons == button);
        p.hear(prompt_phone_closed, frame);
        CHECK(Hid::neutral());
        for (int tick = 0; tick < 80; ++tick) CHECK(p.s.step() && Hid::neutral());
    }
}

TEST(phone_vertical_holds_survive_changing_screens_but_end_on_close_from_scroll) {
    for (auto button : {up, down}) {
        MapPlay p;
        p.s.input = button == up ? R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\nhold_up = J\n"})" "\n"
                                 : R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\nhold_down = J\n"})" "\n";
        p.s.advance(100ms);
        CHECK(field(p.s.records("pad_config").back(), "ok", Json::Type::Boolean).boolean);
        p.hear(prompt_phone_scrolls, frame);
        p.s.keys(TabPlay::usage(Key::J));
        CHECK(p.s.step() && Hid::report.buttons == button);
        p.s.keys();
        p.s.advance(80ms);
        CHECK(Hid::report.buttons == button);
        p.hear(prompt_phone_open, frame);
        CHECK(Hid::report.buttons == button);
        p.hear(prompt_phone_scrolls, frame);
        CHECK(Hid::report.buttons == button);
        p.hear(prompt_phone_closed, frame);
        CHECK(Hid::neutral());
        for (int tick = 0; tick < 80; ++tick) CHECK(p.s.step() && Hid::neutral());
    }
}

TEST(phone_an_opposite_notch_ends_a_dpad_hold_after_key_release) {
    for (auto button : {up, down}) {
        MapPlay p;
        p.s.input = button == up ? R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\nhold_up = J\n"})" "\n"
                                 : R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\nhold_down = J\n"})" "\n";
        p.s.advance(100ms);
        CHECK(field(p.s.records("pad_config").back(), "ok", Json::Type::Boolean).boolean);
        p.hear(prompt_phone_open, frame);
        p.s.keys(TabPlay::usage(Key::J));
        CHECK(p.s.step() && Hid::report.buttons == button);
        p.s.keys();
        p.s.advance(80ms);
        CHECK(Hid::report.buttons == button);
        p.wheel(button == up ? 255 : 1);
        const auto opposite = button == up ? down : up;
        for (int tick = 0; tick < 80; ++tick) {
            CHECK(Hid::report.buttons == (tick < 5 ? opposite : 0));
            CHECK(p.s.step());
        }
    }
}

TEST(phone_a_notch_bound_to_a_dpad_direction_counts_only_once_in_its_bound_direction) {
    for (auto button : {up, down}) {
        MapPlay p;
        p.s.input = button == up ? R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\npad_up = WheelUp\n"})" "\n"
                                 : R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\npad_down = WheelUp\n"})" "\n";
        p.s.advance(100ms);
        CHECK(field(p.s.records("pad_config").back(), "ok", Json::Type::Boolean).boolean);
        p.hear(prompt_phone_open, frame);
        p.wheel(1);
        CHECK(Hid::report.buttons == button);
        for (int tick = 0; tick < 30; ++tick) {
            CHECK(p.s.step());
            CHECK(Hid::report.buttons == (tick < 4 ? button : 0));
        }
    }
}

TEST(play_tab_replacing_and_removing_a_radio_only_key_leave_the_weapon_wheel_at_default) {
    const TabKey row{Layer::WeaponWheel, Action::TapCross, Layer::Radio};
    auto initial = default_config();
    initial.edit(Layer::Radio, Action::TapCross) = {Key::J};
    CHECK(!usual_keys(initial, row));
    const auto changed = put_key(initial, row, 0, Key::K);
    auto expected = initial;
    expected.edit(Layer::Radio, Action::TapCross) = {Key::K};
    CHECK(changed.config == expected);
    const auto removed = remove_key(*changed.config, row, 0);
    expected.edit(Layer::Radio, Action::TapCross).clear();
    CHECK(removed.config == expected && usual_keys(*removed.config, row));
}

TEST(play_tab_changing_one_wheel_key_preserves_hidden_and_differently_triggered_keys) {
    const TabKey row{Layer::WeaponWheel, Action::TapCross, Layer::Radio};
    auto initial = default_config();
    initial.edit(row.scope, row.action) = {Key::J, Key::K, Key::L, Key::O};
    initial.edit(*row.also, row.action) = {Key::P, {Key::K, Trigger::Hold}};
    CHECK(!has_errors(validate(initial)));
    const auto removed = remove_key(initial, row, 0);
    CHECK(removed.config);
    CHECK(removed.config->keys(row.scope, row.action) == std::vector<Binding>{Key::K, Key::L, Key::O});
    CHECK(removed.config->keys(*row.also, row.action) == initial.keys(*row.also, row.action));
    CHECK(tab_bindings(*removed.config, row) == std::vector<Binding>{Key::K, Key::L, Key::O, Key::P});
    const auto replaced = put_key(*removed.config, row, 3, Key::U);
    CHECK(replaced.config);
    CHECK(replaced.config->keys(row.scope, row.action) == removed.config->keys(row.scope, row.action));
    CHECK(replaced.config->keys(*row.also, row.action) == std::vector<Binding>{Key::U, {Key::K, Trigger::Hold}});
}

TEST(play_tab_malformed_page_and_reset_questions_do_not_change_settings) {
    TabPlay p;
    p.open(Action::Jump);
    p.put(Key::J);
    const auto before = p.said();
    const auto valid = tab_page_ask({1, 237, true, before.revision});
    CHECK(read_tab_page_ask(valid));
    for (const auto& [good, bad] : std::array<std::pair<std::string, std::string>, 7>{{
             {"\"page\":1", "\"page\":" + std::to_string(tab_keys().size())}, {"\"page\":1", "\"page\":false"}, {"237", "-1"}, {"237", "0.5"},
             {"true", "1"}, {"\"seen\"", "\"wrong\""}, {"}", ""}}}) {
        auto damaged = valid;
        damaged.replace(damaged.find(good), good.size(), bad);
        CHECK(!read_tab_page_ask(damaged));
        p.incoming.push_back(damaged);
    }
    p.s.advance(100ms);
    CHECK(p.incoming.empty() && p.kept.size() == 1 && p.said() == before);
}
