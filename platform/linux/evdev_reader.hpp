// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Reads keyboards and mice from /dev/input on its own thread. A second thread finds and
// opens hotplugged devices: that can take tens of milliseconds, and the kernel buffers
// only a few dozen events before it drops motion.
//
// evdev delivers input no matter which window has focus. So devices are open only
// while active, which the application must tie to its own focus. Devices are opened
// read-only and never grabbed: the desktop keeps working and nothing is recorded.
#include "evdev_decoder.hpp"
#include "kbm/latency.hpp"
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace kbm::evdev {

struct DeviceInfo {
    std::string path, name;
    bool keyboard = false, mouse = false;
};
struct Access {
    std::vector<DeviceInfo> usable;
    std::size_t denied = 0;  // keyboards and mice this user may not read
};
// Which devices could be opened right now. Reads no events.
Access probe_access();

class Reader {
public:
    explicit Reader(Input& input) : Reader(input, {}) {}
    // For tests: use just the device with this name, and take it exclusively so its made-up
    // input cannot reach the desktop. `look_in` is where devices are looked for.
    Reader(Input& input, std::string exclusive_test_device, std::string look_in = "/dev/input");
    ~Reader();
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;

    void set_active(bool active);  // returns at once; the thread follows

    struct Diagnostics {
        std::vector<DeviceInfo> devices;
        std::uint64_t reports = 0, resyncs = 0;
        std::uint32_t connected = 0, disconnected = 0;  // while active, after the first scan
        LatencySummary read_latency;  // kernel timestamp to this thread
        double report_hz = 0;         // of the mouse that moved last
    };
    [[nodiscard]] Diagnostics diagnostics() const;
    void reset_diagnostics();
    // Kernel time of the oldest report since the last call.
    std::optional<Time> take_oldest_event();
private:
    struct Device;
    void read_loop();
    void watch_loop();
    // Opens every usable device that is not open yet. Either thread may call it.
    std::vector<std::unique_ptr<Device>> open_new();
    std::unique_ptr<Device> open_device(const std::string& path);
    void adopt(std::unique_ptr<Device> device, bool hotplugged);
    void read_device(Device& device);
    void close_all();
    static void wake(int fd);

    DeviceHub hub_;
    const std::string test_device_, directory_;
    std::map<std::string, std::unique_ptr<Device>> devices_;  // reader thread only
    std::vector<std::unique_ptr<Device>> unplugged_;          // reader thread only
    std::atomic<int> next_id_{1};
    int wake_fd_ = -1, watch_fd_ = -1, watch_wake_fd_ = -1;
    // Counts every change, so that the reader cannot miss a quick off and on. Odd: active.
    std::atomic<std::uint32_t> changes_{0};
    std::atomic<bool> stop_{false};

    mutable std::mutex mutex_;  // guards everything below
    Diagnostics diagnostics_;
    LatencyStats read_latency_;
    std::map<DeviceHub::Id, ReportRate> rates_;
    DeviceHub::Id last_mover_ = 0;
    std::optional<Time> oldest_;
    std::set<std::string> claimed_;                  // paths open or being opened
    std::vector<std::unique_ptr<Device>> incoming_;  // opened by the watcher, not adopted yet

    std::thread reader_, watcher_;
};

}  // namespace kbm::evdev
