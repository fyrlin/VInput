// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Automatic contexts, with a simulated game. Nothing here has been read from a real one.
#include "kbm/context_rules.hpp"
#include "kbm/layouts.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
#include <vector>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
GameFacts on_foot() {
    GameFacts f;
    f.paused = f.map_open = f.phone_open = f.parachuting = false;
    f.in_control = f.alive = true;
    f.minigame = "";
    f.seat = Seat::None;
    return f;
}
GameFacts seated(VehicleKind kind, Seat seat = Seat::Driver) {
    auto f = on_foot();
    f.seat = seat;
    f.vehicle = kind;
    return f;
}
struct Game : FactSource {
    std::optional<GameFacts> facts = on_foot();
    bool frozen = false;
    std::optional<GameFacts> read(Time now) override {
        if (facts && !frozen) facts->time = now;
        return facts;
    }
};
struct Pad : PadSink {
    PadState last;
    bool works = true;
    bool send(const PadState& s, Time) override { if (works) last = s; return works; }
    [[nodiscard]] bool neutral() const { return last == PadState{}; }
};
struct Rig {
    Game game;
    AutomaticContext automatic{game};
    AssumableSource source{&automatic, AssumableSource::Lasts::UntilCleared};
    Input input;
    Pad pad;
    GameLink link{input, source, pad, candidate_layout()};
    Time t{0};
    Rig() { tap(Key::F12); run(200ms); }
    void run(Time time) { for (const auto end = t + time; t < end;) link.update(t += 8ms); }
    void key(Key k, bool down) { input.key(k, down, t += 1ms); }
    void tap(Key k) { key(k, true); key(k, false); }
    Context context() { return input.snapshot(t).context; }
};
}  // namespace

