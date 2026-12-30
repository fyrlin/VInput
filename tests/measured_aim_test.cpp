// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// From the mouse's interrupt reports to the two streams and the controller a game would see.
#include "../src/json.hpp"
#include "pad_test.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include "test.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;

namespace {
using Hid = console::SimulatedHid;
using Byte = std::uint8_t;
constexpr Byte f1 = 0x3a, f2 = 0x3b, f3 = 0x3c, f4 = 0x3d, f5 = 0x3e, tab = 0x2b, q = 0x14;
constexpr Time frame = 8ms;

const Json& field(const Json& obj, std::string_view key, Json::Type type) {
    const auto* v = obj.find(key);
    if (!v || !v->is(type)) fail_check(__FILE__, __LINE__, "missing or wrong type for " + std::string(key));
    return *v;
}
double number(const Json& obj, std::string_view key) { return field(obj, key, Json::Type::Number).number; }
const std::string& str(const Json& obj, std::string_view key) { return field(obj, key, Json::Type::String).text; }

using XY = std::array<double, 2>;
XY pair(const Json& obj, std::string_view key) {
    const auto& v = field(obj, key, Json::Type::Array).items;
    CHECK(v.size() == 2 && v[0].is(Json::Type::Number) && v[1].is(Json::Type::Number));
    return {v[0].number, v[1].number};
}
void expect(const Json& obj, std::string_view key, XY wanted) {
    const auto got = pair(obj, key);
    const double tolerance = key == "degrees" || key == "after_deg" ? 0.00051 : 0;  // rounded to thousandths
    for (std::size_t i = 0; i < 2; ++i) {
        if (std::abs(got[i] - wanted[i]) > tolerance)
            fail_check(__FILE__, __LINE__, std::string(key) + "[" + std::to_string(i) + "] = " +
                       std::to_string(got[i]) + ", expected " + std::to_string(wanted[i]));
    }
}
void accounting(const Json& a, bool smoothed) {
    const auto raw = pair(a, "raw"), blocked = pair(a, "blocked"), other = pair(a, "other");
    const auto skipped = pair(a, "skipped"), sent = pair(a, "sent");
    for (std::size_t i = 0; i < 2; ++i) CHECK(raw[i] == blocked[i] + other[i] + skipped[i] + sent[i]);
    CHECK(str(a, "consumed") == "no_interface" && str(a, "aim_status") == "unavailable");
    expect(a, "to_game", {});
    if (!smoothed) expect(a, "degrees", {sent[0] * 0.022, -sent[1] * 0.022});
}

void queue(SimulatedDevice& mouse, int x, int y, Byte buttons = 0) {
    const auto a = static_cast<std::uint16_t>(x), b = static_cast<std::uint16_t>(y);
    mouse.waiting[0x81].push_back({buttons, 0, 0, 0, static_cast<Byte>(a), static_cast<Byte>(a >> 8),
                                  static_cast<Byte>(b), static_cast<Byte>(b >> 8)});
}

struct Run {
    SimulatedBus bus;
    SimulatedDevice& keyboard = bus.devices["keyboard"];
    SimulatedDevice& mouse = bus.devices["mouse"];
    console::HidPad pad{Hid::call, Hid::clock};
    std::unique_ptr<PadTest> test;
    bool stick_moved = false, smoothed = false;
    std::vector<Json> aim, moves;
    std::vector<Time> logged;
    std::string command;

    explicit Run(AimBackend mode = AimBackend::Native, FactSource* facts = nullptr, double smoothing = 0) {
        Hid::reset();
        Hid::now = 1s;
        keyboard = simulated_keyboard();
        mouse = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
        PadTestOptions opt;
        opt.mode = PadTestOptions::Mode::Play;
        opt.measure = true;
        opt.config.aim.backend = mode;
        opt.config.native_aim.smoothing_ms = smoothing;
        smoothed = smoothing > 0;
        opt.facts = facts;
        opt.facts_from = "simulated";
        opt.live = [&](const std::string& line) { return record(line, true); };
        opt.read = [&] { return std::exchange(command, {}); };
        test = std::make_unique<PadTest>(pad, bus, opt,
            [&](const std::string& line) { return record(line, false); },
            [](Time dt) { return Hid::now += dt; });
        test->start(Hid::now);
        advance(64ms);
        CHECK(Hid::neutral() && Hid::handle >= 0);
        CHECK(keyboard.initialised && mouse.initialised);
    }
    void step(Time dt = frame) {
        Hid::now += dt;
        CHECK(test->step(Hid::now));
        if (Hid::report.right_x != 128 || Hid::report.right_y != 128) stick_moved = true;
    }
    void advance(Time duration) {
        const auto until = Hid::now + duration;
        while (Hid::now < until) step(std::min(frame, until - Hid::now));
    }
    void key(Byte code = 0) {
        keyboard.waiting[0x81].push_back({0, 0, code, 0, 0, 0, 0, 0});
        step();
    }
    void choose(Byte code) {
        key(code);
        key();
    }
    void motion(int x, int y, Time dt = frame, Byte buttons = 0) {
        queue(mouse, x, y, buttons);
        step(dt);
    }
    void stop() {
        test->stop("done", Hid::now);
        CHECK(Hid::handle < 0 && Hid::removed_neutral);
        CHECK(!mouse.initialised && !keyboard.initialised);
    }

