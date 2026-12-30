// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic descriptors, reports and simulated kernel errors. No device captures.
#include "reader.hpp"
#include "usb_fixtures.hpp"
#include "../test.hpp"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <iostream>
#include <random>
#include <utility>

namespace {
using namespace kbm;
using namespace kbm::usb;
using namespace std::chrono_literals;
using fixture::Byte;

struct Random {
    std::mt19937 engine;
    std::size_t below(std::size_t n) { return engine() % n; }
    Byte byte() { return static_cast<Byte>(engine()); }
    std::vector<Byte> mutate(Bytes source) {
        std::vector<Byte> out(source.begin(), source.end());
        const auto edits = below(5);
        for (std::size_t i = 0; i < edits; ++i) {
            switch (below(4)) {
                case 0: out.resize(below(out.size() + 1)); break;
                case 1: out.push_back(byte()); break;
                case 2: {
                    const auto fill = byte();
                    out.resize(out.size() + below(24), fill);
                    break;
                }
                default: if (!out.empty()) out[below(out.size())] = byte();
            }
        }
        return out;
    }
};

struct Formats {
    Input input;
    DeviceHub hub{input};
    Time t{1s};
    std::size_t parsed = 0, accepted = 0;

    void step(Random& rng) {
        constexpr Byte config[]{9,2,34,0,1,1,0,0x80,50, 9,4,0,0,1,3,1,1,0,
                                9,0x21,0x11,1,0,1,0x22,48,0, 7,5,0x81,3,8,0,1};
        const auto bytes = rng.mutate(config);
        const auto interfaces = find_interfaces(bytes);
        for (const auto& dev : interfaces) {
            CHECK((dev.endpoint & 0x80) != 0 && dev.max_packet <= 2047);
        }
        CHECK(interfaces.size() <= bytes.size() / 7);

        struct Sample { Bytes descriptor, report; };
        const Sample samples[]{{fixture::keyboard, fixture::shift_wa}, {fixture::mouse, fixture::negative_y},
                               {fixture::packed, fixture::negative_x}, {fixture::wide, fixture::extremes},
                               {fixture::composite, fixture::many}};
        const auto sample = samples[rng.below(std::size(samples))];
        const auto descriptor = rng.mutate(sample.descriptor);
        const auto format = ReportFormat::parse(descriptor);
        if (!format) return;
        ++parsed;
        CHECK(format->longest() <= UsbFs::max_report);
        HidDevice device(hub, 3);
        device.add(0, *format);
        for (int i = 0; i < 3; ++i) {
            auto report = rng.mutate(sample.report);
            if (i == 2) {
                report.resize(format->longest());
                for (auto& b : report) b = rng.byte();
            }
            const auto before = device.keys();
            if (device.report(0, report, t += 125us)) ++accepted;
            else CHECK(device.keys() == before);
            CHECK(device.keys() == hub.held());
        }
        device.disconnect(t);
        CHECK(hub.size() == 0 && hub.held().none());
    }
};

// One simulated keyboard endpoint. Each successful start allows one completion.
// A lost transfer resets the input history, including any pending gesture.
enum class Event { Down, Up, Idle, Empty, Stall, Failed, Interrupted, BadIndex, Retry, Gone, Count };
struct Kernel {
    usb_fs_endpoint* ep = nullptr;
    Event next = Event::Idle;
    bool pending = false, stalled = false, opened = false, error = false;
    bool refuse = false;

