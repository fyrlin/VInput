// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Host simulator only. All reports, timings, driver states and paths are
// synthetic. The 00ab configuration and report descriptors 0..2 are the
// saved capture. Transport labels and every other descriptor are assumed.
// The pre-diagnostic Makefile also compiles every tests/*.cpp.
#if __has_include("../apps/console/diagnostic.hpp")
#include "test.hpp"
#include "diagnostic.hpp"
#include "simulated_bus.hpp"
#include "stress/usb_fixtures.hpp"
#include "../src/json.hpp"
#include <set>

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;

namespace {
using Byte = std::uint8_t;
const Json& member(const Json& object, std::string_view name, Json::Type type) {
    const auto* v = object.find(name);
    if (!v || !v->is(type)) fail_check(__FILE__, __LINE__, "missing or wrong type for " + std::string(name));
    return *v;
}
double number(const Json& obj, std::string_view name) { return member(obj, name, Json::Type::Number).number; }
bool flag(const Json& obj, std::string_view name) { return member(obj, name, Json::Type::Boolean).boolean; }
const auto& items(const Json& obj, std::string_view name) { return member(obj, name, Json::Type::Array).items; }

template<class BusType = SimulatedBus>
struct Run {
    BusType bus;
    std::vector<Json> lines;
    Time t{1s};
    std::unique_ptr<Diagnostic> diagnostic;

    void start(bool watch = true) {
        Options options;
        options.watch = watch;
        diagnostic = std::make_unique<Diagnostic>(bus, options, [this](const std::string& line) {
            CHECK(!line.empty() && line.find('\n') == line.size() - 1);
            const auto value = parse_json(line);
            CHECK(value && number(*value, "diag") == 1);
            if (!lines.empty()) CHECK(number(*value, "time_us") >= number(lines.back(), "time_us"));
            lines.push_back(*value);
            return true;
        }, [this](Time dt) { return t += dt; });
        diagnostic->start(t);
    }
    void tick(Time dt = 1ms) { CHECK(diagnostic->step(t += dt)); }
    const Json& last(std::string_view type, int id = 1) const {
        for (auto line = lines.rbegin(); line != lines.rend(); ++line)
            if (member(*line, "type", Json::Type::String).text == type && number(*line, "id") == id) return *line;
        fail_check(__FILE__, __LINE__, "missing event " + std::string(type));
    }
    void check_input(int id, int reports, const std::set<std::string>& keys, int x = 0, int y = 0, int wheel = 0) {
        const auto& line = last("input", id);
        CHECK(number(line, "reports") == reports && number(line, "lost") == 0);
        std::set<std::string> actual;
        for (const auto& k : items(line, "keys")) CHECK(k.is(Json::Type::String) && actual.insert(k.text).second);
        CHECK(actual == keys);
        const auto& motion = items(line, "motion");
        CHECK(motion.size() == 2 && motion[0].is(Json::Type::Number) && motion[1].is(Json::Type::Number));
        CHECK(motion[0].number == x && motion[1].number == y && number(line, "wheel") == wheel);
    }
};

// One assumed interrupt IN endpoint. Set the report length from the actual
// synthetic byte sequence, including the report IDs where present.
SimulatedDevice single(Port::Identity identity, usb::Bytes descriptor, Byte number = 0) {
    SimulatedDevice d;
    d.identity = identity;
    d.configuration = {9,2,34,0,1,1,0,0x80,50, 9,4,number,0,1,3,0,0,0,
                       9,0x21,0x11,1,0,1,0x22,static_cast<Byte>(descriptor.size()),
                       static_cast<Byte>(descriptor.size() >> 8), 7,5,0x81,3,64,0,1};
    d.descriptions[number] = Report(descriptor.begin(), descriptor.end());
    d.drivers[0] = true;
    return d;
}
void queue(SimulatedDevice& d, usb::Bytes bytes, Byte endpoint = 0x81) {
    d.waiting[endpoint].emplace_back(bytes.begin(), bytes.end());
}
struct PartialPort : SimulatedPort {
    using SimulatedPort::SimulatedPort;
    int call(unsigned long command, void* argument) override {
        if (command == USB_FS_OPEN && static_cast<usb_fs_open*>(argument)->ep_no == 0x82) {
            errno = error = EBUSY;
            return -1;
        }
        return SimulatedPort::call(command, argument);
    }
};
struct PartialBus : SimulatedBus {
    std::unique_ptr<Port> open(const std::string& path, bool take) override {
        if (take) return std::make_unique<PartialPort>(devices.at(path));
        return SimulatedBus::open(path, take);
    }
};
}  // namespace

