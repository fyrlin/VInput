// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The adapter for GTA VI against a simulated game. What the real game does is not shown here.
#include "kbm/gta6/adapter.hpp"
#include "kbm/gta6/more_facts.hpp"
#include "kbm/layouts.hpp"
#include "test.hpp"
#include <cmath>
#include <cstring>
#include <map>
#include <numbers>
#include <random>
using namespace kbm;
using namespace std::chrono_literals;
namespace at = gta6::v01_002_001;

namespace {
constexpr std::uint64_t base = 0x12340000, director = 0x7000000, table = 0x8000000;
// Memory, and a camera that follows the mailbox as the description of the hook says: every camera
// takes the difference once per picture, a second camera in the same picture gets the same one.
struct Game : gta6::GameProcess {
    std::optional<gta6::Identity> id = gta6::Identity{"PPSA38500", "01.002.001", base, 7};
    std::map<std::uint64_t, std::vector<std::byte>> blocks;
    double yaw = 0, pitch = 0, largest = 0;
    std::uint32_t picture = 1;
    int writes = 0, refused = 0;
    bool readable = true, writable = true;
    explicit Game(bool hooked = true) {
        put(base + at::camera_director, director);
        blocks[director].resize(0x1000);
        blocks[table].resize(40 * at::control_size);
        std::vector<std::byte> head(12);
        const std::uint32_t count = 40;
        std::memcpy(head.data(), &count, 4); std::memcpy(head.data() + 4, &table, 8);
        blocks[base + at::controls] = head;
        control(33, at::lockpick_two_sticks, false); control(5, at::lockpick_one_stick, false);
        gta6::Mailbox m{};
        if (hooked) m.magic = gta6::mailbox_magic;
        put(base + at::mailbox, m);
    }
    void put(std::uint64_t a, std::uint8_t v) { blocks[a] = {std::byte{v}}; }
    template <class T> void put(std::uint64_t a, const T& v) { auto& b = blocks[a]; b.resize(sizeof(T)); std::memcpy(b.data(), &v, sizeof(T)); }
    std::byte* find(std::uint64_t a, std::size_t n) {
        auto it = blocks.upper_bound(a);
        if (it == blocks.begin()) return nullptr;
        --it;
        return a + n <= it->first + it->second.size() ? it->second.data() + (a - it->first) : nullptr;
    }
    void control(std::uint32_t i, std::uint32_t hash, bool on) {
        const std::uint32_t state = on ? 2 : 0;
        std::memcpy(find(table + i * at::control_size + at::control_hash, 4), &hash, 4);
        std::memcpy(find(table + i * at::control_size + at::control_enabled, 4), &state, 4);
    }
    void vehicle(bool in) { *find(director + at::director_in_vehicle, 1) = std::byte{in}; }
    gta6::Mailbox& box() { return *reinterpret_cast<gta6::Mailbox*>(find(base + at::mailbox, sizeof(gta6::Mailbox))); }
    std::optional<gta6::Identity> identity() override { return id; }
    bool read(const gta6::Identity& run, std::uint64_t a, std::span<std::byte> into) override {
        const auto* from = readable && id == run ? find(a, into.size()) : nullptr;
        if (from) std::memcpy(into.data(), from, into.size());
        return from;
    }
    bool write_data(const gta6::Identity& run, std::uint64_t a, std::span<const std::byte> from) override {
        if (id != run) { ++refused; return false; }
        auto* to = writable ? find(a, from.size()) : nullptr;
        // Only the fields that are ours, and nothing else in the whole game.
        CHECK(a == base + at::mailbox + 4 || a == base + at::mailbox + 8);
        ++writes;
        if (to) std::memcpy(to, from.data(), from.size());
        return to;
    }
    // One camera update. `enabled` as it was when the call began: our write may come in between.
    void camera(std::uint32_t enabled) {
        auto& m = box();
        if (enabled == 0) { m.last_yaw = m.total_yaw; m.last_pitch = m.total_pitch; m.frame_yaw = m.frame_pitch = 0; return; }
        if (m.last_time != picture) {
            m.last_time = picture;
            m.frame_yaw = m.total_yaw - m.last_yaw; m.frame_pitch = m.total_pitch - m.last_pitch;
            m.last_yaw = m.total_yaw; m.last_pitch = m.total_pitch;
            yaw += m.frame_yaw; pitch += m.frame_pitch;  // the visible camera
            largest = std::max(largest, std::hypot(double{m.frame_yaw}, double{m.frame_pitch}));
        }
    }
    void draw() { ++picture; for (int i = 0; i < 2; ++i) { ++box().hits; camera(box().enabled); } }
};
struct ExtraFacts : FactSource {
    Game game{false};
    GameFacts facts;
    bool missing = false;
    gta6::MoreFacts more{*this, game};
    static constexpr std::uint64_t vehicle = 0x9000000;
    static constexpr std::uint32_t jump = 0xd9d0e1c0, turn = 0x8ec920bf;
    ExtraFacts() {
        game.writable = false;
        game.put(director + 0x298, vehicle);
        game.put(vehicle + 0x30, std::uint8_t{2});
        game.put(vehicle + 0xfa, std::uint8_t{8});
        facts.in_vehicle = false;
        facts.in_control = true;
        facts.ads = false;
    }
    std::optional<GameFacts> read(Time now) override {
        if (missing) return {};
        facts.time = now;
        return facts;
    }
    GameFacts sample(Time now) {
        const auto result = more.read(now);
        CHECK(result && result->time == now && result->in_control == true && result->ads == false);
        CHECK(!game.writes && !game.refused);
        return *result;
    }
    void header(std::uint32_t count, std::uint64_t pointer) {
        auto& bytes = game.blocks.at(base + at::controls);
        std::memcpy(bytes.data(), &count, sizeof count);
        std::memcpy(bytes.data() + sizeof count, &pointer, sizeof pointer);
    }
};

struct Pad : PadSink {
    PadState last;
    bool send(const PadState& s, Time) override { last = s; return true; }
};
struct Rig {
    Config config;
    Game game;
    gta6::Adapter adapter{game};
    AutomaticContext automatic{adapter, AutomaticContext::default_settle, ContextRules::Partial};
    AssumableSource source{&automatic, AssumableSource::Lasts::UntilCleared};
    Input input;
    Pad pad;
    GameLink link{input, source, pad, adapter, candidate_layout()};
    Time t{0}, drawn{0}, picture;
    bool drawing = true;
    explicit Rig(bool hooked = true, Config c = default_config(), Time picture_time = 33333us) : config(std::move(c)), game(hooked), input(config), picture(picture_time) {
        input.key(Key::F12, true, t += 1ms); input.key(Key::F12, false, t += 1ms);
        run(300ms);
    }
    void step() {
        t += 1ms;
        if (drawing && t >= drawn) { drawn += picture; if (drawn < t) drawn = t; game.draw(); }
        if (t.count() % 8000 == 0) link.update(t);
    }
    void run(Time time) { for (const auto end = t + time; t < end;) step(); }
    void key(Key k, bool down) { input.key(k, down, t); }
    [[nodiscard]] double per_count() const { return config.mouse.degrees_per_count * config.mouse.sensitivity * std::numbers::pi / 180; }
};
}  // namespace

