// Copyright (C) 2026 coru182, PS5 Control Hub
// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The USB reader against a simulated FreeBSD kernel: ONE queue of finished transfers for each
// open file, and the kernel says which endpoint a result belongs to. The simulation began as the
// one in third_party/control-hub/tests/test_usbfs.c (2026-12-24: C++, packets, errors, unplugging).
// It is a model. A real console may behave differently.
#include "reader.hpp"
#include "test.hpp"
#include <cerrno>
#include <cmath>
#include <numbers>
#include <cstring>
#include <deque>
#include <fstream>
#include <sstream>
#include <utility>

using namespace kbm;
using namespace kbm::usb;
using namespace std::chrono_literals;

namespace {
double radians(double degrees) { return degrees * std::numbers::pi / 180; }
using Report = std::vector<std::uint8_t>;
struct Kernel {
    struct Endpoint { bool open = false, pending = false, stalled = false; std::uint16_t packet = 64; std::uint32_t request = 0; std::deque<Report> waiting; int status = 0; Report done; };
    usb_fs_endpoint* user = nullptr;
    std::array<Endpoint, UsbFs::max_endpoints> endpoints;
    std::deque<std::uint8_t> finished;
    int opened = 0, closed = 0, initialised = 0;
    bool unplugged = false, busy_once = false;

    int fail(int error) { errno = error; return -1; }
    void finish(std::uint8_t i, int status, Report data = {}) {
        auto& e = endpoints[i];
        e.pending = false; e.status = status; e.done = std::move(data);
        finished.push_back(i);
    }
    int call(unsigned long request, void* argument) {
        if (unplugged && request != USB_FS_UNINIT) return fail(ENXIO);
        switch (request) {
            case USB_FS_INIT: user = static_cast<usb_fs_init*>(argument)->pEndpoints; ++initialised; return 0;
            case USB_FS_UNINIT: --initialised; return 0;
            case USB_FS_OPEN: {
                auto& a = *static_cast<usb_fs_open*>(argument);
                endpoints[a.ep_index].open = true;
                a.max_packet_length = endpoints[a.ep_index].packet;
                ++opened;
                return 0;
            }
            case USB_FS_CLOSE: ++closed; return 0;
            case USB_FS_START: {
                const auto i = static_cast<usb_fs_start*>(argument)->ep_index;
                auto& e = endpoints[i];
                if (e.pending || std::exchange(busy_once, false)) return fail(EBUSY);
                if (user[i].flags & USB_FS_FLAG_CLEAR_STALL) e.stalled = false;
                e.request = user[i].pLength[0];
                e.pending = true;
                return 0;
            }
            case USB_FS_STOP: {
                const auto i = static_cast<usb_fs_stop*>(argument)->ep_index;
                if (endpoints[i].pending) finish(i, 5);
                return 0;
            }
            case USB_FS_COMPLETE: {
                if (finished.empty()) return fail(EBUSY);
                const auto i = finished.front();
                finished.pop_front();
                static_cast<usb_fs_complete*>(argument)->ep_index = i;  // the kernel decides
                auto& e = endpoints[i];
                user[i].status = e.status;
                user[i].aFrames = e.done.empty() ? 0 : 1;
                if (!e.done.empty()) std::memcpy(user[i].ppBuffer[0], e.done.data(), e.done.size());
                user[i].pLength[0] = static_cast<std::uint32_t>(e.done.size());
                return 0;
            }
            default: return fail(ENOTTY);
        }
    }
    // One poll of the bus: each running transfer takes packets until a short one or until it is full.
    void poll() {
        for (std::uint8_t i = 0; i < endpoints.size(); ++i) {
            auto& e = endpoints[i];
            if (!e.pending) continue;
            if (e.stalled) { finish(i, 22); continue; }
            if (e.waiting.empty()) continue;
            Report all;
            do {
                all.insert(all.end(), e.waiting.front().begin(), e.waiting.front().end());
                const bool whole = e.waiting.front().size() % e.packet == 0;
                e.waiting.pop_front();
                if (!whole) break;
            } while (all.size() < e.request && !e.waiting.empty());
            CHECK(all.size() <= e.request);
            finish(i, 0, std::move(all));
        }
    }
};

std::vector<std::pair<std::string, Report>> capture(const char* name) {
    std::ifstream in(std::string(KBM_SOURCE_DIR "/fixtures/usb/") + name);
    CHECK(in.good());
    std::vector<std::pair<std::string, Report>> out;
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') { out.push_back({line.substr(1, line.size() - 2), {}}); continue; }
        std::istringstream bytes(line);
        for (unsigned b; bytes >> std::hex >> b;) out.back().second.push_back(static_cast<std::uint8_t>(b));
    }
    return out;
}
std::vector<Source> razer() {
    const auto blocks = capture("razer-basilisk-v3-pro.txt");
    const auto interfaces = find_interfaces(blocks.at(0).second);
    CHECK(interfaces.size() == 5);
    std::vector<Source> out;
    for (std::size_t i = 0; i < 3; ++i) {
        const auto format = ReportFormat::parse(blocks.at(1 + i).second);
        CHECK(format && interfaces[i].number == i && interfaces[i].report_descriptor == blocks[1 + i].second.size());
        out.push_back({interfaces[i], *format});
    }
    return out;
}
Report move(int x, int y, std::uint8_t buttons = 0, std::int8_t wheel = 0) {
    const auto low = [](int v) { return static_cast<std::uint8_t>(v & 0xff); };
    return {buttons, 0, 0, static_cast<std::uint8_t>(wheel), low(x), low(x >> 8), low(y), low(y >> 8)};
}
struct Rig {
    Input input;
    DeviceHub hub{input};
    Kernel kernel;
    Time t{1s};
    std::unique_ptr<Reader> reader;
    explicit Rig(std::vector<Source> sources = razer()) {
        reader = std::make_unique<Reader>(hub, 7, [this](unsigned long r, void* a) { return kernel.call(r, a); }, sources);
        input.key(Key::F12, true, t); input.key(Key::F12, false, t);  // keyboard and mouse active
        input.set_context(Context::Gameplay, t);
        CHECK(step());
    }
    bool step() { kernel.poll(); return reader->service(t += 1ms); }
    Snapshot now() { return input.snapshot(t); }
    MouseCounts moved() {  // since the start, from the camera angle
        const auto aim = now().aim;
        const auto count = radians(default_config().mouse.degrees_per_count);
        return {std::llround(aim.yaw / count), -std::llround(aim.pitch / count)};
    }
    bool held(Action a) { return now().held[index(a)]; }
};
}  // namespace

