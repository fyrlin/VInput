// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The diagnostic program against simulated devices. Not evidence about a console.
#include "diagnostic.hpp"
#include "simulated_bus.hpp"
#include "test.hpp"

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;

namespace {
constexpr auto mouse_path = "/dev/ugen0.2", keyboard_path = "/dev/ugen0.3";
struct Bench {
    SimulatedBus bus;
    std::vector<std::string> lines;
    bool reading = true;
    Time t = 1s;
    std::unique_ptr<Diagnostic> diagnostic;
    SimulatedDevice& mouse() { return bus.devices.at(mouse_path); }
    SimulatedDevice& keyboard() { return bus.devices.at(keyboard_path); }
    Bench() {
        bus.devices[mouse_path] = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
        bus.devices[keyboard_path] = simulated_keyboard();
    }
    void start(bool watch) {
        Options o;
        o.watch = watch;
        diagnostic = std::make_unique<Diagnostic>(bus, o, [this](const std::string& l) { if (reading) lines.push_back(l); return reading; }, [this](Time d) { return t += d; });
        diagnostic->start(t);
    }
    bool run(Time time) {
        for (const auto until = t + time; t < until;) if (!diagnostic->step(t += 1ms)) return false;
        return true;
    }
    [[nodiscard]] int count(std::string_view part) const {
        return static_cast<int>(std::count_if(lines.begin(), lines.end(), [&](const auto& l) { return l.find(part) != l.npos; }));
    }
    [[nodiscard]] std::string last(std::string_view part) const {
        for (auto l = lines.rbegin(); l != lines.rend(); ++l) if (l->find(part) != l->npos) return *l;
        return {};
    }
};
Report move(std::int16_t x, std::int16_t y, std::uint8_t buttons = 0, std::int8_t wheel = 0) {
    const auto a = static_cast<std::uint16_t>(x), b = static_cast<std::uint16_t>(y);
    return {buttons, 0, 0, static_cast<std::uint8_t>(wheel), static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(a >> 8), static_cast<std::uint8_t>(b), static_cast<std::uint8_t>(b >> 8)};
}
bool has(const std::string& line, std::string_view part) { return line.find(part) != line.npos; }
}  // namespace