TEST(more_facts_all_vehicle_numbers_unknown_objects_and_bad_pointers) {
    using enum VehicleKind;
    constexpr VehicleKind expected[]{Car, Plane, Motorcycle, Car, Car, Plane, Plane, Motorcycle, Bicycle, Car, Car, Car, Car, Car, Car};
    static_assert(std::size(expected) == static_cast<std::size_t>(gta6::Kind::Count));
    ExtraFacts r;
    r.facts.in_vehicle = true;
    Time now{0};
    for (unsigned i = 0; i < 256; ++i) {
        r.game.put(r.vehicle + 0xfa, static_cast<std::uint8_t>(i));
        const auto result = r.sample(now += 50ms);
        if (i < std::size(expected)) {
            CHECK(result.vehicle == expected[i] && r.more.kind() == static_cast<gta6::Kind>(i));
        } else CHECK(!result.vehicle && !r.more.kind());
    }
    r.game.put(r.vehicle + 0xfa, std::uint8_t{8});
    for (const std::uint64_t bad : {0ULL, 8ULL, 0x7000001ULL, 0x9000001ULL, 0x800000000000ULL, 0x12345000ULL}) {
        r.game.put(base + at::camera_director, bad);
        CHECK(!r.sample(now += 50ms).vehicle && !r.more.kind());
        r.game.put(base + at::camera_director, director);
        r.game.put(director + 0x298, bad);
        CHECK(!r.sample(now += 50ms).vehicle && !r.more.kind());
        r.game.put(director + 0x298, r.vehicle);
        CHECK(r.sample(now += 50ms).vehicle == Bicycle);
    }
    r.game.put(r.vehicle + 0x30, std::uint8_t{1});
    CHECK(!r.sample(now += 50ms).vehicle && !r.more.kind());
}