TEST(usb_real_mouse_moves_in_full_width_and_its_side_buttons_work) {
    Rig r;
    CHECK(r.reader->endpoints() == 3 && r.kernel.opened == 3);
    auto& mouse = r.kernel.endpoints[0].waiting;
    mouse = {move(5000, -3000), move(-32000, 1), move(0, 0, 0x08)};
    const auto before = r.moved();
    for (int i = 0; i < 2; ++i) CHECK(r.step());
    const auto after = r.moved();
    CHECK(after.x - before.x == 5000 - 32000 && after.y - before.y == -2999);
    CHECK(r.step());
    CHECK(r.now().keys[index(Key::Mouse4)] && r.held(Action::Melee));
    mouse = {move(0, 0, 0x10), move(0, 0, 0, -1), move(1, 0)};
    r.step();
    CHECK(!r.now().keys[index(Key::Mouse4)] && r.now().keys[index(Key::Mouse5)]);
    const auto next = r.now().presses[index(Action::NextWeapon)];
    r.step(); r.step();
    CHECK(r.now().presses[index(Action::NextWeapon)] == next + 1 && r.now().keys.none());
}
TEST(usb_results_go_to_the_endpoint_the_kernel_names) {
    // Upstream's scenario: the mouse streams while W is held on the same open file.
    Rig r;
    auto& keys = r.kernel.endpoints[2].waiting;
    int moved = 0;
    for (int ms = 0; ms < 3200; ++ms) {
        if (ms == 100) keys.push_back({0, 0, 0x1a, 0, 0, 0, 0, 0});
        if (ms == 2100) keys.push_back(Report(8, 0));
        if (ms >= 50 && ms < 3050 && ms % 8 == 0) { r.kernel.endpoints[0].waiting.push_back(move(3, -1)); ++moved; }
        CHECK(r.step());
        if (ms > 110 && ms < 2090) CHECK(r.held(Action::MoveForward));
        if (ms > 2110) CHECK(!r.held(Action::MoveForward));
    }
    CHECK(r.moved().x == 3 * moved && r.moved().y == -moved);
    CHECK(r.reader->counters().bad_index == 0 && r.reader->counters().empty == 0);
}
TEST(usb_a_long_report_is_read_whole_and_short_ones_are_not_glued) {
    Kernel kernel;
    kernel.endpoints[0].packet = 8;
    kernel.endpoints[1].packet = 8;
    std::vector<std::size_t> sizes[2];
    UsbFs usb([&](unsigned long r, void* a) { return kernel.call(r, a); }, [&](int i, Bytes b) { sizes[i].push_back(b.size()); }, [](int) {});
    CHECK(usb.open(0x81, 21) == 0 && usb.open(0x82, 8) == 1 && usb.open(0x03, 8) == -1 && usb.open(0x84, 0) == -1 && usb.open(0x84, 1025) == -1);
    kernel.endpoints[0].waiting = {Report(8, 1), Report(8, 2), Report(5, 3), Report(5, 4)};
    kernel.endpoints[1].waiting = {Report(8, 1), Report(8, 2), Report(3, 3)};
    for (int i = 0; i < 5; ++i) { CHECK(usb.service()); kernel.poll(); }
    CHECK(usb.service());
    CHECK(sizes[0] == std::vector<std::size_t>({21, 5}) && sizes[1] == std::vector<std::size_t>({8, 8, 3}));
}
TEST(usb_unplugging_releases_everything_of_that_device_only) {
    Rig r;
    r.hub.connect(1);
    r.hub.key(1, Key::W, true, r.t);
    r.kernel.endpoints[0].waiting = {move(100, 0, 1)};
    r.kernel.endpoints[2].waiting = {{0, 0, 0x1a, 0, 0, 0, 0, 0}};
    r.step(); r.step();
    CHECK(r.held(Action::Fire) && r.held(Action::MoveForward));
    r.kernel.unplugged = true;
    CHECK(!r.step() && !r.reader->service(r.t));
    CHECK(!r.held(Action::Fire) && r.held(Action::MoveForward));  // the other keyboard still holds W
}
TEST(usb_a_failed_transfer_releases_keys_and_waits_for_a_fresh_press) {
    Rig r;
    auto& mouse = r.kernel.endpoints[0];
    mouse.waiting = {move(20, 0, 1)};
    r.step();
    CHECK(r.held(Action::Fire));
    mouse.stalled = true;
    r.step();
    CHECK(!r.held(Action::Fire) && r.reader->counters().stalled == 1);
    mouse.waiting = {move(20, 0, 1), move(20, 0, 1)};  // the button never came up
    r.step(); r.step();
    CHECK(!mouse.stalled && !r.held(Action::Fire));
    mouse.waiting = {move(0, 0, 0), move(0, 0, 1)};
    r.step(); r.step();
    CHECK(r.held(Action::Fire));
}
TEST(usb_closing_stops_what_is_running_and_delivers_nothing_more) {
    Rig r;
    r.kernel.busy_once = true;  // "still running" is no fault
    r.kernel.endpoints[0].waiting = {move(20, 0, 1)};
    CHECK(r.step() && r.step() && r.held(Action::Fire));
    r.kernel.endpoints[0].waiting = {move(1000, 0, 1)};
    r.kernel.poll();
    const auto x = r.moved().x;
    r.reader.reset();
    CHECK(r.kernel.closed == 3 && r.kernel.initialised == 0 && !r.held(Action::Fire) && r.moved().x == x);
}
TEST(usb_keys_held_while_the_game_is_not_in_front_need_a_fresh_press) {
    Rig r;
    auto& mouse = r.kernel.endpoints[0].waiting;
    r.hub.focus_lost(r.t);
    mouse = {move(20, 0, 1)};
    r.step();
    CHECK(!r.held(Action::Fire));
    r.reader->device().connect();
    r.hub.focus_gained(r.t);
    CHECK(!r.held(Action::Fire) && r.now().keys[index(Key::MouseLeft)]);
    mouse = {move(20, 0, 0), move(20, 0, 1)};
    r.step(); r.step();
    CHECK(r.held(Action::Fire));
}
TEST(regression_usb_a_failed_transfer_is_not_a_short_press) {
    Rig r;
    r.kernel.endpoints[2].waiting = {{0, 0, 0x2b, 0, 0, 0, 0, 0}};  // Tab
    r.step();
    CHECK(r.now().keys[index(Key::Tab)]);
    r.kernel.endpoints[2].stalled = true;
    r.step();
    CHECK(r.now().presses[index(Action::PickUp)] == 0 && !r.now().keys[index(Key::Tab)]);
}
namespace {
// Tab held, reports lost, "too many keys", still Tab, let go.
struct Recovery {
    Input input;
    DeviceHub hub{input};
    HidDevice device{hub, 1};
    Time t{1s};
    Recovery() {
        device.add(0, ReportFormat::boot_keyboard());
        input.key(Key::F12, true, t); input.key(Key::F12, false, t);
        input.set_context(Context::Gameplay, t);
    }
    void send(std::uint8_t modifiers, std::uint8_t key, std::uint8_t others = 0) {
        CHECK(device.report(0, Report{modifiers, 0, key, others, others, others, others, others}, t += 10ms));
    }
    void lose() { device.lost(t += 10ms); }
    std::uint32_t presses(Action a) { return input.snapshot(t += 1ms).presses[index(a)]; }
};
constexpr std::uint8_t tab = 0x2b, w = 0x1a, shift = 0x02;
}  // namespace
TEST(regression_usb_too_many_keys_after_a_loss_presses_nothing) {
    for (std::uint8_t error = 1; error <= 3; ++error)
        for (const int times : {1, 3}) {
            Recovery r;
            r.send(0, tab);
            r.lose();
            for (int i = 0; i < times; ++i) r.send(0, error, error);
            r.send(0, tab);
            r.send(0, 0);
            CHECK(r.presses(Action::PickUp) == 0);
            r.send(0, tab);
            r.send(0, 0);
            CHECK(r.presses(Action::PickUp) == 1);  // a fresh press works
        }
}
TEST(regression_usb_modifiers_are_known_again_before_the_other_keys) {
    Recovery r;
    r.send(shift, w);
    r.lose();
    r.send(shift, 1, 1);  // still down, so not a press
    CHECK(r.presses(Action::Sprint) == 1 && r.input.snapshot(r.t).held.none());
    r.send(0, 1, 1);
    r.send(shift, 1, 1);  // pressed afresh, while the other keys are still unknown
    CHECK(r.presses(Action::Sprint) == 2);
    r.send(shift, w);
    CHECK(r.presses(Action::MoveForward) == 1);  // only the press before the loss
    r.send(0, 0);
    CHECK(r.input.snapshot(r.t).held.none());
    r.send(0, w);
    CHECK(r.presses(Action::MoveForward) == 2);
}
TEST(regression_usb_a_mouse_in_the_same_report_goes_on_while_keys_are_unknown) {
    // One report: two buttons and padding, X, Y, and a list of two keys.
    const Report descriptor{0x05, 1, 0x09, 2, 0xa1, 1, 0x05, 9, 0x19, 1, 0x29, 2, 0x15, 0, 0x25, 1, 0x75, 1, 0x95, 2, 0x81, 2, 0x95, 6, 0x81, 1,
                            0x05, 1, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 8, 0x95, 2, 0x81, 6,
                            0x05, 7, 0x19, 0, 0x29, 0x65, 0x15, 0, 0x25, 0x65, 0x95, 2, 0x81, 0, 0xc0};
    const auto format = ReportFormat::parse(descriptor);
    CHECK(format && format->mouse() && format->keyboard() && format->longest() == 5);
    Recovery r;
    r.device.add(1, *format);
    const auto send = [&](Report report) { CHECK(r.device.report(1, report, r.t += 10ms)); };
    send({1, 0, 0, tab, 0});
    CHECK(r.presses(Action::Fire) == 1);
    r.lose();
    const auto yaw = r.input.snapshot(r.t).aim.yaw;
    send({1, 50, 0, 1, 1});
    CHECK(r.input.snapshot(r.t).aim.yaw > yaw && r.presses(Action::Fire) == 1);  // moves, but no new shot
    send({0, 0, 0, 1, 1});
    send({1, 0, 0, 1, 1});
    CHECK(r.presses(Action::Fire) == 2);
    send({0, 0, 0, tab, 0});
    send({0, 0, 0, 0, 0});
    CHECK(r.presses(Action::PickUp) == 0);
}