TEST(usb_diagnostic_list_starts_even_without_devices) {
    Run r;
    r.start(false);
    CHECK(r.lines.size() == 2 && r.diagnostic->taken() == 0);
    const auto& hello = r.lines.front();
    CHECK(member(hello,"type",Json::Type::String).text == "hello");
    CHECK(member(hello,"mode",Json::Type::String).text == "list" && number(hello,"seconds") == 0);
    member(hello,"version",Json::Type::String);
    member(hello,"system",Json::Type::String);
    CHECK(member(r.lines.back(),"type",Json::Type::String).text == "end");
    CHECK(member(r.lines.back(),"reason",Json::Type::String).text == "nothing_to_read");
}

TEST(usb_diagnostic_basilisk_receiver_keeps_all_three_interfaces_distinct) {
    Run r;
    auto& d = r.bus.devices["receiver"] = device_from_fixture(
        KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
    r.start();
    CHECK(r.diagnostic->taken() == 1);
    const auto& metadata = r.last("device");
    CHECK(number(metadata, "vendor") == 0x1532 && number(metadata, "product") == 0x00ab);
    const auto& interfaces = items(metadata, "interfaces");
    CHECK(interfaces.size() == 5);
    CHECK(number(interfaces[0], "longest_report") == 8 && number(interfaces[1], "longest_report") == 16);
    CHECK(number(interfaces[2], "longest_report") == 8 && flag(interfaces[1], "keyboard") && flag(interfaces[1], "mouse"));
    CHECK(number(interfaces[3], "number") == 4 && number(interfaces[4], "number") == 3);
    CHECK(flag(r.last("taken"), "ok") && number(r.last("taken"), "refused") == 0);
    r.tick();
    // Horizontal pan +9 leaves the vertical wheel at -1.
    d.waiting[0x81].push_back({8,0,9,0xff,1,2,0xff,0xfe});
    r.tick();
    r.check_input(1,1,{"Mouse4"},513,-257,-1);
    Report keyboard(16, 0);
    keyboard[0] = 1;
    keyboard[2] = 0x1a;
    d.waiting[0x82].push_back(keyboard);
    queue(d, fixture::shift_wa, 0x83);
    r.tick();
    r.check_input(1,3,{"Mouse4","LShift","W","A"},513,-257,-1);
    // Pointer report ID 10 shares the second interface with keyboard ID 1.
    d.waiting[0x82].push_back({10,16,0,0,2,0xff,0xff,2,0});
    queue(d, fixture::up, 0x83);
    r.tick();
    r.check_input(1,5,{"Mouse4","Mouse5","W"},512,-255,1);
    d.waiting[0x82].push_back({0x7f,0});  // unknown ID
    r.tick();
    r.tick(1s);
    const auto& status = r.last("status");
    CHECK(number(status,"not_understood") == 1 && number(status,"reports") == 6);
    CHECK(number(status,"lost") == 0 && number(status,"failed") == 0);
    r.diagnostic->stop("signal", r.t);
    CHECK(flag(r.last("returned"), "ok") && flag(r.last("returned"), "system_driver"));
    CHECK(!d.transfers_running_when_given_back && d.open_files == 0);
}

TEST(usb_diagnostic_assumed_basilisk_wired_reports_and_replug) {
    // No wired descriptor was supplied. Assume ID 7, five buttons, signed
    // 16-bit X/Y and separate vertical and horizontal wheel fields.
    Run r;
    auto& d = r.bus.devices["cable"] = single({0x1532, 0x00aa}, fixture::wide);
    r.start();
    CHECK(number(r.last("device"),"product") == 0x00aa);
    CHECK(!d.drivers.at(0));
    r.tick();
    queue(d, fixture::extremes);
    r.tick();
    r.check_input(1,1,{"Mouse4","Mouse5"},-32768,32767,-2);
    d.plugged = false;
    r.tick();
    CHECK(number(r.last("gone"), "id") == 1 && r.diagnostic->taken() == 0);
    d = single({0x1532, 0x00aa}, fixture::wide);
    r.tick(1100ms);
    CHECK(r.diagnostic->taken() == 1 && flag(r.last("taken",2),"ok"));
    r.tick();
    d.waiting[0x81].push_back({7,7,3,0,4,0,1,0});
    r.tick();
    r.check_input(2,1,{"LMB","RMB","MMB"},3,4,1);
}

TEST(usb_diagnostic_boot_and_nkro_keyboard_states_are_independent) {
    // ID 5 contains the 64-key bitmap from fixture::composite.
    Run r;
    auto& boot = r.bus.devices["boot"] = simulated_keyboard();
    boot.descriptions.clear();
    auto& nkro = r.bus.devices["nkro"] = single({0x1209, 2}, fixture::composite, 6);
    r.start();
    CHECK(r.diagnostic->taken() == 2 && boot.protocols.at(0) == 0);
    const auto& fallback = items(r.last("device"),"interfaces").at(0);
    CHECK(flag(fallback,"boot") && !flag(fallback,"described"));
    CHECK(number(fallback,"longest_report") == 8);
    const auto& multi = items(r.last("device",2),"interfaces").at(0);
    CHECK(flag(multi,"keyboard") && flag(multi,"mouse") && number(multi,"longest_report") == 9);
    CHECK(number(multi,"number") == 6 && !nkro.drivers.at(0));
    r.tick();
    queue(boot, fixture::shift_wa);
    queue(nkro, fixture::many);
    r.tick();
    r.check_input(1,1,{"LShift","W","A"});
    const std::set<std::string> ten{"A","B","C","D","E","F","G","H","W","F10"};
    r.check_input(2,1,ten);
    queue(boot, fixture::rollover);
    nkro.waiting[0x81].push_back({9,3,0xfe});
    r.tick(20ms);
    r.check_input(1,2,{"LCtrl","W","A"});
    r.check_input(2,2,ten,3,-2);
    queue(boot, fixture::up);
    nkro.waiting[0x81].push_back({11,0x1a});
    r.tick();
    queue(nkro, fixture::empty);
    r.tick();
    r.check_input(1,3,{});
    r.check_input(2,4,{"W"},3,-2);
    nkro.waiting[0x81].push_back({11,0});
    r.tick();
    r.check_input(2,5,{},3,-2);
}

TEST(usb_diagnostic_one_refusal_preserves_remaining_receiver_functions) {
    Run<PartialBus> r;
    auto& d = r.bus.devices["receiver"] = device_from_fixture(
        KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
    r.start();
    CHECK(flag(r.last("taken"),"ok") && number(r.last("taken"),"refused") == 1);
    CHECK(member(r.last("error"),"where",Json::Type::String).text == "read");
    CHECK(number(r.last("error"),"errno") == EBUSY);
    r.tick();
    d.waiting[0x81].push_back({1,0,0,0,7,0,3,0});
    d.waiting[0x82].push_back({10,16,0,0,2,0xff,0xff,2,0});
    queue(d, fixture::shift_wa, 0x83);
    r.tick();
    r.check_input(1,2,{"LMB","LShift","W","A"},7,3);
    CHECK(d.waiting[0x82].size() == 1);
    r.diagnostic->stop("signal", r.t);
    CHECK(d.initialised == 0 && !d.transfers_running_when_given_back && d.open_files == 0);
    CHECK(d.given_back == 1 && d.drivers.at(0) && d.drivers.at(1) && d.drivers.at(2));
}

TEST(usb_diagnostic_rate_windows_and_coalesced_totals) {
    // Simulated clock, one completion per service. No throughput claim.
    Run r;
    auto& d = r.bus.devices["mouse"] = single({0x1209, 3}, fixture::mouse);
    r.start();
    r.tick(0us);
    int total = 0;
    for (const auto interval : {125us, 1000us}) {
        const int rate = static_cast<int>(1s / interval);
        const auto start = r.lines.size();
        for (int i = 0; i < rate; ++i) {
            d.waiting[0x81].push_back({0,1,0xff});
            r.tick(interval);
        }
        total += rate;
        const auto& status = r.last("status");
        CHECK(number(status,"rate_hz") == rate && number(status,"reports") == total);
        CHECK(number(status,"longest_gap_us") == static_cast<double>(interval.count()) && number(status,"lost") == 0);
        CHECK(number(status,"not_understood") == 0 && number(status,"failed") == 0);
        CHECK(r.lines.size() > start + 1 && r.lines.size() <= start + 61);  // plus one status
    }
    r.tick(20ms);
    r.check_input(1,total,{},total,-total);
}
#endif
