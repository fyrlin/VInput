// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "evdev_reader.hpp"
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <system_error>
#include <time.h>
#include <unistd.h>
#include <utility>

namespace kbm::evdev {
namespace {
constexpr const char* directory = "/dev/input";
constexpr std::size_t word_bits = 8 * sizeof(unsigned long);

struct Fd {
    int value = -1;
    explicit Fd(int fd) : value(fd) {}
    ~Fd() { if (value >= 0) ::close(value); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
};
template <std::size_t Bits> struct Bitmap {
    std::array<unsigned long, (Bits + word_bits - 1) / word_bits> words{};
    [[nodiscard]] bool operator[](std::size_t bit) const { return (words[bit / word_bits] >> (bit % word_bits)) & 1; }
};
Time monotonic_now() {
    return std::chrono::duration_cast<Time>(std::chrono::steady_clock::now().time_since_epoch());
}
bool is_event_node(const std::string& name) { return name.starts_with("event"); }

struct Described { DeviceInfo info; bool hires_wheel = false; };

// sysfs prints capabilities as hexadecimal words, most significant first.
template <std::size_t Bits> Bitmap<Bits> read_bitmap(const std::string& file) {
    std::ifstream in(file);
    std::vector<unsigned long> words;
    for (unsigned long word; in >> std::hex >> word;) words.push_back(word);
    Bitmap<Bits> out;
    for (std::size_t i = 0; i < std::min(words.size(), out.words.size()); ++i) out.words[i] = words[words.size() - 1 - i];
    return out;
}
// Describes a node without opening it: closing an input device takes the kernel several
// milliseconds, and most nodes are not keyboards or mice.
std::optional<Described> describe(const std::filesystem::path& node) {
    const auto base = "/sys/class/input/" + node.filename().string() + "/device/";
    const auto keys = read_bitmap<KEY_CNT>(base + "capabilities/key");
    const auto axes = read_bitmap<REL_CNT>(base + "capabilities/rel");
    Described d;
    d.info.path = node;
    d.info.mouse = axes[REL_X] && axes[REL_Y] && keys[BTN_LEFT];
    d.info.keyboard = keys[KEY_W] && keys[KEY_SPACE] && keys[KEY_ENTER];
    if (!d.info.mouse && !d.info.keyboard) return std::nullopt;  // power buttons, touchpads, lids
    d.hires_wheel = axes[REL_WHEEL_HI_RES];
    std::ifstream name(base + "name");
    std::getline(name, d.info.name);
    return d;
}
KeySet held_keys(int fd) {
    Bitmap<KEY_CNT> state;
    KeySet out;
    if (::ioctl(fd, EVIOCGKEY(sizeof state.words), state.words.data()) < 0) return out;
    for (unsigned code = 0; code < KEY_CNT; ++code)
        if (state[code])
            if (const auto key = key_from_code(code)) out.set(index(*key));
    return out;
}
}  // namespace

struct Reader::Device {
    Fd fd;
    DeviceHub::Id id;
    DeviceInfo info;
    Decoder decoder;
    bool gone = false;
};

Access probe_access() {
    Access out;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (!is_event_node(entry.path().filename())) continue;
        auto d = describe(entry.path());
        if (!d) continue;
        if (::access(entry.path().c_str(), R_OK) == 0) out.usable.push_back(std::move(d->info));
        else ++out.denied;
    }
    return out;
}

Reader::Reader(Input& input, std::string exclusive_test_device, std::string look_in)
    : hub_(input), test_device_(std::move(exclusive_test_device)), directory_(std::move(look_in)) {
    Fd wake_fd(::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)), watch_wake_fd(::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)),
        watch_fd(::inotify_init1(IN_CLOEXEC | IN_NONBLOCK));
    // ATTRIB matters: udev sets permissions shortly after the node appears.
    if (wake_fd.value < 0 || watch_wake_fd.value < 0 || watch_fd.value < 0 ||
        ::inotify_add_watch(watch_fd.value, directory_.c_str(), IN_CREATE | IN_ATTRIB) < 0)
        throw std::system_error(errno, std::generic_category(), "watching " + directory_);
    wake_fd_ = std::exchange(wake_fd.value, -1);
    watch_wake_fd_ = std::exchange(watch_wake_fd.value, -1);
    watch_fd_ = std::exchange(watch_fd.value, -1);
    reader_ = std::thread([this] { read_loop(); });
    watcher_ = std::thread([this] { watch_loop(); });
}
Reader::~Reader() {
    stop_ = true;
    wake(watch_wake_fd_);
    watcher_.join();  // first, so nothing is handed over after the reader has gone
    wake(wake_fd_);
    reader_.join();
    for (const int fd : {watch_fd_, watch_wake_fd_, wake_fd_}) ::close(fd);
}
void Reader::wake(int fd) {
    const std::uint64_t one = 1;
    (void)!::write(fd, &one, sizeof one);
}
void Reader::set_active(bool active) {
    auto now = changes_.load();
    while ((now % 2 == 1) != active)
        if (changes_.compare_exchange_weak(now, now + 1)) return wake(wake_fd_);
}

