// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Consumers at different frame rates must agree on what the player did.
#include "kbm/replay.hpp"
#include "test.hpp"
#include <fstream>
#include <iterator>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
std::vector<ReplayEvent> parse(std::string_view text) {
    auto r = parse_replay(text);
    if (!r.error.empty()) throw std::runtime_error(r.error);
    return r.events;
}
std::vector<ReplayEvent> session() {
    std::ifstream in(std::string(KBM_SOURCE_DIR) + "/fixtures/session.replay");
    const std::string text(std::istreambuf_iterator<char>(in), {});
    CHECK(!text.empty());
    return parse(text);
}
struct Totals {
    ActionCounts presses{}, releases{}, completions{};
    Angles look;
    MouseCounts motion;
    std::int64_t wheel = 0;
};
Totals total(const std::vector<Frame>& frames) {
    Totals t;
    for (const auto& f : frames) {
        for (std::size_t i = 0; i < action_count; ++i) {
            t.presses[i] += f.presses[i]; t.releases[i] += f.releases[i]; t.completions[i] += f.completions[i];
        }
        t.look.yaw += f.look.yaw; t.look.pitch += f.look.pitch;
        t.motion.x += f.motion.x; t.motion.y += f.motion.y;
        t.wheel += f.wheel;
    }
    return t;
}
}  // namespace

TEST(session_is_identical_at_30_60_and_120_fps) {
    const auto events = session();
    std::vector<Totals> results;
    for (const int fps : {30, 60, 120}) {
        Input input;
        const auto frames = run_at_fps(input, events, fps);
        CHECK(static_cast<int>(frames.size()) >= fps);
        results.push_back(total(frames));
    }
    for (const auto& r : results) {
        CHECK(r.presses == results[0].presses && r.releases == results[0].releases);
        CHECK(r.completions == results[0].completions);
        CHECK(r.motion == results[0].motion && r.wheel == results[0].wheel);
        CHECK_NEAR(r.look.yaw, results[0].look.yaw);
        CHECK_NEAR(r.look.pitch, results[0].look.pitch);
        CHECK(r.presses[index(Action::Jump)] == 2 && r.presses[index(Action::Map)] == 2);  // open and close
        CHECK(r.presses[index(Action::SetWaypoint)] == 1 && r.presses[index(Action::Select)] == 0);
        CHECK(r.presses[index(Action::Fire)] == 0 && r.completions[index(Action::Interact)] == 1);
        CHECK(r.presses[index(Action::MoveForward)] == 3);  // initial, after the map, after the controller
    }
}
TEST(a_1000hz_mouse_loses_nothing_at_any_frame_rate) {
    std::string text = "down W\n";
    for (int ms = 1; ms <= 1000; ++ms) text += "@" + std::to_string(ms) + " mouse 3 -1\n";
    const auto events = parse(text);
    for (const int fps : {30, 60, 120}) {
        Input input;
        const auto frames = run_at_fps(input, events, fps);
        CHECK(static_cast<int>(frames.size()) == fps);
        CHECK(total(frames).motion == MouseCounts{3000, -1000});
        for (const auto& f : frames) CHECK(std::abs(static_cast<double>(f.motion.x) - 3000. / fps) <= 3);
    }
}
TEST(consumers_do_not_steal_from_each_other) {
    Input input;
    FrameReader a(input.snapshot(0us)), b(input.snapshot(0us));
    input.key(Key::Space, true, 1ms);
    input.mouse({40, 0}, 2ms);
    const auto fa = a.read(input.snapshot(3ms)), fb = b.read(input.snapshot(4ms));
    CHECK(fa.pressed(Action::Jump) && fb.pressed(Action::Jump) && fa.motion == fb.motion && fa.motion.x == 40);
}
TEST(resync_drops_the_backlog_and_old_snapshots_are_harmless) {
    Input input;
    const auto old = input.snapshot(0us);
    FrameReader reader(old);
    input.key(Key::Space, true, 1ms);
    input.mouse({500, 0}, 2ms);
    reader.resync(input.snapshot(3ms));
    CHECK(reader.read(input.snapshot(4ms)).motion == MouseCounts{});
    const auto f = reader.read(old);
    CHECK(f.motion == MouseCounts{} && !f.pressed(Action::Jump));
}
TEST(pulsed_buttons_show_every_tap_to_a_level_sampler) {
    PulsedButtons pulses;
    Frame f;
    const auto jump = index(Action::Jump);
    f.presses[jump] = 2;  // two taps, both already over
    std::string seen;
    for (int i = 0; i < 5; ++i) {
        seen += pulses.update(f)[jump] ? '1' : '0';
        f.presses[jump] = 0;
    }
    CHECK(seen == "10100");
}
TEST(pulsed_buttons_follow_holds_and_bound_the_backlog) {
    PulsedButtons pulses;
    Frame f;
    const auto fire = index(Action::Fire);
    f.presses[fire] = 1; f.held.set(fire);
    CHECK(pulses.update(f)[fire]);
    f.presses[fire] = 0;
    CHECK(pulses.update(f)[fire]);
    f.held.reset();
    CHECK(!pulses.update(f)[fire]);
    f.presses[fire] = 4'000'000'000u;
    int pressed = 0;
    for (int i = 0; i < 100; ++i) { pressed += pulses.update(f)[fire]; f.presses[fire] = 0; }
    CHECK(pressed == PulsedButtons::max_backlog);
}
TEST(replay_errors_name_the_line) {
    for (const char* bad : {"@5 down W\n@4 up W", "x\ndown Nope", "\nmouse 1.5 2", "\nmouse 1", "\nwarp 9", "\n@x down W",
                            "\ndown W extra", "\n@5", "\ncontext space", "\nprompt interact", "\nwheel", "\ndown WheelUp"}) {
        const auto r = parse_replay(bad);
        CHECK(!r.error.empty() && r.events.empty());
    }
    CHECK(parse_replay("\nwarp 9").error.starts_with("line 2:"));
}
TEST(original_smoke_fixture_still_parses) {
    std::ifstream in(std::string(KBM_SOURCE_DIR) + "/fixtures/smoke.txt");
    const std::string text(std::istreambuf_iterator<char>(in), {});
    CHECK(parse_replay(text).error.empty() && parse_replay(text).events.size() == 19);
}
TEST(vehicles_fixture_is_identical_at_30_60_and_120_fps) {
    std::ifstream in(std::string(KBM_SOURCE_DIR) + "/fixtures/vehicles.replay");
    const std::string text(std::istreambuf_iterator<char>(in), {});
    const auto events = parse(text);
    CHECK(!events.empty());
    for (const int fps : {30, 60, 120}) {
        Input input;
        const auto t = total(run_at_fps(input, events, fps));
        const auto s = input.snapshot(3s);
        CHECK(s.radial.confirmed == 1 && s.radial.selected == 2);
        CHECK(s.capture.captured == 1 && s.capture.key == Key::Mouse5);
        CHECK(t.presses[index(Action::RollRight)] == 1 && t.presses[index(Action::LeanForward)] == 1);
        CHECK(t.look == Angles{} && t.motion == MouseCounts{300, -20});
    }
}