TEST(diagnostic_list_changes_nothing) {
    Bench b;
    b.start(false);
    CHECK(!b.diagnostic->step(b.t));
    CHECK(b.count("\"type\":\"device\"") == 2 && b.count("\"usable\":true") == 2 && b.count("\"reason\":\"done\"") == 1);
    for (const auto* d : {&b.mouse(), &b.keyboard()})
        CHECK(d->detached == 0 && d->given_back == 0 && d->protocols.empty() && d->initialised == 0 && d->open_files == 0);
    // Number and place differ on this mouse.
    const auto found = usb::find_interfaces(b.mouse().configuration);
    CHECK(found.size() == 5 && found[3].number == 4 && found[3].index == 3 && found[4].number == 3 && found[4].index == 4);
}
TEST(diagnostic_shows_mouse_and_keyboard) {
    Bench b;
    b.start(true);
    CHECK(b.diagnostic->taken() == 2 && b.count("\"type\":\"taken\",") == 2);
    b.mouse().waiting[0x81].push_back(move(300, -20, 0b10001, -1));
    b.keyboard().waiting[0x81].push_back({2, 0, 0x1a, 0, 0, 0, 0, 0});
    CHECK(b.run(20ms));
    const auto mouse = b.last("\"wheel\":-1"), keyboard = b.last("\"W\"");
    CHECK(has(mouse, "\"motion\":[300,-20]") && has(mouse, "\"id\":1,") && has(mouse, "\"reports\":1,\"lost\":0"));
    CHECK(has(keyboard, "\"id\":2,") && has(keyboard, "\"motion\":[0,0]"));
    // The very first movement counts, however small, and nothing is counted twice.
    for (int i = 0; i < 1000; ++i) { b.mouse().waiting[0x81].push_back(move(1, 1, 0)); b.run(1ms); }
    b.run(30ms);
    CHECK(has(b.last("\"type\":\"input\",\"time_us\""), "\"motion\":[1300,980]"));
    CHECK(b.count("\"id\":1,\"keys\"") < 70);  // about 60 a second
    CHECK(b.count("\"type\":\"status\"") == 2);
}
TEST(diagnostic_gives_everything_back_whatever_ends_it) {
    for (const std::string how : {"time", "escape", "output_closed", "signal", "destroyed"}) {
        Bench b;
        b.start(true);
        CHECK(!b.mouse().drivers.at(0) && !b.mouse().drivers.at(1) && !b.keyboard().drivers.at(0));
        if (how == "time") CHECK(!b.run(121s));
        if (how == "escape") { b.keyboard().waiting[0x81].push_back({0, 0, 0x29, 0, 0, 0, 0, 0}); CHECK(b.run(1900ms)); CHECK(!b.run(200ms)); }
        if (how == "output_closed") { b.reading = false; CHECK(!b.run(1100ms)); }
        if (how == "signal") b.diagnostic->stop("signal", b.t);
        if (how == "destroyed") b.diagnostic.reset();
        else if (how != "output_closed") CHECK(has(b.lines.back(), "\"reason\":\"" + how + "\"") && b.count("\"type\":\"returned\"") == 2);
        for (const auto* d : {&b.mouse(), &b.keyboard()}) {
            CHECK(d->given_back == 1 && d->initialised == 0 && !d->transfers_running_when_given_back);
            for (const auto& [place, attached] : d->drivers) CHECK(attached);
        }
        b.diagnostic.reset();
        CHECK(b.mouse().given_back == 1 && b.mouse().open_files == 0);
    }
}
TEST(diagnostic_unplugged_and_plugged_in_again) {
    Bench b;
    b.start(true);
    b.keyboard().waiting[0x81].push_back({0, 0, 0x1a, 0, 0, 0, 0, 0});
    b.run(10ms);
    b.keyboard().plugged = false;
    b.run(1500ms);
    CHECK(b.count("\"type\":\"gone\"") == 1 && b.diagnostic->taken() == 1 && b.keyboard().given_back == 0);
    b.keyboard().plugged = true;
    b.keyboard().drivers[0] = true;
    b.run(1500ms);
    CHECK(b.diagnostic->taken() == 2 && b.count("\"type\":\"device\",") == 3 && has(b.last("\"type\":\"taken\""), "\"id\":3,"));
}
TEST(diagnostic_says_when_it_may_not) {
    Bench b;
    b.mouse().deny_open = EPERM;
    b.keyboard().deny_take = EACCES;
    b.start(true);
    b.run(5s);
    CHECK(b.diagnostic->taken() == 0 && b.count("\"where\":\"open\"") == 1 && b.count("\"where\":\"take\"") == 1);
    CHECK(b.mouse().given_back == 0 && b.keyboard().given_back == 0 && b.keyboard().detached == 0);
}
TEST(diagnostic_gives_up_and_gives_back) {
    Bench b;
    b.mouse().stubborn = true;             // the system's driver never lets go
    b.keyboard().refuses_endpoints = true;
    b.start(true);
    b.run(10s);
    CHECK(b.diagnostic->taken() == 0 && b.count("\"ok\":false") == 2 && b.count("\"type\":\"returned\"") == 2);
    CHECK(b.mouse().given_back == 1 && b.keyboard().given_back == 1);
}
TEST(diagnostic_leaves_other_devices_alone) {
    Bench b;
    b.keyboard().identity.vendor = 0x054c;
    b.mouse().configuration.resize(20);  // damaged
    b.start(true);
    b.run(3s);
    CHECK(b.diagnostic->taken() == 0 && b.count("\"usable\":false") == 2 && b.keyboard().detached + b.mouse().detached == 0);
    CHECK(b.keyboard().descriptions_read == 0);
}
TEST(diagnostic_never_takes_a_controller) {
    const Report gamepad_with_w = {5, 1, 9, 5, 0xa1, 1, 5, 7, 9, 0x1a, 0x15, 0, 0x25, 1, 0x75, 1, 0x95, 1, 0x81, 2, 0x95, 7, 0x81, 1, 0xc0};
    CHECK(usb::ReportFormat::parse(gamepad_with_w)->controller());
    Bench b;
    b.keyboard().descriptions[0] = gamepad_with_w;
    b.mouse().descriptions[4] = gamepad_with_w;  // one part of several
    b.start(true);
    CHECK(b.diagnostic->taken() == 0 && b.count("\"why\":\"controller\"") == 2);
    Bench c;
    c.mouse().descriptions.erase(4);  // who knows what it is
    c.start(true);
    CHECK(c.diagnostic->taken() == 1 && c.mouse().detached == 0 && c.count("\"why\":\"unclear\"") == 1);
}
TEST(diagnostic_uses_place_not_number_for_drivers) {
    Bench b;
    b.mouse().descriptions[3] = b.mouse().descriptions[1];  // keys on the interface numbered 3, in place 4
    b.start(true);
    CHECK(!b.mouse().drivers.at(4) && b.mouse().drivers.at(3));
}
TEST(diagnostic_uses_the_boot_format_only_if_it_must) {
    Bench b;
    b.keyboard().descriptions.clear();
    b.start(true);
    CHECK(b.keyboard().protocols.at(0) == 0 && b.mouse().protocols.at(0) == 1 && b.count("\"described\":false") == 1);
    Bench c;
    c.keyboard().descriptions.clear();
    c.keyboard().refuses_protocol = true;  // then its format is not known
    c.start(true);
    CHECK(c.diagnostic->taken() == 1 && c.keyboard().given_back == 1);
}
TEST(diagnostic_gives_back_what_it_can_no_longer_read) {
    Bench b;
    b.start(true);
    b.keyboard().waiting[0x81].push_back({0, 0, 0x1a, 0, 0, 0, 0, 0});
    b.run(10ms);
    b.keyboard().broken = true;  // every question fails, but it is still plugged in
    b.run(10s);
    CHECK(b.diagnostic->taken() == 1 && b.keyboard().drivers.at(0));
    CHECK(b.count("\"type\":\"gone\"") == 3 && b.keyboard().given_back == 3);  // three attempts, then no more
}
TEST(diagnostic_looks_again_before_it_takes) {
    auto other = simulated_keyboard();
    other.identity.vendor = 0x054c;
    auto pad = simulated_keyboard();
    pad.descriptions[0] = {5, 1, 9, 5, 0xa1, 1, 5, 7, 9, 0x1a, 0x15, 0, 0x25, 1, 0x75, 1, 0x95, 1, 0x81, 2, 0x95, 7, 0x81, 1, 0xc0};
    for (const auto* quick : {&other, &pad}) {
        Bench b;
        b.bus.devices.erase(mouse_path);
        b.bus.replace_on_take = quick;
        b.start(true);
        b.run(2s);
        CHECK(b.diagnostic->taken() == 0 && b.keyboard().detached == 0 && b.keyboard().given_back == 0);
        CHECK(b.count("\"where\":\"changed\"") == 1 && b.count("\"usable\":false") == 1);
    }
}
TEST(diagnostic_takes_nothing_if_nobody_reads) {
    Bench b;
    b.reading = false;
    b.start(true);
    CHECK(!b.run(10ms));
    CHECK(b.mouse().detached == 0 && b.keyboard().detached == 0 && b.mouse().given_back == 0);
}
TEST(diagnostic_time_never_goes_back) {
    Bench b;
    b.mouse().stubborn = true;  // a second passes before it gives up
    b.start(true);
    b.run(3s);
    b.diagnostic->stop("signal", b.t);
    long long last = 0;
    for (const auto& l : b.lines) {
        const auto t = std::stoll(l.substr(l.find("time_us") + 9));
        CHECK(t >= last);
        last = t;
    }
}
TEST(diagnostic_claims_no_return_it_has_not_seen) {
    for (const std::string what : {"normal", "another device", "one driver missing", "an unread one missing", "never had one"}) {
        Bench b;
        b.bus.devices.erase(keyboard_path);
        if (what == "never had one") for (auto& [place, attached] : b.mouse().drivers) attached = false;
        std::vector<std::string> lines;
        Time t = 1s;
        bool ending = false;
        Options o;
        o.watch = true;
        Diagnostic d(b.bus, o, [&](const std::string& l) { lines.push_back(l); return true; }, [&](Time wait) {
            if (ending && what == "another device") b.mouse() = simulated_keyboard();
            if (ending && what == "one driver missing") b.mouse().drivers.at(1) = false;
            if (ending && what == "an unread one missing") b.mouse().drivers.at(3) = false;
            return t += wait;
        });
        d.start(t);
        CHECK(d.taken() == 1);
        ending = true;
        if (what == "never had one") b.mouse().drivers.clear();
        d.stop("signal", t);
        const auto line = std::find_if(lines.begin(), lines.end(), [](const auto& l) { return has(l, "\"type\":\"returned\""); });
        CHECK(line != lines.end());
        CHECK(has(*line, what == "normal" ? "\"system_driver\":true" : what.ends_with("missing") ? "\"system_driver\":false" : "\"system_driver\":null"));
    }
}
TEST(diagnostic_names_the_reason_when_reading_is_refused) {
    Bench b;
    b.keyboard().refuses_transfers = true;
    b.start(true);
    CHECK(has(b.last("\"where\":\"read\""), "\"errno\":" + std::to_string(EPERM)));
    CHECK(b.diagnostic->taken() == 1 && b.keyboard().given_back == 1);
}
TEST(diagnostic_takes_nothing_the_system_will_not_let_go) {
    Bench b;
    b.keyboard().silent = b.keyboard().refuses_detach = true;  // refused, and it does not say who has it
    b.mouse().silent = true;                                   // only does not say
    b.start(true);
    b.run(3s);
    CHECK(b.diagnostic->taken() == 1 && b.mouse().detached > 0);
    CHECK(b.keyboard().protocols.empty() && b.keyboard().given_back == 0 && b.keyboard().initialised == 0);
    CHECK(b.count("\"where\":\"detach\"") == 1 && has(b.last("\"ok\":false"), "\"id\":2,"));
}
TEST(diagnostic_failures_count_for_one_model_only) {
    Bench b;
    b.keyboard().refuses_transfers = true;
    b.start(true);
    const auto replug = [&] { b.keyboard().plugged = false; b.run(1100ms); b.keyboard().plugged = true; b.run(1100ms); };
    for (int i = 0; i < 5; ++i) replug();
    CHECK(b.keyboard().given_back == 3 && b.diagnostic->taken() == 1);
    b.keyboard().refuses_transfers = false;
    b.keyboard().identity.product = 42;
    replug();
    CHECK(b.diagnostic->taken() == 2);
}
TEST(diagnostic_remembers_what_retries_have_done) {
    {   // One part is let go on the second attempt, the others never: that one must go back.
        Bench b;
        b.bus.devices.erase(keyboard_path);
        int calls = 0;
        b.mouse().on_detach = [&](std::uint8_t place) { return ++calls > 3 && place == 0 ? 0 : EBUSY; };
        b.start(true);
        CHECK(b.diagnostic->taken() == 0 && b.mouse().detached == 1 && b.mouse().given_back == 1 && b.mouse().drivers.at(0));
    }
    {   // Let go, taken back, then refused without a word on who has it.
        Bench b;
        b.bus.devices.erase(mouse_path);
        auto& k = b.keyboard();
        k.stubborn = true;
        int calls = 0;
        k.on_detach = [&](std::uint8_t) { if (++calls == 1) return 0; k.silent = true; return EPERM; };
        b.start(true);
        CHECK(b.diagnostic->taken() == 0 && k.protocols.empty() && k.initialised == 0 && k.given_back == 1);
        CHECK(b.count("\"where\":\"detach\"") == 1);
    }
    {   // Refused at first only.
        Bench b;
        int calls = 0;
        b.keyboard().on_detach = [&](std::uint8_t) { return ++calls < 3 ? EBUSY : 0; };
        b.start(true);
        CHECK(b.diagnostic->taken() == 2 && b.count("\"type\":\"error\"") == 0);
    }
}