    bool record(const std::string& line, bool live) {
        auto obj = parse_json(line);
        CHECK(obj && number(*obj, "diag") == 1);
        const auto& type = str(*obj, "type");
        if (type == "pad_aim") {
            accounting(*obj, smoothed);
            CHECK(number(*obj, "time_us") == static_cast<double>(Hid::now.count()));
            if (!live) logged.push_back(Hid::now);
            aim.push_back(std::move(*obj));
        } else if (type == "pad_move") {
            CHECK(!live);
            moves.push_back(std::move(*obj));
        }
        return true;
    }
    const Json& latest() const {
        CHECK(!aim.empty());
        return aim.back();
    }
};
}  // namespace

TEST(measured_aim_signed_counts_at_high_and_low_report_rates) {
    for (const Time tick : {1ms, 8ms}) {
        for (const int ms : {32, 128, 1024}) {
            Run r;
            r.choose(f2);
            const int count = ms / static_cast<int>(tick / 1ms);
            for (int i = 0; i < count; ++i) r.motion(-3072 / count, 4096 / count, tick);
            r.advance(192ms);
            CHECK(r.moves.empty());
            r.advance(1s);
            CHECK(!r.stick_moved && r.moves.size() == 1);
            const auto& move = r.moves.front();
            CHECK(number(move, "ms") == ms && number(move, "reports") == count);
            CHECK(number(move, "peak") == 5120000 / ms);
            expect(move, "after_deg", {});
            field(move, "stick_tail_ms", Json::Type::Null);
            for (const auto* record : {&move, &r.latest()}) {
                expect(*record, "raw", {-3072, 4096});
                expect(*record, "sent", {-3072, 4096});
                expect(*record, "degrees", {-67.584, -90.112});
            }
            CHECK(str(r.latest(), "backend") == "native" && str(r.latest(), "aim_in_use") == "none");
            CHECK(number(r.latest(), "usb_lost") == 0);
            r.stop();
        }
    }
}

TEST(measured_aim_rate_excludes_idle_and_button_only_reports) {
    Run r;
    r.choose(f3);
    r.advance(1s);
    for (int i = 0; i < 2100; ++i) r.motion(-2, 3, 1ms);
    CHECK(number(r.latest(), "motion_hz") == 1000);
    for (int i = 0; i < 2300; ++i) r.motion(0, 0, 1ms, (i / 100) % 2 ? 2 : 0);
    CHECK(number(r.latest(), "motion_hz") == 0);
    CHECK(r.moves.size() == 1 && number(r.moves[0], "reports") == 2100);
    expect(r.latest(), "sent", {-4200, 6300});
    CHECK(!r.stick_moved);
    CHECK(r.logged.size() == 6 && r.aim.size() >= 53 && r.aim.size() <= 56);
    for (std::size_t i = 1; i < r.logged.size(); ++i) CHECK(r.logged[i] - r.logged[i - 1] == 1s);
    // Each second's log entry is also a sample in the live stream.
    for (std::size_t i = 1; i < r.aim.size(); ++i) {
        const auto dt = number(r.aim[i], "time_us") - number(r.aim[i - 1], "time_us");
        CHECK(dt >= 64000 && dt < 108000);  // the log can arrive before the next 100 ms tick
    }
    r.stop();
}