void Reader::watch_loop() {
    std::array<pollfd, 2> fds{{{watch_wake_fd_, POLLIN, 0}, {watch_fd_, POLLIN, 0}}};
    while (!stop_) {
        if (::poll(fds.data(), fds.size(), -1) < 0 && errno != EINTR) return;
        if (!fds[1].revents) continue;
        alignas(inotify_event) char buffer[4096];
        while (::read(watch_fd_, buffer, sizeof buffer) > 0) {}  // which node does not matter
        if (changes_ % 2 == 0) continue;  // activation scans everything anyway
        auto found = open_new();
        if (found.empty()) continue;
        {
            const std::scoped_lock lock(mutex_);
            std::move(found.begin(), found.end(), std::back_inserter(incoming_));
        }
        wake(wake_fd_);
    }
}

void Reader::read_loop() {
    bool running = false;
    std::uint32_t seen = 0;
    std::vector<pollfd> fds;
    std::vector<Device*> order;
    while (!stop_) {
        if (const auto changes = changes_.load(); changes != seen) {
            seen = changes;
            if (running) close_all();
            running = changes % 2 == 1;
            if (running) {
                // Nothing is being read yet, so scanning here delays no input.
                for (auto& device : open_new()) adopt(std::move(device), false);
                hub_.focus_gained(monotonic_now());
            }
        }
        std::vector<std::unique_ptr<Device>> incoming;
        {
            const std::scoped_lock lock(mutex_);
            incoming.swap(incoming_);
            if (!running) for (const auto& device : incoming) claimed_.erase(device->info.path);
        }
        if (running) for (auto& device : incoming) adopt(std::move(device), true);
        incoming.clear();  // arrived after focus was lost: closed unread

        fds.assign({{wake_fd_, POLLIN, 0}});
        order.clear();
        for (auto& [path, device] : devices_) {
            fds.push_back({device->fd.value, POLLIN, 0});
            order.push_back(device.get());
        }
        if (::poll(fds.data(), fds.size(), -1) < 0 && errno != EINTR) break;
        if (fds[0].revents) {
            std::uint64_t ignored;
            (void)!::read(wake_fd_, &ignored, sizeof ignored);
            // Losing focus takes priority over any input that arrived with it.
            if (stop_ || changes_ != seen) continue;
        }
        for (std::size_t i = 0; i < order.size(); ++i)
            if (fds[i + 1].revents) read_device(*order[i]);
        for (auto it = devices_.begin(); it != devices_.end();) {
            if (!it->second->gone) { ++it; continue; }
            hub_.disconnect(it->second->id, monotonic_now());
            {
                const std::scoped_lock lock(mutex_);
                ++diagnostics_.disconnected;
                std::erase_if(diagnostics_.devices, [&](const auto& d) { return d.path == it->first; });
                claimed_.erase(it->first);
            }
            unplugged_.push_back(std::move(it->second));  // closing is slow, so do it once input stops
            it = devices_.erase(it);
        }
    }
    close_all();
}