// Phase 5 host checks. The saved 1532:00ab capture contains descriptors
// only. Every input report and all kernel behavior below are synthetic.
TEST(usb_captured_receiver_interface_order_is_not_the_interface_number) {
    const auto blocks = capture("razer-basilisk-v3-pro.txt");
    const auto interfaces = find_interfaces(blocks.at(0).second);
    constexpr int numbers[]{0, 1, 2, 4, 3};
    CHECK(interfaces.size() == std::size(numbers));
    for (std::size_t n = 0; n < interfaces.size(); ++n) {
        CHECK(interfaces[n].number == numbers[n]);
        CHECK(interfaces[n].endpoint == 0x81 + numbers[n]);
    }
    const auto sources = razer();  // only three report descriptors were saved
    CHECK(sources.size() == 3 && sources[0].format.mouse());
    CHECK(sources[0].format.longest() == 8);
    CHECK(sources[1].format.keyboard() && sources[1].format.longest() == 16);
    CHECK(sources[2].format.keyboard() && sources[2].format.longest() == 8);
}

TEST(usb_partial_open_routes_remaining_interfaces_and_closes_only_its_transfers) {
    const auto sources = razer();
    for (int refused : {1, 2, 3}) {
        Input input;
        DeviceHub hub(input);
        Kernel kernel;
        std::vector<unsigned long> teardown;
        auto call = [&](unsigned long request, void* arg) {
            if (request == USB_FS_OPEN && static_cast<usb_fs_open*>(arg)->ep_no == 0x80 + refused)
                return kernel.fail(EBUSY);
            if (request == USB_FS_STOP || request == USB_FS_CLOSE || request == USB_FS_UNINIT)
                teardown.push_back(request);
            return kernel.call(request, arg);
        };
        {
            Reader reader(hub, 7, call, sources);
            CHECK(reader.endpoints() == 2 && kernel.opened == 2 && reader.service(1s));
            // Index 0 is now the ID-based keyboard if the mouse was refused.
            if (refused == 1) {
                Report keyboard(16, 0);
                keyboard[0] = 1;
                keyboard[2] = 0x1a;
                kernel.endpoints[0].waiting.push_back(keyboard);
            } else {
                kernel.endpoints[0].waiting.push_back(move(500, -250, 8));
            }
            kernel.poll();
            CHECK(reader.service(1001ms));
            CHECK(reader.device().keys()[index(refused == 1 ? Key::W : Key::Mouse4)]);
            CHECK(hub.size() == 1);
        }
        CHECK(hub.size() == 0 && hub.held().none());
        CHECK(kernel.initialised == 0 && kernel.closed == kernel.opened);
        CHECK(teardown == std::vector<unsigned long>{USB_FS_STOP, USB_FS_STOP,
                                                     USB_FS_CLOSE, USB_FS_CLOSE, USB_FS_UNINIT});
    }
}