TEST(context_rules_know_every_context) {
    using enum VehicleKind;
    const auto is = [](const GameFacts& f, Context c) { return context_of(f) == ContextAnswer{c, {}, NoContext::None}; };
    CHECK(is(on_foot(), Context::Gameplay));
    CHECK(is(seated(Car), Context::Vehicle) && is(seated(Motorcycle), Context::Motorcycle) && is(seated(Bicycle), Context::Bicycle));
    CHECK(is(seated(Boat), Context::Boat) && is(seated(Helicopter), Context::Helicopter) && is(seated(Plane), Context::Plane));
    CHECK(is(seated(Car, Seat::Passenger), Context::Passenger) && is(seated(Plane, Seat::Passenger), Context::Passenger));
    auto f = on_foot(); f.parachuting = true; CHECK(is(f, Context::Parachute));
    f = on_foot(); f.phone_open = true; CHECK(is(f, Context::Phone));
    f = seated(Car); f.phone_open = true; CHECK(is(f, Context::Vehicle));  // still steering
    f = seated(Car); f.minigame = "hotwire";
    CHECK(context_of(f) == (ContextAnswer{Context::Minigame, "hotwire", NoContext::None}));
    f.paused = true; CHECK(is(f, Context::Menu));   // over the minigame
    f.map_open = true; CHECK(is(f, Context::Map));  // and over the menu
    f.alive = false; f.in_control = false; CHECK(is(f, Context::Map));
}
TEST(context_rules_never_guess) {
    CHECK(context_of({}).why == NoContext::Incomplete);
    const auto without = [](auto member) { auto f = seated(VehicleKind::Car); (f.*member).reset(); return context_of(f); };
    for (const auto& a : {without(&GameFacts::paused), without(&GameFacts::map_open), without(&GameFacts::in_control), without(&GameFacts::alive),
                          without(&GameFacts::phone_open), without(&GameFacts::minigame), without(&GameFacts::parachuting), without(&GameFacts::seat),
                          without(&GameFacts::vehicle)})
        CHECK(!a.context && a.why == NoContext::Incomplete);
    auto f = on_foot(); f.alive = false; CHECK(context_of(f).why == NoContext::Dead);
    f = on_foot(); f.in_control = false; CHECK(context_of(f).why == NoContext::NotInControl);
    for (const auto s : {Seat::GettingIn, Seat::GettingOut}) CHECK(context_of(seated(VehicleKind::Car, s)).why == NoContext::ChangingSeat);
}
TEST(automatic_context_settles_and_is_lost_at_once) {
    Rig r;
    CHECK(r.context() == Context::Gameplay);
    r.key(Key::W, true); r.run(50ms);
    CHECK(r.pad.last.left.y == 1);
    r.game.facts = seated(VehicleKind::Car, Seat::GettingIn);
    r.run(8ms);
    CHECK(r.pad.neutral() && r.automatic.why() == NoContext::ChangingSeat);
    r.game.facts = seated(VehicleKind::Car);
    r.run(40ms);
    CHECK(r.pad.neutral() && r.automatic.why() == NoContext::Settling);
    r.run(100ms);
    CHECK(r.context() == Context::Vehicle && r.pad.neutral());  // W walked: it does not drive
    r.key(Key::W, false); r.key(Key::W, true); r.run(50ms);
    CHECK(r.pad.last.r2 == 1);
    // Flickering between two answers never settles.
    for (int i = 0; i < 40; ++i) {
        r.game.facts = i % 2 ? seated(VehicleKind::Car) : on_foot();
        r.run(16ms);
        CHECK(r.pad.neutral());
    }
}
TEST(a_shot_held_through_death_does_not_go_on) {
    Rig r;
    r.key(Key::MouseLeft, true); r.run(50ms);
    CHECK(r.pad.last.r2 == 1);
    r.game.facts->alive = false; r.run(8ms);
    CHECK(r.pad.neutral());
    r.run(2s);
    r.game.facts = on_foot(); r.run(300ms);
    CHECK(r.pad.neutral());
    r.key(Key::MouseLeft, false); r.run(20ms); r.key(Key::MouseLeft, true); r.run(20ms);
    CHECK(r.pad.last.r2 == 1);
}
TEST(lost_or_frozen_facts_give_a_neutral_controller) {
    for (const bool frozen : {false, true}) {
        Rig r;
        r.key(Key::W, true); r.run(50ms);
        if (frozen) r.game.frozen = true;
        else r.game.facts.reset();
        r.run(frozen ? game_state_lifetime + 20ms : 8ms);  // no facts at all: at once
        CHECK(r.pad.neutral() && r.automatic.why() == NoContext::NoFacts);
        r.game.frozen = false;
        r.game.facts = on_foot();
        r.run(40ms); CHECK(r.pad.neutral());
        r.run(100ms); CHECK(r.pad.last.left.y == 1);
    }
}
TEST(the_players_choice_overrides_a_wrong_answer_until_it_ends) {
    Rig r;
    r.source.assume(Context::Minigame, "hotwire");
    r.run(200ms);
    CHECK(r.context() == Context::Minigame && r.link.held_stick());
    r.game.facts.reset(); r.run(400ms);  // works without the game's answer too
    CHECK(r.context() == Context::Minigame && r.source.assumed());
    r.game.facts = seated(VehicleKind::Boat); r.run(200ms);
    CHECK(r.context() == Context::Minigame);
    r.source.assume(std::nullopt); r.run(200ms);
    CHECK(r.context() == Context::Boat && !r.link.held_stick());
}
TEST(a_change_by_hand_also_forgets_layers_meters_and_slow_steps) {
    using enum Context;
    for (const auto k : {Key::MouseRight, Key::Tab, Key::Q, Key::LAlt, Key::Grave, Key::Left}) {
        for (const auto& [from, to] : {std::pair{Gameplay, Vehicle}, std::pair{Vehicle, Gameplay}, std::pair{Vehicle, Minigame}, std::pair{Minigame, Vehicle}}) {
            Rig r;
            r.source.assume(from); r.run(50ms);
            r.key(k, true); r.run(300ms);
            r.source.assume(to, "hotwire"); r.run(50ms);
            const auto s = r.input.snapshot(r.t);
            CHECK(s.context == to && s.held.none() && s.layers.none() && !s.pressure.open && !s.ads);
            r.key(Key::W, true); r.run(50ms);
            CHECK(to == Vehicle ? r.pad.last.r2 == 1 : r.pad.last.left.y == 1);
        }
    }
}
TEST(a_change_by_hand_counts_from_the_very_first_input) {
    Game game;
    game.facts.reset();
    AssumableSource source;
    Input input;
    Pad pad;
    GameLink link(input, source, pad, candidate_layout());
    source.assume(Context::Menu);
    Time t{0};
    const auto run = [&](Time time) { for (const auto end = t + time; t < end;) link.update(t += 8ms); };
    run(64ms);
    input.key(Key::W, true, t += 1ms);
    source.assume(Context::Vehicle);
    run(100ms);
    CHECK(pad.neutral());
}
TEST(a_change_by_hand_lets_go_of_everything) {
    Rig r;
    r.source.assume(Context::Gameplay); r.run(50ms);
    r.key(Key::W, true); r.key(Key::MouseLeft, true); r.run(50ms);
    CHECK(r.pad.last.left.y == 1 && r.pad.last.r2 == 1);
    for (const auto c : {Context::Vehicle, Context::Minigame, Context::Gameplay, Context::Menu, Context::Vehicle}) {
        r.source.assume(c); r.run(100ms);
        CHECK(r.context() == c && r.pad.neutral());
    }
    // Nor does an interruption give the held key back.
    r.pad.works = false; r.run(40ms); r.pad.works = true; r.run(100ms);
    CHECK(r.pad.neutral());
    r.input.focus_lost(r.t += 1ms); r.run(40ms);
    r.input.focus_gained(r.t += 1ms); r.run(40ms);
    CHECK(r.pad.neutral());
    r.key(Key::W, false); r.key(Key::MouseLeft, false); r.key(Key::MouseLeft, true); r.run(20ms); r.key(Key::MouseLeft, false); r.run(100ms);
    r.key(Key::MouseLeft, true); r.run(20ms); r.key(Key::MouseLeft, false); r.run(100ms);
    r.key(Key::W, true); r.run(20ms);
    CHECK(r.pad.last.r2 == 1 && !r.pad.last.buttons[index(PadOutput::R1)]);
}