std::vector<std::unique_ptr<Reader::Device>> Reader::open_new() {
    std::vector<std::unique_ptr<Device>> found;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory_, error)) {
        if (!is_event_node(entry.path().filename())) continue;
        const std::string path = entry.path();
        {
            const std::scoped_lock lock(mutex_);
            if (!claimed_.insert(path).second) continue;
        }
        if (auto device = open_device(path)) {
            found.push_back(std::move(device));
        } else {
            const std::scoped_lock lock(mutex_);
            claimed_.erase(path);
        }
    }
    return found;
}

std::unique_ptr<Reader::Device> Reader::open_device(const std::string& path) {
    const auto described = describe(path);
    if (!described || (!test_device_.empty() && described->info.name != test_device_)) return nullptr;
    Fd fd(::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC));
    if (fd.value < 0) return nullptr;  // often just early: udev grants access moments later
    if (!test_device_.empty() && ::ioctl(fd.value, EVIOCGRAB, 1) < 0) return nullptr;
    // Same clock as steady_clock, so latency can be computed. Without it, timestamps
    // would be wall-clock time and useless to the core.
    int clock = CLOCK_MONOTONIC;
    if (::ioctl(fd.value, EVIOCSCLOCKID, &clock) < 0) return nullptr;
    const int id = next_id_++;
    return std::unique_ptr<Device>(new Device{Fd(std::exchange(fd.value, -1)), id, described->info, Decoder(id, described->hires_wheel)});
}

void Reader::adopt(std::unique_ptr<Device> device, bool hotplugged) {
    hub_.connect(device->id, held_keys(device->fd.value));
    {
        const std::scoped_lock lock(mutex_);
        diagnostics_.devices.push_back(device->info);
        diagnostics_.connected += hotplugged;
    }
    const auto path = device->info.path;
    devices_.emplace(path, std::move(device));
}

void Reader::read_device(Device& device) {
    std::array<input_event, 64> events;
    for (;;) {
        const auto bytes = ::read(device.fd.value, events.data(), sizeof events);
        if (bytes < 0 && errno == EINTR) continue;
        if (bytes <= 0) {
            if (bytes == 0 || errno != EAGAIN) device.gone = true;  // ENODEV: unplugged
            return;
        }
        const auto now = monotonic_now();
        const auto count = static_cast<std::size_t>(bytes) / sizeof(input_event);
        for (std::size_t i = 0; i < count; ++i) {
            const auto result = device.decoder.feed(events[i], hub_);
            if (result.resync) hub_.sync(device.id, held_keys(device.fd.value), now);
            if (!result.report && !result.resync) continue;
            const auto t = event_time(events[i]);
            const std::scoped_lock lock(mutex_);
            diagnostics_.resyncs += result.resync;
            if (!result.report) continue;
            ++diagnostics_.reports;
            read_latency_.add(now - t);
            if (!oldest_) oldest_ = t;
            if (result.motion) {
                rates_[device.id].add(t);
                last_mover_ = device.id;
            }
        }
    }
}

void Reader::close_all() {
    hub_.focus_lost(monotonic_now());
    devices_.clear();
    unplugged_.clear();
    const std::scoped_lock lock(mutex_);
    for (const auto& device : diagnostics_.devices) claimed_.erase(device.path);
    diagnostics_.devices.clear();
    rates_.clear();
    oldest_.reset();
}

Reader::Diagnostics Reader::diagnostics() const {
    Diagnostics out;
    LatencyStats latency;
    ReportRate rate;
    {
        const std::scoped_lock lock(mutex_);
        out = diagnostics_;
        latency = read_latency_;
        if (const auto it = rates_.find(last_mover_); it != rates_.end()) rate = it->second;
    }
    // Sorting thousands of samples under the lock would hold up the reader.
    out.read_latency = latency.summary();
    out.report_hz = rate.hertz();
    return out;
}
void Reader::reset_diagnostics() {
    const std::scoped_lock lock(mutex_);
    diagnostics_.reports = diagnostics_.resyncs = 0;
    diagnostics_.connected = diagnostics_.disconnected = 0;
    read_latency_.reset();
    rates_.clear();
}
std::optional<Time> Reader::take_oldest_event() {
    const std::scoped_lock lock(mutex_);
    return std::exchange(oldest_, std::nullopt);
}
}  // namespace kbm::evdev