TEST(more_facts_requires_the_known_build_and_preserves_known_facts_and_probe_intervals) {
    ExtraFacts r;
    r.facts.in_vehicle = true;
    const auto id = *r.game.id;
    r.game.id->version = "01.002.002";
    CHECK(!r.sample(1ms).vehicle);
    r.game.id = id;
    r.game.id->title = "OTHER";
    CHECK(!r.sample(2ms).vehicle);
    r.game.id = id;
    r.game.id->base = 0;
    CHECK(!r.sample(3ms).vehicle);
    r.game.id.reset();
    CHECK(!r.sample(4ms).vehicle);
    r.game.id = id;
    CHECK(r.sample(5ms).vehicle == VehicleKind::Bicycle);
    r.game.put(r.vehicle + 0xfa, std::uint8_t{1});
    CHECK(r.sample(54ms).vehicle == VehicleKind::Bicycle);
    CHECK(r.sample(55ms).vehicle == VehicleKind::Plane);
    r.facts.vehicle = VehicleKind::Boat;
    CHECK(r.sample(105ms).vehicle == VehicleKind::Boat);
    r.missing = true;
    CHECK(!r.more.read(155ms) && !r.more.kind());
}

TEST(more_facts_parachute_requires_turn_without_jump_and_a_player_outside_a_vehicle) {
    for (bool jumps : {false, true}) for (bool turns : {false, true}) {
        ExtraFacts r;
        r.game.control(0, r.jump, jumps);
        r.game.control(39, r.turn, turns);
        CHECK(!r.sample(0ms).parachuting);  // the second part of the table has not been read
        CHECK(!r.sample(49ms).parachuting);
        CHECK(r.sample(50ms).parachuting == (turns && !jumps));
        r.facts.in_vehicle = true;
        CHECK(!r.sample(100ms).parachuting);
        r.facts.in_vehicle.reset();
        CHECK(!r.sample(150ms).parachuting);
        r.facts.in_vehicle = false;
        r.facts.parachuting = true;
        CHECK(r.sample(200ms).parachuting == true);
        r.facts.parachuting = false;
        CHECK(r.sample(250ms).parachuting == false);
    }
}

TEST(more_facts_rescans_moved_controls_and_forgets_invalid_tables) {
    ExtraFacts r;
    r.game.control(2, r.jump, false);
    r.game.control(3, r.turn, true);
    r.sample(0ms);
    CHECK(r.sample(50ms).parachuting == true);
    constexpr auto moved = table + 0x100000;
    r.game.control(2, 0, false);
    r.game.control(3, 0, false);
    r.game.control(35, r.jump, true);
    r.game.control(39, r.turn, true);
    r.game.blocks[moved] = r.game.blocks.at(table);
    r.game.blocks.erase(table);
    r.header(40, moved);
    CHECK(!r.sample(100ms).parachuting);
    r.sample(150ms);
    CHECK(r.sample(200ms).parachuting == false);
    const std::uint32_t off = 0;
    std::memcpy(r.game.find(moved + 35 * at::control_size + at::control_enabled, 4), &off, sizeof off);
    CHECK(r.sample(250ms).parachuting == true);
    r.header(40, 0);
    CHECK(r.sample(300ms).parachuting != true);
    r.header(5001, moved);
    CHECK(r.sample(350ms).parachuting != true);
    r.game.readable = false;
    CHECK(r.sample(400ms).parachuting != true);
}

TEST(more_facts_news_reports_changes_only_after_the_logging_interval) {
    ExtraFacts r;
    r.game.control(1, r.jump, true);
    r.game.control(2, r.turn, false);
    r.facts.in_vehicle = true;
    r.sample(0ms);
    r.sample(50ms);
    CHECK(r.more.news(50ms) == R"(,"kind":8,"listens":["JUMP"],"known":2)");
    r.facts.in_vehicle = false;
    r.game.control(1, r.jump, false);
    r.game.control(2, r.turn, true);
    CHECK(r.sample(100ms).parachuting == true);
    CHECK(r.more.news(299ms).empty());
    CHECK(r.more.news(300ms) == R"(,"kind":null,"listens":["PARACHUTE_TURN_LR"],"known":2)");
    CHECK(r.more.news(550ms).empty());
}

