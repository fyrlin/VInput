// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The change to the camera of GTA VI, in a made-up program with the same bytes at the same
// places. On x86-64 the real machine code runs here. What the real game does is not shown.
#include "kbm/gta6/camera_hook.hpp"
#include "kbm/layouts.hpp"
#include "test.hpp"
#include <cmath>
#include <cstring>
#include <numbers>
#include <sys/mman.h>
using namespace kbm;
using namespace std::chrono_literals;
namespace at = gta6::v01_002_001;

namespace {
constexpr std::size_t image_size = 0x0e800000;
constexpr std::uint64_t director = 0x0e7d0000, table = 0x0e7e0000;  // in the image, for simplicity
constexpr std::uint64_t room_begin = 0x08f692e0, room_end = 0x08f6c000, first_place = 0x08f6b400, follow_place = 0x08f6b640;
constexpr std::uint8_t camera_original[] = {0xc5, 0xf8, 0x10, 0x43, 0x30, 0xc5, 0xf8, 0x59, 0x03, 0xc5, 0xf8, 0x11, 0x03};
constexpr std::uint8_t follow_original[] = {0x8b, 0x4b, 0x0c, 0x85, 0xc9, 0x0f, 0x84, 0xbd, 0x07, 0x00, 0x00};

struct Program : gta6::PatchableGame {
    std::uint8_t* image;
    bool runs_code;
    std::optional<gta6::Identity> id;
    int code_writes = 0, fail_code_write = 0;  // the how-manieth fails; 0: none
    bool readable = true;
    std::vector<std::uint64_t> written;
    Program() {
        void* m = mmap(nullptr, image_size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        runs_code = m != MAP_FAILED;
        if (!runs_code) m = mmap(nullptr, image_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        CHECK(m != MAP_FAILED);
        image = static_cast<std::uint8_t*>(m);
#if defined(__x86_64__) && defined(__GNUC__)
        runs_code = runs_code && __builtin_cpu_supports("avx");
#else
        runs_code = false;
#endif
        id = gta6::Identity{"PPSA38500", "01.002.001", base(), 7};
        // Functions around both places: push rbx; mov rbx, rdi; jmp place
        put(at::camera_hook, camera_original); put(at::follow_hook, follow_original);
        enter(0x1000, at::camera_hook); enter(0x1100, at::follow_hook);
        const std::uint8_t leave[] = {0x5b, 0xc3}, one[] = {0xb8, 1, 0, 0, 0, 0x5b, 0xc3}, zero[] = {0x31, 0xc0, 0x5b, 0xc3};
        put(at::camera_hook + sizeof camera_original, leave);
        put(at::follow_hook + sizeof follow_original, one);  // it went on to turn the camera
        put(at::follow_skip, zero);                          // nothing to turn
        value(at::camera_director, base() + director);
        value<std::uint32_t>(at::controls, 2);
        value(at::controls + 4, base() + table);
        value(table + at::control_hash, at::lockpick_two_sticks);
        value(table + at::control_size + at::control_hash, at::lockpick_one_stick);
    }
    ~Program() override { munmap(image, image_size); }
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    [[nodiscard]] std::uint64_t base() const { return reinterpret_cast<std::uint64_t>(image); }
    template <std::size_t N> void put(std::uint64_t rva, const std::uint8_t (&bytes)[N]) { std::memcpy(image + rva, bytes, N); }
    template <class T> void value(std::uint64_t rva, T v) { std::memcpy(image + rva, &v, sizeof v); }
    void jump(std::uint64_t from, std::uint64_t to) {
        image[from] = 0xe9;
        value(from + 1, static_cast<std::int32_t>(static_cast<std::int64_t>(to) - static_cast<std::int64_t>(from + 5)));
    }
    void enter(std::uint64_t rva, std::uint64_t to) {
        const std::uint8_t start[] = {0x53, 0x48, 0x89, 0xfb};
        put(rva, start);
        jump(rva + sizeof start, to);
    }
    [[nodiscard]] bool is(std::uint64_t rva, std::span<const std::uint8_t> bytes) const { return std::memcmp(image + rva, bytes.data(), bytes.size()) == 0; }
    [[nodiscard]] bool original() const { return is(at::camera_hook, camera_original) && is(at::follow_hook, follow_original); }
    [[nodiscard]] std::uint64_t target(std::uint64_t rva) const {
        CHECK(image[rva] == 0xe9);
        std::int32_t d = 0;
        std::memcpy(&d, image + rva + 1, 4);
        return rva + 5 + static_cast<std::uint64_t>(std::int64_t{d});
    }
    gta6::Mailbox box() const { gta6::Mailbox m; std::memcpy(&m, image + at::mailbox, sizeof m); return m; }

    std::optional<gta6::Identity> identity() override { return id; }
    [[nodiscard]] bool may(const gta6::Identity& run, std::uint64_t a, std::size_t n) const { return id == run && a >= base() && a + n <= base() + image_size; }
    bool read(const gta6::Identity& run, std::uint64_t a, std::span<std::byte> into) override {
        if (!readable || !may(run, a, into.size())) return false;
        std::memcpy(into.data(), reinterpret_cast<const void*>(a), into.size());
        return true;
    }
    bool write_data(const gta6::Identity& run, std::uint64_t a, std::span<const std::byte> from) override {
        if (!may(run, a, from.size())) return false;
        CHECK(a >= base() + at::mailbox && a + from.size() <= base() + at::mailbox + sizeof(gta6::Mailbox));
        std::memcpy(reinterpret_cast<void*>(a), from.data(), from.size());
        return true;
    }
    bool write_code(const gta6::Identity& run, std::uint64_t a, std::span<const std::byte> from) override {
        CHECK(from.size() == 8 && a % 8 == 0);
        if (++code_writes == fail_code_write || !may(run, a, from.size())) return false;
        written.push_back(a - base());
        std::memcpy(reinterpret_cast<void*>(a), from.data(), from.size());
        return true;
    }
    // One update of a camera: `turn` is what the game itself turns, scaled by its factor of 1.
    struct alignas(16) Camera { float v[0x100]{}; };
    __attribute__((no_sanitize("undefined"))) void update(Camera& c) {
        for (int i = 0; i < 4; ++i) c.v[12 + i] = 1;
        reinterpret_cast<void (*)(Camera*)>(image + 0x1000)(&c);
    }
    __attribute__((no_sanitize("undefined"))) int follow(std::uint8_t* object) { return reinterpret_cast<int (*)(std::uint8_t*)>(image + 0x1100)(object); }
};
struct Pad : PadSink {
    PadState last;
    bool send(const PadState& s, Time) override { last = s; return true; }
};
struct Rig {
    Config config = default_config();
    Program game;
    gta6::HookedGame hooked{game};
    AutomaticContext automatic{hooked, AutomaticContext::default_settle, ContextRules::Partial};
    AssumableSource source{&automatic, AssumableSource::Lasts::UntilCleared};
    Input input{config};
    Pad pad;
    GameLink link{input, source, pad, hooked, candidate_layout()};
    Time t{0}, drawn{0};
    std::uint32_t picture = 0;
    double yaw = 0, pitch = 0;
    Rig() { input.key(Key::F12, true, t += 1ms); input.key(Key::F12, false, t += 1ms); }
    void step() {
        t += 1ms;
        if (t >= drawn) {
            drawn += 16667us;
            game.value(at::camera_time, ++picture);
            Program::Camera a, b;  // two cameras that blend get the same turn
            game.update(a); game.update(b);
            CHECK(a.v[0] == b.v[0] && a.v[1] == b.v[1] && a.v[2] == 0 && a.v[3] == 0);
            yaw += double{a.v[0]}; pitch += double{a.v[1]};
        }
        if (t.count() % 8000 == 0) link.update(t);
    }
    void run(Time time) { for (const auto end = t + time; t < end;) step(); }
};
}  // namespace

TEST(gta6_hook_installs_and_goes_without_a_trace_in_the_code) {
    Program g;
    gta6::CameraHook hook(g);
    CHECK(gta6::CameraHook::recognises(g, *g.id));
    CHECK(hook.install(*g.id) == gta6::HookState::Installed && hook.follow_held());
    CHECK(g.target(at::camera_hook) == first_place && g.target(at::follow_hook) == follow_place);
    // Only the jumps: what follows them is untouched for a thread that is there.
    CHECK(g.is(at::camera_hook + 5, std::span(camera_original).subspan(5)) && g.is(at::follow_hook + 5, std::span(follow_original).subspan(5)));
    CHECK(g.box().magic == gta6::mailbox_magic && g.box().enabled == 0);
    CHECK(gta6::CameraHook::recognises(g, *g.id));
    CHECK(hook.remove(*g.id) && g.original());
    CHECK(hook.remove(*g.id) && g.original());
    // Again: it takes the place where its code still is.
    CHECK(hook.install(*g.id) == gta6::HookState::Installed && g.target(at::camera_hook) == first_place);
}
TEST(gta6_hook_writes_the_jump_after_everything_it_needs) {
    Program g;
    gta6::CameraHook hook(g);
    CHECK(hook.install(*g.id) == gta6::HookState::Installed);
    const auto jump = std::ranges::find(g.written, at::camera_hook & ~std::uint64_t{7});
    CHECK(jump != g.written.end());
    CHECK(std::ranges::count(g.written, at::camera_hook & ~std::uint64_t{7}) == 1);
    int before = 0;
    for (auto i = g.written.begin(); i != jump; ++i, ++before) CHECK(*i >= first_place && *i < first_place + 184);
    CHECK(before == 23);  // all 184 bytes
}
TEST(gta6_hook_code_is_the_original_where_it_was_made_for) {
    // The same places give the same bytes as RawAim's: the calculated distances are right.
    Program g;
    gta6::CameraHook hook(g);
    hook.install(*g.id);
    const std::uint8_t mailbox[] = {0x48, 0x8d, 0x05, 0xeb, 0x6c, 0x85, 0x05}, back[] = {0xe9, 0xd8, 0xbf, 0xc2, 0xfb};
    const std::uint8_t follow_end[] = {0x0f, 0x84, 0x74, 0x60, 0x1d, 0xf8, 0xe9, 0xb2, 0x58, 0x1d, 0xf8};
    CHECK(g.is(first_place + 14, mailbox) && g.is(first_place + 179, back) && g.is(follow_place + 152, follow_end));
}
TEST(gta6_hook_changes_nothing_it_does_not_know) {
    {
        Program g; gta6::CameraHook hook(g);
        g.image[at::camera_hook + 7] ^= 1;
        CHECK(!gta6::CameraHook::recognises(g, *g.id));
        CHECK(hook.install(*g.id) == gta6::HookState::OtherCode && g.code_writes == 0 && g.box().magic == 0);
        CHECK(hook.remove(*g.id) && g.code_writes == 0);
    }
    {   // another mod's jump
        Program g; gta6::CameraHook hook(g);
        g.jump(at::camera_hook, 0x08f6a800);
        CHECK(hook.install(*g.id) == gta6::HookState::OtherCode && hook.remove(*g.id) && g.code_writes == 0);
    }
    {
        Program g; gta6::CameraHook hook(g);
        g.image[at::mailbox + 40] = 1;
        CHECK(hook.install(*g.id) == gta6::HookState::MailboxInUse && g.code_writes == 0);
    }
    {
        Program g; gta6::CameraHook hook(g);
        std::memset(g.image + room_begin, 0xcc, room_end - room_begin);
        CHECK(hook.install(*g.id) == gta6::HookState::NoRoom && g.code_writes == 0);
    }
    {
        Program g; gta6::CameraHook hook(g);
        g.readable = false;
        CHECK(hook.install(*g.id) == gta6::HookState::Unreadable && g.code_writes == 0);
    }
    {   // another start of the game
        Program g; gta6::CameraHook hook(g);
        auto old = *g.id;
        g.id->process = 8;
        CHECK(hook.install(old) == gta6::HookState::Unreadable && g.original());
    }
}
TEST(gta6_hook_makes_room_for_other_mods) {
    Program g;
    gta6::CameraHook hook(g);
    g.image[first_place + 100] = 0x90;  // ViceTuner sits here
    g.image[0x08f6a000 - 3] = 0x90;     // and something close to the second choice
    CHECK(hook.install(*g.id) == gta6::HookState::Installed && hook.follow_held());
    const auto rva = g.target(at::camera_hook);
    CHECK(rva >= room_begin && rva + 184 <= room_end && rva != first_place && rva != 0x08f6a000);
    CHECK(g.image[first_place + 100] == 0x90 && g.image[0x08f6a000 - 3] == 0x90);
    // The second change alone may fail: the mouse still aims.
    Program other;
    gta6::CameraHook half(other);
    other.image[at::follow_hook] ^= 1;
    CHECK(half.install(*other.id) == gta6::HookState::Installed && !half.follow_held());
    CHECK(half.remove(*other.id) && other.is(at::camera_hook, camera_original));
}
TEST(gta6_hook_takes_over_and_removes_one_of_rawaim) {
    Program g;
    gta6::CameraHook hook(g);
    hook.install(*g.id);
    std::memset(g.image + at::camera_hook + 5, 0x90, sizeof camera_original - 5);  // as RawAim writes them
    std::memset(g.image + at::follow_hook + 5, 0x90, sizeof follow_original - 5);
    const auto writes = g.code_writes;
    gta6::CameraHook next(g);
    CHECK(next.install(*g.id) == gta6::HookState::Adopted && next.follow_held() && g.code_writes == writes);
    CHECK(next.remove(*g.id) && g.original());
}
TEST(gta6_hook_never_leaves_a_jump_to_unfinished_code) {
    int whole = 0;
    { Program g; gta6::CameraHook hook(g); hook.install(*g.id); whole = g.code_writes; }
    for (int i = 1; i <= whole; ++i) {
        Program g;
        gta6::CameraHook hook(g);
        g.fail_code_write = i;
        const auto state = hook.install(*g.id);
        if (state == gta6::HookState::Installed) {
            CHECK(g.target(at::camera_hook) == first_place && !hook.follow_held() && g.is(at::follow_hook, follow_original));
        } else CHECK(state == gta6::HookState::WriteFailed && g.original());
        CHECK(hook.install(*g.id) != gta6::HookState::WriteFailed && hook.follow_held());  // the next try works
    }
}
TEST(gta6_hooked_game_follows_the_game_through_restarts) {
    Program g;
    gta6::HookedGame hooked(g);
    const auto id = g.id;
    g.id.reset();
    hooked.read(1ms);
    CHECK(hooked.hook() == gta6::HookState::None);
    g.id = id; g.id->version = "01.003.001";
    hooked.read(3s);
    CHECK(hooked.hook() == gta6::HookState::None && g.code_writes == 0);
    g.id = id;
    hooked.read(6s);
    CHECK(hooked.hook() == gta6::HookState::Installed);
    g.put(at::camera_hook, camera_original); g.put(at::follow_hook, follow_original);  // a new start has fresh code
    g.id->process = 8;
    hooked.read(6010ms);
    CHECK(hooked.hook() == gta6::HookState::Installed && !g.original());
    CHECK(hooked.uninstall() && g.original());
    hooked.read(20s);
    CHECK(g.original());  // final
}
TEST(gta6_hooked_game_gives_up_writing_after_a_few_failures) {
    Program g;
    gta6::HookedGame hooked(g);
    for (int i = 0; i < 20; ++i) { g.fail_code_write = g.code_writes + 1; hooked.read(i * 3s); }
    CHECK(hooked.hook() == gta6::HookState::WriteFailed && g.code_writes == gta6::HookedGame::most_failures);
    CHECK(g.original() && hooked.status() == AimStatus::Unavailable);
}
TEST(gta6_real_hook_code_turns_every_count_into_the_same_angle) {
    if (!Program().runs_code) SKIP("no executable memory for the hook's code");
    for (const auto time : {20ms, 200ms, 2000ms}) {
        Rig r;
        r.run(500ms);
        CHECK(r.hooked.hook() == gta6::HookState::Installed && r.link.aim_in_use() == AimRoute::Native);
        const auto steps = time / 1ms;
        for (int i = 1; i <= steps; ++i) {
            r.input.mouse({5000 * i / steps - 5000 * (i - 1) / steps, 0}, r.t);
            r.step();
        }
        r.run(200ms);
        const double per_count = r.config.mouse.degrees_per_count * r.config.mouse.sensitivity * std::numbers::pi / 180;
        CHECK(std::abs(-r.yaw / per_count - 5000) < 0.05 && r.pitch == 0);
        CHECK(r.pad.last.right == Vec2{} && r.link.aim_delivery() != AimDelivery::NoInterface);
        const auto yaw = r.yaw;
        CHECK(r.hooked.uninstall() && r.game.original());
        r.input.mouse({500, 0}, r.t);
        r.run(200ms);
        CHECK(r.yaw == yaw);
    }
}
TEST(gta6_real_hook_code_leaves_the_turn_of_the_game_alone_without_the_mouse) {
    Program g;
    if (!g.runs_code) SKIP("no executable memory for the hook's code");
    gta6::CameraHook hook(g);
    hook.install(*g.id);
    for (const std::uint32_t enabled : {0u, 1u}) {
        g.value(at::mailbox + 4, enabled);
        g.value(at::camera_time, enabled + 1);
        Program::Camera c;
        c.v[0] = 0.25f; c.v[1] = -0.5f; c.v[2] = 3; c.v[3] = 4;
        g.update(c);
        CHECK(c.v[0] == 0.25f && c.v[1] == -0.5f && c.v[2] == 3 && c.v[3] == 4 && c.v[0x3c0 / 4] == 0);
    }
}
TEST(gta6_real_hook_code_holds_the_camera_behind_vehicles_only_when_asked) {
    Program g;
    if (!g.runs_code) SKIP("no executable memory for the hook's code");
    gta6::CameraHook hook(g);
    hook.install(*g.id);
    alignas(16) std::uint8_t object[0x200]{};
    const float heading = 1.5f, tilt = 0.25f;
    const float *h = &heading, *p = &tilt;
    std::memcpy(object + 0xd8, &h, 8); std::memcpy(object + 0xe0, &p, 8);
    CHECK(g.follow(object) == 0);  // as in the original: nothing to do
    object[0x0c] = 1;
    CHECK(g.follow(object) == 1);
    g.value<std::uint32_t>(at::mailbox + 4, 1);
    CHECK(g.follow(object) == 1);
    g.value<std::uint32_t>(at::mailbox + 4, 2);
    CHECK(g.follow(object) == 0);
    float rests = 0;
    std::memcpy(&rests, object + 0x80, 4);
    CHECK(rests == heading);
    CHECK(hook.remove(*g.id));
    CHECK(g.follow(object) == 1);
}