TEST(measured_aim_separates_takeover_menu_first_frame_and_program_stall) {
    Run r;
    r.motion(2, -1);  // not enough to take over from a controller
    r.advance(224ms);
    expect(r.latest(), "blocked", {2, -1});
    r.choose(f1);
    r.motion(20, -30);
    r.advance(224ms);
    CHECK(std::exchange(r.stick_moved, false));  // in a menu the mouse moves the right stick, and never after it
    // F2 and the first motion are both between controller updates.
    r.keyboard.waiting[0x81].push_back({0, 0, f2, 0, 0, 0, 0, 0});
    r.step(1ms);
    r.motion(5, 7, 1ms);
    r.step(6ms);
    r.key();
    r.motion(71, -41);
    r.advance(224ms);
    expect(r.latest(), "skipped", {5, 7});
    expect(r.latest(), "sent", {71, -41});
    r.motion(-17, 9, 150ms);  // longer than pad_silence
    r.motion(300, 400);
    r.advance(224ms);
    const auto& a = r.latest();
    expect(a, "raw", {381, 344});
    expect(a, "blocked", {2, -1});
    expect(a, "other", {20, -30});
    expect(a, "skipped", {-12, 16});
    expect(a, "sent", {371, 359});
    expect(a, "degrees", {8.162, -7.898});
    CHECK(!r.stick_moved && r.moves.size() == 4);
    expect(r.moves[2], "raw", {76, -34});
    expect(r.moves[3], "raw", {283, 409});
    expect(r.moves[3], "sent", {300, 400});
    r.stop();
}

TEST(measured_aim_loss_cancels_only_unread_counts_and_never_counts_failed_bytes) {
    Run r;
    r.choose(f2);
    r.motion(300, -400);
    r.motion(120, -240, 1ms);
    r.mouse.next_transfer_status = 22;  // stalled
    r.motion(-300, -550, 1ms);
    r.mouse.next_transfer_status = 5;   // cancelled during normal operation
    r.motion(-5000, 1400, 1ms);
    r.mouse.waiting[0x82].push_back({0x7f, 0});  // unknown report ID
    r.motion(-9, 55, 1ms);
    r.step(4ms);
    r.advance(224ms);
    const auto& a = r.latest();
    CHECK(number(a, "usb_lost") == 3);
    expect(a, "raw", {411, -585});
    expect(a, "sent", {291, -345});
    expect(a, "skipped", {120, -240});
    CHECK(r.moves.size() == 1 && number(r.moves[0], "reports") == 3);
    expect(r.moves[0], "raw", {411, -585});
    expect(r.moves[0], "sent", {291, -345});
    r.mouse.plugged = false;
    r.advance(224ms);
    CHECK(!r.mouse.initialised && number(r.latest(), "usb_lost") == 3);
    expect(r.latest(), "raw", {411, -585});
    CHECK(!r.stick_moved);
    r.stop();
}

TEST(measured_aim_unplug_between_frames_keeps_the_other_mouse_and_totals_on_replug) {
    Run r;
    auto& second = r.bus.devices["second"];
    second = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
    r.advance(1104ms);
    CHECK(second.initialised);
    r.choose(f3);
    r.motion(-50, 20);
    queue(second, 400, 200);
    r.motion(-300, -100, 1ms);
    r.mouse.plugged = false;
    queue(second, -7, 3);
    r.step(1ms);
    r.step(6ms);
    r.advance(224ms);
    CHECK(!r.mouse.initialised && second.initialised);
    expect(r.latest(), "raw", {43, 123});
    expect(r.latest(), "skipped", {-300, -100});
    expect(r.latest(), "sent", {343, 223});
    CHECK(r.moves.size() == 1 && number(r.moves.front(), "reports") == 4);
    r.mouse.plugged = true;
    for (auto& driver : r.mouse.drivers) driver.second = true;
    r.advance(1104ms);
    CHECK(r.mouse.initialised && second.initialised);
    queue(second, 32767, -32768);
    r.motion(-32768, 32767);
    r.advance(224ms);
    CHECK(r.moves.size() == 2 && number(r.moves.back(), "reports") == 2);
    expect(r.moves.back(), "raw", {-1, -1});
    expect(r.moves.back(), "sent", {-1, -1});
    expect(r.latest(), "raw", {42, 122});
    expect(r.latest(), "sent", {342, 222});
    expect(r.latest(), "degrees", {7.524, -4.884});
    CHECK(!r.stick_moved && number(r.latest(), "usb_lost") == 0);
    r.stop();
}