TEST(usb_reader_that_opens_nothing_never_owns_an_endpoint) {
    Input input;
    DeviceHub hub(input);
    Kernel kernel;
    int attempts = 0;
    {
        Reader reader(hub, 7, [&](unsigned long r, void* arg) {
            if (r == USB_FS_OPEN) { ++attempts; return kernel.fail(EBUSY); }
            return kernel.call(r, arg);
        }, razer());
        CHECK(attempts == 3 && reader.endpoints() == 0);
        CHECK(kernel.opened == 0 && hub.held().none());
    }
    CHECK(kernel.closed == 0 && kernel.initialised == 0 && hub.size() == 0);
}

TEST(usb_second_reader_refused_on_the_same_file_preserves_the_first) {
    Rig r;
    r.kernel.endpoints[2].waiting = {{0, 0, 0x1a, 0, 0, 0, 0, 0}};
    CHECK(r.step() && r.held(Action::MoveForward));
    int calls = 0;
    {
        // Each attempt has a distinct hub ID, even when initialization fails.
        Reader other(r.hub, 8, [&](unsigned long op, void* arg) {
            ++calls;
            if (op == USB_FS_INIT) return r.kernel.fail(EBUSY);
            return r.kernel.call(op, arg);
        }, razer());
        CHECK(other.endpoints() == 0 && !other.service(r.t));
    }
    CHECK(calls == 1 && r.kernel.initialised == 1 && r.kernel.closed == 0);
    CHECK(r.hub.size() == 1 && r.held(Action::MoveForward));
    r.kernel.endpoints[2].waiting.push_back(Report(8, 0));
    CHECK(r.step() && !r.held(Action::MoveForward));
}

TEST(usb_unplug_with_completed_reports_queued_cannot_affect_a_replacement) {
    Rig r;
    r.kernel.endpoints[0].waiting = {move(3, -2, 8)};
    CHECK(r.step() && r.held(Action::Melee));
    const auto at = r.moved();
    r.kernel.endpoints[0].waiting = {move(1500, 600, 1)};
    r.kernel.poll();
    r.kernel.unplugged = true;
    CHECK(!r.step() && r.hub.size() == 0 && r.moved() == at && !r.held(Action::Melee));
    Kernel replacement;
    Reader next(r.hub, 8, [&](auto op, auto arg) { return replacement.call(op, arg); }, razer());
    CHECK(next.service(r.t += 1ms));
    replacement.endpoints[0].waiting = {move(1, 2, 16)};
    replacement.poll();
    CHECK(next.service(r.t += 1ms));
    r.reader.reset();
    CHECK(r.hub.size() == 1 && r.hub.held()[index(Key::Mouse5)]);
    CHECK(r.moved() == MouseCounts{at.x + 1, at.y + 2});
}