TEST(gta6_the_same_movement_turns_the_same_angle_at_any_speed) {
    // 5000 counts, 110 degrees, in 20 ms up to 10 s: 250 to 250,000 counts per second.
    for (const auto picture : {8333us, 16667us, 33333us})
        for (const auto time : {20ms, 50ms, 200ms, 1000ms, 10000ms}) {
            Rig r(true, default_config(), picture);
            CHECK(r.link.aim_in_use() == AimRoute::Native);
            const auto steps = time / 1ms;
            for (int i = 1; i <= steps; ++i) {
                r.input.mouse({5000 * i / steps - 5000 * (i - 1) / steps, 0}, r.t);
                r.step();
            }
            r.run(200ms);
            CHECK(std::abs(-r.game.yaw / r.per_count() - 5000) < 0.05);  // within a twentieth of a count
            CHECK(r.game.pitch == 0 && r.pad.last.right == Vec2{});
        }
}
TEST(gta6_diagonals_and_the_way_back_end_where_they_began) {
    Rig r;
    for (const auto each : {MouseCounts{40, -30}, MouseCounts{-7, 3}, MouseCounts{1, 1}}) {
        const auto yaw = r.game.yaw, pitch = r.game.pitch;
        for (int i = 0; i < 300; ++i) { r.input.mouse(each, r.t); r.step(); }
        r.run(100ms);
        CHECK(std::abs((yaw - r.game.yaw) / r.per_count() - 300. * static_cast<double>(each.x)) < 0.05);
        CHECK(std::abs((pitch - r.game.pitch) / r.per_count() - 300. * static_cast<double>(each.y) * r.config.mouse.vertical_scale) < 0.05);
        for (int i = 0; i < 300; ++i) { r.input.mouse({-each.x, -each.y}, r.t); r.step(); }
        r.run(100ms);
        CHECK(std::abs(r.game.yaw - yaw) / r.per_count() < 0.05 && std::abs(r.game.pitch - pitch) / r.per_count() < 0.05);
    }
}
TEST(gta6_totals_start_again_without_moving_the_camera) {
    // Hours of turning in one direction, with rests. Also with our writes in the middle of the game's calls.
    Rig r;
    std::mt19937 random(3);
    std::int64_t counts = 0;
    float most = 0;
    for (int turn = 0; turn < 300; ++turn) {
        const auto each = static_cast<std::int64_t>(5 + random() % 60);
        for (int i = 0; i < 100; ++i) { r.input.mouse({each, 0}, r.t); counts += each; r.step(); }
        r.run(std::chrono::milliseconds(random() % 500));
        if (random() % 8 == 0) {  // interrupted at any point of it
            r.key(Key::Tab, true); r.run(std::chrono::milliseconds(230 + random() % 300)); r.key(Key::Tab, false); r.run(60ms);
        }
        most = std::max(most, std::abs(r.game.box().total_yaw));
    }
    r.run(1s);
    CHECK(static_cast<double>(counts) * r.per_count() > 100);
    CHECK(most < 60);
    if (r.game.largest >= 3) std::printf("largest %f\n", r.game.largest);
    CHECK(r.game.largest < 3);  // 0.8 per picture, and what waited while switching on: never the total of 8 or more
    CHECK(std::abs(-r.game.yaw / r.per_count() - static_cast<double>(counts)) < 5);  // of about a million
}
TEST(gta6_a_write_in_the_middle_of_the_games_call_causes_no_jump) {
    std::mt19937 random(5);
    for (int run = 0; run < 200; ++run) {
        Game game;
        gta6::Adapter a(game);
        Time t{0};
        double total = 0;
        std::optional<double> began_at;  // an epoch turns the camera only from its first call on
        const auto publish = [&] { a.poll(t); if (a.publish({total, 0}, 1) && !began_at) began_at = total; };
        for (int i = 0; i < 400; ++i) {
            t += 8ms;
            if (i < 100) total += 0.1;  // to 10 radians, then a rest and a new start of the totals
            if (random() % 3) { publish(); game.draw(); continue; }
            ++game.picture; ++game.box().hits;
            const auto began = game.box().enabled;
            publish();
            game.camera(began);
        }
        CHECK(began_at && std::abs(game.yaw + total - *began_at) < 1e-4);
        CHECK(game.largest < 0.7 && std::abs(game.box().total_yaw) < 1);
    }
}
TEST(gta6_without_a_hook_the_stick_aims_and_nothing_is_written) {
    Rig r(false);
    for (int i = 0; i < 200; ++i) { r.input.mouse({20, 0}, r.t); r.step(); }
    CHECK(r.link.aim_status() == AimStatus::Unavailable && r.link.aim_in_use() == AimRoute::Stick);
    CHECK(r.pad.last.right.x > 0 && r.game.writes == 0);
    CHECK(r.input.snapshot(r.t).context == Context::Gameplay);  // the context does not need it
    r.game.vehicle(true); r.run(200ms);
    CHECK(r.input.snapshot(r.t).context == Context::Vehicle && r.automatic.assumed());
}
TEST(gta6_another_version_or_title_is_left_alone) {
    for (const auto& [title, version] : {std::pair{"PPSA38500", "01.003.001"}, std::pair{"PPSA38500", ""}, std::pair{"PPSA01547", "01.002.001"}}) {
        Rig r;
        r.game.id->title = title; r.game.id->version = version;
        r.run(100ms);
        const auto writes = r.game.writes;
        r.key(Key::W, true);
        for (int i = 0; i < 100; ++i) { r.input.mouse({20, 0}, r.t); r.step(); }
        CHECK(r.game.writes == writes && r.link.aim_status() == AimStatus::Unavailable && r.pad.last == PadState{});
        CHECK(!r.adapter.read(r.t));
        r.source.assume(Context::Gameplay);  // by hand it goes on, with the stick
        r.key(Key::W, false); r.run(20ms); r.key(Key::W, true);
        for (int i = 0; i < 100; ++i) { r.input.mouse({20, 0}, r.t); r.step(); }
        CHECK(r.pad.last.left.y == 1 && r.pad.last.right.x > 0 && r.game.writes == writes);
    }
}
TEST(gta6_contexts_follow_the_game) {
    Rig r;
    const auto context = [&] { return r.input.snapshot(r.t).context; };
    CHECK(context() == Context::Gameplay && r.link.aim_in_use() == AimRoute::Native);
    r.game.vehicle(true); r.run(150ms);
    CHECK(context() == Context::Vehicle);
    r.input.mouse({10, 0}, r.t); r.run(100ms);
    CHECK(r.game.box().enabled == 2);
    r.run(3s);
    CHECK(r.game.box().enabled == 1);
    r.game.control(33, at::lockpick_two_sticks, true); r.run(150ms);
    CHECK(context() == Context::Minigame && r.link.held_stick() && r.link.aim_in_use() != AimRoute::Native && r.game.box().enabled == 0);
    r.game.control(33, at::lockpick_two_sticks, false); r.run(200ms);
    CHECK(context() == Context::Minigame);  // a short gap
    r.game.control(33, at::lockpick_two_sticks, true); r.run(100ms);
    r.game.control(33, at::lockpick_two_sticks, false); r.run(600ms);
    CHECK(context() == Context::Vehicle);
    r.game.vehicle(false); r.game.control(5, at::lockpick_one_stick, true); r.run(150ms);
    CHECK(context() == Context::Minigame && r.adapter.read(r.t)->minigame == "lockpicking");
    r.game.control(5, at::lockpick_one_stick, false); r.run(600ms);
    r.drawing = false; r.run(600ms);  // the menu: the camera stands still
    CHECK(context() == Context::Menu && r.link.aim_status() == AimStatus::Unavailable);
    r.drawing = true; r.run(300ms);
    CHECK(context() == Context::Gameplay && r.link.aim_in_use() == AimRoute::Native);
}
TEST(gta6_a_game_that_ends_or_cannot_be_read_gives_nothing) {
    for (const int how : {0, 1, 2}) {
        Rig r;
        r.key(Key::W, true); r.run(50ms);
        CHECK(r.pad.last.left.y == 1);
        if (how == 0) r.game.id.reset();
        if (how == 1) r.game.readable = false;
        if (how == 2) r.game.id->process = 8;  // started again: everything is looked for anew
        r.run(400ms);
        CHECK((r.pad.last == PadState{}) == (how != 2));
        r.input.mouse({500, 0}, r.t); r.run(50ms);
        CHECK(r.link.aim_in_use() == (how == 2 ? AimRoute::Native : AimRoute::None));
    }
    Rig r;  // no longer writable: the stick
    r.game.writable = false;
    for (int i = 0; i < 500; ++i) { r.input.mouse({20, 0}, r.t); r.step(); }
    CHECK(r.link.aim_in_use() == AimRoute::Stick && r.pad.last.right.x > 0);
}
TEST(partial_rules_fill_only_what_nobody_knows) {
    GameFacts f;
    CHECK(partial_context_of(f).why == NoContext::Incomplete);
    f.minigame = "";
    CHECK(partial_context_of(f).why == NoContext::Incomplete);
    f.in_vehicle = true;
    CHECK(partial_context_of(f) == (ContextAnswer{Context::Vehicle, {}, NoContext::None, true}) && !context_of(f).context);
    f.vehicle = VehicleKind::Boat; CHECK(partial_context_of(f).context == Context::Boat);
    f.alive = false; CHECK(partial_context_of(f).why == NoContext::Dead);
    f.alive.reset(); f.in_control = false; CHECK(partial_context_of(f).why == NoContext::NotInControl);
    f.in_control.reset(); f.seat = Seat::GettingIn; CHECK(partial_context_of(f).why == NoContext::ChangingSeat);
    f.gameplay_camera = false; CHECK(partial_context_of(f).context == Context::Menu);
    f.map_open = true; CHECK(partial_context_of(f).context == Context::Map);
    f = {}; f.minigame = "hotwire"; CHECK(partial_context_of(f).minigame == "hotwire");
}