TEST(sprint_held_from_anywhere_does_not_pedal) {
    for (const auto from : {Context::Gameplay, Context::Menu, Context::Vehicle}) {
        Rig r;
        r.source.assume(from); r.run(50ms);
        r.key(Key::LShift, true); r.run(50ms);
        r.source.assume(std::nullopt);
        r.game.facts = seated(VehicleKind::Bicycle);
        r.run(400ms);
        CHECK(r.context() == Context::Bicycle && !r.input.snapshot(r.t).held[index(Action::Sprint)]);
    }
}

// Found by vito in review.
TEST(going_back_to_automatic_needs_a_new_press_for_what_is_held) {
    for (const bool to_car : {false, true}) {
        Rig r;
        r.game.facts = to_car ? seated(VehicleKind::Car) : on_foot();
        r.source.assume(to_car ? Context::Gameplay : Context::Vehicle); r.run(200ms);
        r.key(Key::MouseLeft, true); r.key(Key::W, true); r.run(50ms);
        CHECK(!r.pad.neutral());
        r.source.assume({}); r.link.refresh(r.t);
        for (int i = 0; i < 40; ++i) { r.run(8ms); CHECK(r.pad.last.r2 == 0 && r.pad.last.buttons.none()); }
        r.key(Key::MouseLeft, false); r.run(20ms); r.key(Key::MouseLeft, true); r.run(20ms);
        CHECK(!r.pad.neutral());
    }
}
TEST(a_loss_that_no_frame_saw_still_ends_what_is_held) {
    Rig r;
    r.key(Key::MouseLeft, true); r.run(50ms);
    CHECK(r.pad.last.r2 == 1);
    const auto facts = r.game.facts;
    r.game.facts.reset(); r.link.refresh(r.t += 1ms);
    r.game.facts = facts; r.link.refresh(r.t += 1ms);
    r.t += 58ms; r.link.update(r.t);
    r.run(200ms);
    CHECK(r.pad.last.r2 == 0);
}
