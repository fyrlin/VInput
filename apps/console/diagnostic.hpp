// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lists USB keyboards and mice, or takes them for a while and shows what they send.
// Output: docs/DIAGNOSTIC.md. Knows nothing of any game.
#include "bus.hpp"
#include "kbm/input.hpp"
#include "reader.hpp"
#include <functional>
#include <map>

namespace kbm::diag {

struct Options {
    bool watch = false;                        // false: only list, and take nothing
    Time limit = std::chrono::seconds(120);  // 0: none
    std::string version, system;                        // as the system calls itself
    DeviceHub* hub = nullptr;                // set: all devices feed this one, and no input is written out
    std::function<void(Time)> before_end;    // at the end, before the devices are given back
};

class Diagnostic {
public:
    using Write = std::function<bool(const std::string& line)>;  // false: nobody reads any more
    using Sleep = std::function<Time(Time)>;                     // waits, and returns the time after it
    Diagnostic(Bus& bus, Options options, Write write, Sleep sleep);
    ~Diagnostic();  // gives everything back
    Diagnostic(const Diagnostic&) = delete;
    Diagnostic& operator=(const Diagnostic&) = delete;

    void start(Time now);
    // Call about every millisecond. False: it has ended.
    bool step(Time now);
    // Gives every device back and says so. Only the first call counts.
    void stop(const char* reason, Time now);
    [[nodiscard]] KeySet keys() const;  // down now, on any device
    // Of all devices since the start, also those that are gone: movement as they reported it, how
    // many reports had some, and how many were lost or not understood.
    struct Moved { MouseCounts counts; std::uint64_t reports = 0, lost = 0; };
    [[nodiscard]] Moved moved() const;
    [[nodiscard]] std::size_t taken() const { return devices_.size(); }

private:
    struct Device;
    struct Seen { Port::Identity identity; std::vector<usb::Source> sources; std::vector<usb::HidInterface> had_driver; std::string interfaces; const char* unusable = nullptr; };
    void scan(Time& now);
    bool look(Port& port, Seen& seen, int id, Time now);
    void take(const std::string& path, int id, const Seen& before, Time& now);  // may wait, and then moves `now` on
    void service(Device& device, Time now);
    void show(Device& device, Time now);
    void status(Device& device, Time now);
    void return_device(Device& device);
    void line(const char* type, Time now, const std::string& fields);
    void problem(const char* where, int error, int id, Time now);
    [[nodiscard]] static std::optional<bool> any_driver(Port& port, const std::vector<usb::Source>& sources);

    Bus& bus_;
    Options options_;
    Write write_;
    Sleep sleep_;
    std::map<std::string, int> known_;   // by path: its id
    bool scanned_ = false;  // once: what comes later was plugged in while we run
    std::map<std::string, int> failed_;  // by path and model: how often taking it failed
    std::vector<std::unique_ptr<Device>> devices_;
    Moved gone_;  // of devices no longer there
    static void add(Moved& to, const Device& device);
    int next_id_ = 1, last_scan_error_ = 0;
    Time started_{0}, next_scan_{0};
    std::optional<Time> escape_since_;
    bool ended_ = false, writable_ = true;
};
}  // namespace kbm::diag