// Found by vito in review.
TEST(gta6_a_restart_between_two_looks_reaches_neither_the_new_game_nor_a_held_shot) {
    for (const bool stop : {false, true}) {
        Rig r;
        r.input.mouse({50, 0}, r.t); r.run(100ms);
        const auto writes = r.game.writes;
        r.game.id->process = 8;  // nobody has looked since
        if (stop) r.adapter.release(); else { r.adapter.publish({5, 0}, 99); r.adapter.publish({6, 0}, 99); }  // the second one moves
        CHECK(r.game.writes == writes && r.game.refused == 1);
    }
    Rig r;
    r.key(Key::MouseLeft, true); r.run(50ms);
    CHECK(r.pad.last.r2 == 1);
    r.game.id->process = 8;
    r.run(30ms); CHECK(r.pad.last.r2 == 0);
    r.run(400ms); CHECK(r.pad.last.r2 == 0 && r.input.snapshot(r.t).context == Context::Gameplay);
    r.key(Key::MouseLeft, false); r.run(20ms); r.key(Key::MouseLeft, true); r.run(20ms);
    CHECK(r.pad.last.r2 == 1);
}
TEST(gta6_a_loss_that_only_a_poll_saw_is_still_reported_once) {
    for (const bool gone : {false, true}) {
        Game game;
        gta6::Adapter a(game);
        CHECK(a.read(20ms) && a.read(40ms));
        const auto before = game.id;
        if (gone) game.id.reset(); else game.id->version = "01.003.001";
        a.poll(60ms);
        game.id = before; game.id->process = 8;
        a.poll(80ms);
        CHECK(!a.read(81ms) && a.read(100ms));
    }
}
TEST(gta6_says_whether_the_camera_takes_the_angles) {
    Rig none(false);
    CHECK(none.link.aim_delivery() == AimDelivery::NoInterface);
    Rig r;
    CHECK(r.link.aim_delivery() == AimDelivery::Yes);
    for (int i = 0; i < 300; ++i) { r.input.mouse({9, 0}, r.t); r.step(); CHECK(r.link.aim_delivery() == AimDelivery::Yes); }
    // The camera function still runs, but no longer takes anything.
    r.run(100ms);
    r.drawing = false;
    for (int i = 0; i < 600; ++i) { r.input.mouse({9, 0}, r.t); if (i % 33 == 0) ++r.game.box().hits; r.step(); }
    CHECK(r.link.aim_status() == AimStatus::Available && r.link.aim_delivery() == AimDelivery::No);
}