TEST(measured_aim_native_uses_the_stick_only_for_the_wheel_or_minigame) {
    for (const auto& [mode, opener] : {std::pair{f2, tab}, std::pair{f3, tab}, std::pair{f3, q}}) {
        Run r;
        r.choose(mode);
        r.motion(17, -4);
        r.advance(224ms);
        CHECK(!r.stick_moved);
        r.key(opener);
        r.advance(320ms);
        r.motion(50, -40);
        CHECK(Hid::report.buttons == (opener == tab ? 0x400 : 0x80));
        CHECK(Hid::report.right_x > 128 && Hid::report.right_y < 128);
        r.advance(112ms);
        CHECK(str(r.latest(), "aim_in_use") == "stick");
        r.advance(112ms);
        expect(r.latest(), "other", {50, -40});
        expect(r.latest(), "sent", {17, -4});
        r.stick_moved = false;
        r.key();
        r.motion(9, 8);
        r.advance(224ms);
        CHECK(!r.stick_moved && str(r.latest(), "aim_in_use") == "none");
        expect(r.latest(), "sent", {26, 4});
        r.choose(f4);
        r.motion(200, 100);
        CHECK(Hid::report.right_x == 191 && Hid::report.right_y == 159);
        r.advance(1104ms);  // a held position must still produce a completed movement
        CHECK(r.moves.size() == 4);
        expect(r.moves[1], "sent", {});
        expect(r.moves[3], "sent", {});
        expect(r.latest(), "raw", {276, 64});
        expect(r.latest(), "other", {250, 60});
        expect(r.latest(), "sent", {26, 4});
        r.stop();
    }
}

TEST(measured_aim_missing_context_drops_only_that_motion) {
    struct Game : FactSource {
        bool known = true;
        GameFacts facts;
        std::optional<GameFacts> read(Time now) override {
            facts.time = now;
            return known ? std::optional(facts) : std::nullopt;
        }
    } game;
    game.facts.in_vehicle = false;
    Run r(AimBackend::Native, &game);
    r.choose(f5);
    r.advance(160ms);
    r.motion(10, -11);
    r.advance(224ms);
    game.known = false;
    r.advance(128ms);
    r.motion(100, 300);
    r.advance(224ms);
    CHECK(Hid::neutral());
    expect(r.latest(), "skipped", {100, 300});
    game.known = true;
    game.facts.in_vehicle = true;
    r.advance(160ms);
    r.motion(-170, 30);
    r.advance(224ms);
    CHECK(r.moves.size() == 3 && !r.stick_moved);
    expect(r.moves[1], "sent", {});
    expect(r.moves[2], "sent", {-170, 30});
    expect(r.latest(), "raw", {-60, 319});
    expect(r.latest(), "sent", {-160, 19});
    expect(r.latest(), "degrees", {-3.52, -0.418});
    r.stop();
}

TEST(measured_aim_changing_to_native_cuts_off_the_stick_during_a_turn) {
    for (const auto backend : {AimBackend::Auto, AimBackend::Stick}) {
        Run r(backend);
        r.choose(f3);
        r.motion(-2000, -500);
        CHECK(Hid::report.right_x < 128);
        r.advance(512ms);
        CHECK(str(r.latest(), "backend") == (backend == AimBackend::Auto ? "auto" : "stick"));
        CHECK(str(r.latest(), "aim_in_use") == "stick");
        CHECK(r.moves.size() == 1 && number(r.moves[0], "stick_tail_ms") > 0);
        expect(r.moves[0], "after_deg", {});
        expect(r.moves[0], "degrees", {-44, 11});
        r.motion(100, 100);
        CHECK(Hid::report.right_x > 128);
        r.command = R"({"play":1,"id":2,"op":"config","text":"version = 2\n[aim]\nbackend = native\n"})" "\n";
        r.stick_moved = false;
        r.step();
        r.motion(150, 90);
        r.advance(224ms);
        CHECK(!r.stick_moved && str(r.latest(), "backend") == "native" && str(r.latest(), "aim_in_use") == "none");
        CHECK(r.moves.size() == 2);
        expect(r.moves[1], "sent", {250, 190});
        expect(r.latest(), "sent", {-1750, -310});
        r.stop();
    }
}

TEST(measured_aim_native_smoothing_reports_what_turned_after_the_last_count) {
    Run r(AimBackend::Native, nullptr, 16);
    r.choose(f2);
    r.motion(-1000, -500);
    r.advance(400ms);
    CHECK(r.moves.size() == 1 && !r.stick_moved);
    const auto& move = r.moves.front();
    expect(move, "degrees", {-22, 11});
    // The part left after one 8 ms frame of a 16 ms exponential.
    expect(move, "after_deg", {-22 * std::exp(-0.5), 11 * std::exp(-0.5)});
    field(move, "stick_tail_ms", Json::Type::Null);
    expect(r.latest(), "degrees", {-22, 11});
    r.stop();
}
