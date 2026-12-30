// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Drives the real kernel path: virtual device -> /dev/input -> Reader -> Input.
// Opt-in (KBM_UINPUT_TESTS) because it briefly adds an input device to the system.
// Nothing is sent until the reader holds the device exclusively.
#include "../test.hpp"
#include "evdev_reader.hpp"
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
class VirtualDevice {
public:
    explicit VirtualDevice(const std::string& name) : fd_(::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC)) {
        if (fd_ < 0) return;
        for (const int type : {EV_KEY, EV_REL}) CHECK(::ioctl(fd_, UI_SET_EVBIT, type) == 0);
        for (const int key : {KEY_W, KEY_SPACE, KEY_ENTER, KEY_F12, BTN_LEFT, BTN_RIGHT, BTN_SIDE, BTN_EXTRA})
            CHECK(::ioctl(fd_, UI_SET_KEYBIT, key) == 0);
        for (const int axis : {REL_X, REL_Y, REL_WHEEL, REL_WHEEL_HI_RES}) CHECK(::ioctl(fd_, UI_SET_RELBIT, axis) == 0);
        uinput_setup setup{};
        setup.id.bustype = BUS_VIRTUAL;
        std::snprintf(setup.name, sizeof setup.name, "%s", name.c_str());
        CHECK(::ioctl(fd_, UI_DEV_SETUP, &setup) == 0 && ::ioctl(fd_, UI_DEV_CREATE) == 0);
    }
    ~VirtualDevice() { if (fd_ >= 0) ::close(fd_); }  // closing destroys the device
    VirtualDevice(const VirtualDevice&) = delete;
    VirtualDevice& operator=(const VirtualDevice&) = delete;
    [[nodiscard]] bool available() const { return fd_ >= 0; }
    void send(int type, int code, int value) const {
        input_event e{};
        e.type = static_cast<__u16>(type);
        e.code = static_cast<__u16>(code);
        e.value = value;
        CHECK(::write(fd_, &e, sizeof e) == sizeof e);
    }
    void report() const { send(EV_SYN, SYN_REPORT, 0); }
private:
    int fd_;
};
template <class F> void wait_for(const char* what, F condition) {
    for (int i = 0; i < 3000; ++i) {
        if (condition()) return;
        std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error(std::string("timed out waiting for ") + what);
}

void run(const std::string& name) {
    Input input;
    evdev::Reader reader(input, name);
    reader.set_active(true);
    wait_for("focus", [&] { return input.snapshot(0us).focused; });
    CHECK(reader.diagnostics().devices.empty());

    auto device = std::make_unique<VirtualDevice>(name);
    wait_for("hotplug", [&] { return reader.diagnostics().connected == 1; });
    const auto info = reader.diagnostics().devices.at(0);
    CHECK(info.keyboard && info.mouse);

    // Presses, side button, wheel.
    FrameReader frames(input.snapshot(0us));
    device->send(EV_KEY, KEY_W, 1); device->report();
    device->send(EV_KEY, KEY_SPACE, 1); device->report();
    device->send(EV_KEY, KEY_SPACE, 0); device->report();
    device->send(EV_KEY, BTN_SIDE, 1); device->report();
    device->send(EV_KEY, BTN_SIDE, 0); device->report();
    device->send(EV_REL, REL_WHEEL, -1); device->send(EV_REL, REL_WHEEL_HI_RES, -120); device->report();
    wait_for("key and wheel reports", [&] { return reader.diagnostics().reports >= 6; });
    auto f = frames.read(input.snapshot(0us));
    CHECK(f.holding(Action::MoveForward) && f.presses[index(Action::Jump)] == 1);
    CHECK(f.pressed(Action::Melee) && f.wheel == -1 && f.presses[index(Action::NextWeapon)] == 1);

    // Two seconds of a 1000 Hz mouse: not one count may go missing.
    constexpr int count = 2000;
    reader.reset_diagnostics();
    auto next = std::chrono::steady_clock::now();
    std::thread other;
    for (int i = 0; i < count; ++i) {
        device->send(EV_REL, REL_X, 3); device->send(EV_REL, REL_Y, -2); device->report();
        std::this_thread::sleep_until(next += 1ms);
        // Plugging in something unrelated must not stall a moving mouse. The kernel
        // buffers only a few dozen events, so a stall there loses motion for good.
        if (i == count / 4) other = std::thread([&] {
            const VirtualDevice unrelated(name + "-other");
            std::this_thread::sleep_for(300ms);
        });
    }
    other.join();
    try {
        wait_for("motion", [&] { return reader.diagnostics().reports >= count; });
    } catch (const std::exception&) {
        const auto d = reader.diagnostics();
        std::cerr << d.reports << " of " << count << " reports, " << d.resyncs << " kernel drops, counts x="
                  << frames.read(input.snapshot(0us)).motion.x << ", read latency max " << d.read_latency.max.count() << " us\n";
        throw;
    }
    f = frames.read(input.snapshot(0us));
    CHECK(f.motion == MouseCounts{3 * count, -2 * count});
    const auto d = reader.diagnostics();
    CHECK(d.resyncs == 0 && d.read_latency.rejected == 0 && d.report_hz > 500);
    std::cout << count << " reports at " << d.report_hz << " Hz, kernel to reader: median "
              << d.read_latency.median.count() << " us, p99 " << d.read_latency.p99.count() << " us, max "
              << d.read_latency.max.count() << " us\n";

    // Unplug with W still held.
    CHECK(input.snapshot(0us).held[index(Action::MoveForward)]);
    device.reset();
    wait_for("unplug", [&] { return reader.diagnostics().disconnected == 1; });
    CHECK(!input.snapshot(0us).held[index(Action::MoveForward)]);

    // Plug in again, then lose focus: the device must be closed.
    device = std::make_unique<VirtualDevice>(name);
    wait_for("second hotplug", [&] { return reader.diagnostics().connected == 1 && reader.diagnostics().devices.size() == 1; });
    reader.set_active(false);
    wait_for("release", [&] { return reader.diagnostics().devices.empty(); });
    CHECK(!input.snapshot(0us).focused);
}
}  // namespace

int main() {
    const auto name = "kbm-loopback-" + std::to_string(::getpid());
    if (::access("/dev/uinput", W_OK) != 0) { std::cout << "skipped: no access to /dev/uinput\n"; return 77; }
    try {
        run(name);
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
    std::cout << "loopback passed\n";
}
