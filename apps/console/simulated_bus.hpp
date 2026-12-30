// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A USB bus that exists only in memory, for tests and the demonstration on a PC.
// It follows FreeBSD 11 where known: one queue of finished transfers for each open device; detaching always
// "succeeds"; the system's driver returns only once the device has started afresh.
// A real console may behave differently.
#include "bus.hpp"
#include "usbfs.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <utility>

namespace kbm::diag {
using Report = std::vector<std::uint8_t>;
struct SimulatedDevice {
    Port::Identity identity;
    std::vector<std::uint8_t> configuration;
    std::map<std::uint8_t, Report> descriptions;       // by interface number
    std::map<std::uint8_t, bool> drivers;              // by the interface's place
    std::map<std::uint8_t, std::deque<Report>> waiting;  // by endpoint address
    std::map<std::uint8_t, int> protocols;             // by interface number, as last set
    bool plugged = true, stubborn = false, refuses_endpoints = false, refuses_protocol = false, broken = false, refuses_transfers = false, silent = false, refuses_detach = false;
    int deny_open = 0, deny_take = 0;                  // errno
    std::function<int(std::uint8_t place)> on_detach;  // errno, or 0 to go on; may change the device
    int descriptions_read = 0, detached = 0, given_back = 0, open_files = 0, initialised = 0;
    bool transfers_running_when_given_back = false;
    int next_transfer_status = 0;  // once, on the next queued report
};

class SimulatedPort : public Port {
public:
    explicit SimulatedPort(SimulatedDevice& d) : d_(d) { ++d_.open_files; }
    ~SimulatedPort() override { --d_.open_files; }
    std::optional<Identity> identity() override { if (!here()) return {}; return d_.identity; }
    std::vector<std::uint8_t> configuration() override { if (!here()) return {}; return d_.configuration; }
    std::vector<std::uint8_t> report_descriptor(const usb::HidInterface& i) override {
        if (!here()) return {};
        ++d_.descriptions_read;
        const auto at = d_.descriptions.find(i.number);
        if (at == d_.descriptions.end()) { error = EIO; return {}; }
        return at->second;
    }
    std::optional<bool> system_driver(const usb::HidInterface& i) override {
        if (d_.silent) { error = ENOTTY; return {}; }
        const auto at = d_.drivers.find(i.index);
        return d_.plugged && at != d_.drivers.end() && at->second;
    }
    bool detach(const usb::HidInterface& i) override {
        if (!here()) return false;
        if (d_.refuses_detach) { error = EPERM; return false; }
        if (d_.on_detach) if (const int e = d_.on_detach(i.index)) { error = e; return false; }
        ++d_.detached;
        if (!d_.stubborn) if (const auto at = d_.drivers.find(i.index); at != d_.drivers.end()) at->second = false;
        return true;
    }
    bool set_protocol(const usb::HidInterface& i, bool report) override {
        if (!here()) return false;
        if (d_.refuses_protocol) { error = EIO; return false; }
        d_.protocols[i.number] = report;
        return true;
    }
    bool give_back() override {
        if (!here()) return false;
        d_.transfers_running_when_given_back |= d_.initialised > 0;
        ++d_.given_back;
        for (auto& [place, attached] : d_.drivers) attached = true;
        return true;
    }
    int call(unsigned long request, void* argument) override {
        const int e = kernel(request, argument);
        if (!e) return 0;
        errno = error = e;
        return -1;
    }
private:
    struct Endpoint { std::uint8_t address = 0; bool pending = false; };
    bool here() { if (!d_.plugged) error = ENXIO; return d_.plugged; }
    int kernel(unsigned long request, void* argument) {
        if (request == USB_FS_UNINIT) { --d_.initialised; return 0; }
        if (!d_.plugged) return ENXIO;
        switch (request) {
            case USB_FS_INIT:
                if (d_.refuses_transfers) return EPERM;
                user_ = static_cast<usb_fs_init*>(argument)->pEndpoints; ++d_.initialised; return 0;
            case USB_FS_OPEN: {
                auto& a = *static_cast<usb_fs_open*>(argument);
                if (d_.refuses_endpoints) return EINVAL;
                endpoints_[a.ep_index] = {a.ep_no, false};
                a.max_packet_length = 64;
                return 0;
            }
            case USB_FS_CLOSE: return 0;
            case USB_FS_START: endpoints_[static_cast<usb_fs_start*>(argument)->ep_index].pending = true; return 0;
            case USB_FS_STOP: endpoints_[static_cast<usb_fs_stop*>(argument)->ep_index].pending = false; return 0;
            case USB_FS_COMPLETE:
                if (d_.broken) return EIO;
                for (auto& [i, e] : endpoints_) {
                    auto& waiting = d_.waiting[e.address];
                    if (!e.pending || waiting.empty()) continue;
                    const auto report = std::move(waiting.front());
                    waiting.pop_front();
                    const auto length = std::min<std::size_t>(report.size(), user_[i].pLength[0]);
                    std::memcpy(user_[i].ppBuffer[0], report.data(), length);
                    user_[i].pLength[0] = static_cast<std::uint32_t>(length);
                    user_[i].aFrames = 1;
                    user_[i].status = std::exchange(d_.next_transfer_status, 0);
                    e.pending = false;
                    static_cast<usb_fs_complete*>(argument)->ep_index = i;
                    return 0;
                }
                return EBUSY;
            default: return ENOTTY;
        }
    }
    SimulatedDevice& d_;
    usb_fs_endpoint* user_ = nullptr;
    std::map<std::uint8_t, Endpoint> endpoints_;
};

class SimulatedBus : public Bus {
public:
    std::map<std::string, SimulatedDevice> devices;
    const SimulatedDevice* replace_on_take = nullptr;  // somebody was quick with the plug
    std::vector<std::string> paths() override {
        std::vector<std::string> out;
        for (const auto& [path, d] : devices) if (d.plugged) out.push_back(path);
        return out;
    }
    std::unique_ptr<Port> open(const std::string& path, bool take) override {
        const auto at = devices.find(path);
        if (at == devices.end() || !at->second.plugged) error = ENOENT;
        else if (at->second.deny_open) error = at->second.deny_open;
        else if (take && at->second.deny_take) error = at->second.deny_take;
        else {
            if (take && replace_on_take) at->second = *std::exchange(replace_on_take, nullptr);
            return std::make_unique<SimulatedPort>(at->second);
        }
        return nullptr;
    }
};

// The descriptors in a file of fixtures/usb.
SimulatedDevice device_from_fixture(const std::string& path, Port::Identity identity);
// An ordinary keyboard: boot format, six keys, one interface at endpoint 0x81.
SimulatedDevice simulated_keyboard();
}  // namespace kbm::diag