    static int fail(int value) { errno = value; return -1; }
    int call(unsigned long request, void* arg) {
        switch (request) {
            case USB_FS_INIT: ep = static_cast<usb_fs_init*>(arg)->pEndpoints; return 0;
            case USB_FS_OPEN:
                static_cast<usb_fs_open*>(arg)->max_packet_length = 8;
                opened = true;
                return 0;
            case USB_FS_START:
                if (std::exchange(refuse, false)) return fail(EIO);
                if (pending || !opened || ep->pLength[0] != 8 ||
                    (stalled && !(ep->flags & USB_FS_FLAG_CLEAR_STALL))) error = true;
                pending = true;
                stalled = false;
                return 0;
            case USB_FS_COMPLETE: return complete(*static_cast<usb_fs_complete*>(arg));
            case USB_FS_STOP: pending = false; return 0;
            case USB_FS_CLOSE: opened = false; return 0;
            case USB_FS_UNINIT: ep = nullptr; return 0;
            default: error = true; return fail(ENOTTY);
        }
    }
    int complete(usb_fs_complete& done) {
        const auto event = std::exchange(next, Event::Idle);
        if (event == Event::Gone) return fail(ENODEV);
        if (event == Event::Interrupted) return fail(EINTR);
        if (event == Event::BadIndex) { done.ep_index = 99; return 0; }
        if (event == Event::Idle) return fail(EBUSY);
        if (!pending) { error = true; return fail(EBUSY); }
        pending = false;
        done.ep_index = 0;
        stalled = event == Event::Stall;
        refuse = event == Event::Retry;
        ep->status = stalled ? 22 : event == Event::Failed ? 6 : 0;
        if (ep->status || event == Event::Empty || refuse) {
            ep->aFrames = 0;
            return 0;
        }
        constexpr Byte e[]{0,0,8,0,0,0,0,0};
        ep->aFrames = 1;
        if (ep->pLength[0] < sizeof(e)) { error = true; return fail(EIO); }
        std::memcpy(ep->ppBuffer[0], event == Event::Down ? e : fixture::up, sizeof(e));
        ep->pLength[0] = sizeof(e);
        return 0;
    }
};

struct Sessions {
    Input input;
    DeviceHub hub{input};
    const std::vector<Source> sources{{{0,0x81,1,8,0,true,false}, ReportFormat::boot_keyboard()}};
    Time t{1s};
    std::size_t reuses = 0, losses = 0;
    Sessions() {
        hub.connect(1);
        hub.key(1, Key::W, true, t);  // the other device survives all failures
    }
    void run(Random& rng, unsigned& step, unsigned limit) {
        Kernel kernel;
        {
            Reader reader(hub, 7, [&](auto code, auto arg) { return kernel.call(code, arg); }, sources);
            CHECK(reader.endpoints() == 1 && reader.service(t));
            bool down = false, active = false, unsure = false;
            while (step < limit) {
                const auto event = static_cast<Event>(rng.below(index(Event::Count)));
                kernel.next = event;
                const auto before = reader.counters();
                const bool live = reader.service(t += 125us);
                CHECK(live == (event != Event::Gone));
                if (!live) {
                    CHECK(!reader.service(t));
                    ++step;
                    break;
                }
                const auto after = reader.counters();
                switch (event) {
                    case Event::Down:
                    case Event::Up:
                        CHECK(after.reports == before.reports + 1);
                        if (event == Event::Up) active = false;
                        else if (!down) active = !unsure;
                        down = event == Event::Down;
                        unsure = false;
                        break;
                    case Event::Stall:
                    case Event::Failed:
                        CHECK(after.stalled + after.failed == before.stalled + before.failed + 1);
                        down = active = false;
                        unsure = true;
                        ++losses;
                        break;
                    case Event::Retry:
                        CHECK(!kernel.pending && after.not_started == before.not_started + 1);
                        CHECK(reader.service(t));  // next start succeeds
                        break;
                    case Event::BadIndex: CHECK(after.bad_index == before.bad_index + 1); break;
                    case Event::Empty: CHECK(after.empty == before.empty + 1); break;
                    default: break;
                }
                CHECK(kernel.pending && !kernel.error);
                CHECK(hub.held()[index(Key::E)] == down);
                const auto s = input.snapshot(t);
                CHECK(s.held[index(Action::Interact)] == active);
                CHECK(s.held[index(Action::MoveForward)]);
                ++step;
            }
        }
        CHECK(!kernel.opened && !kernel.ep && !kernel.pending && !kernel.error);
        CHECK(hub.size() == 1 && hub.held().count() == 1 && hub.held()[index(Key::W)]);
        CHECK(!input.snapshot(t).held[index(Action::Interact)]);
        ++reuses;
    }
};

bool number(std::string_view s, unsigned& n) {
    const auto end = s.data() + s.size();
    const auto result = std::from_chars(s.data(), end, n);
    return result.ec == std::errc{} && result.ptr == end;
}
}  // namespace

int main(int argc, char** argv) {
    unsigned seed = 0, count = 0, step = 0;
    if (argc != 3 || !number(argv[1], seed) || !number(argv[2], count) || !count || count > 1000000) {
        std::cerr << "usage: kbm_usb_stress SEED STEPS (1..1000000)\n";
        return 2;
    }
    Random formats{std::mt19937{seed}}, reader{std::mt19937{seed}};
    const char* phase = "formats";
    try {
        Formats f;
        for (; step < count; ++step) f.step(formats);
        phase = "reader";
        Sessions s;
        step = 0;
        while (step < count) s.run(reader, step, count);
        std::cout << "seed " << seed << ", steps " << count << ", parsed " << f.parsed
                  << ", accepted " << f.accepted << ", sessions " << s.reuses << ", losses " << s.losses << '\n';
    } catch (const std::exception& e) {
        std::cerr << phase << " seed " << seed << " step " << step << " failed at " << e.what() << '\n';
        return 1;
    }
}
