// Copyright (C) 2026 coru182, PS5 Control Hub
// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ugen.hpp"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <set>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>
#ifndef USB_SHORT_XFER_OK
#define USB_SHORT_XFER_OK 0x0004  // from usbdi.h, which is for the kernel
#endif

namespace kbm::diag {
namespace {
class UgenPort : public Port {
public:
    explicit UgenPort(int fd) : fd_(fd) {}
    ~UgenPort() override { ::close(fd_); }
    int call(unsigned long request, void* argument) override {
        const int result = ::ioctl(fd_, request, argument);
        if (result != 0) error = errno;
        return result;
    }
    std::optional<Identity> identity() override {
        usb_device_descriptor d{};
        if (call(USB_GET_DEVICE_DESC, &d) != 0) return {};
        return Identity{static_cast<std::uint16_t>(UGETW(d.idVendor)), static_cast<std::uint16_t>(UGETW(d.idProduct))};
    }
    std::vector<std::uint8_t> configuration() override {
        std::vector<std::uint8_t> data(4096);
        usb_gen_descriptor d{};
        d.ugd_data = data.data();
        d.ugd_config_index = USB_UNCONFIG_INDEX;  // the active one; 0 would be the first
        d.ugd_maxlen = static_cast<std::uint16_t>(data.size());
        if (call(USB_GET_FULL_DESC, &d) != 0) return {};
        data.resize(d.ugd_actlen <= data.size() ? d.ugd_actlen : 0);
        return data;
    }
    std::vector<std::uint8_t> report_descriptor(const usb::HidInterface& i) override {
        std::vector<std::uint8_t> data(i.report_descriptor);
        int actual = 0;
        if (!request(UT_READ_INTERFACE, UR_GET_DESCRIPTOR, 0x2200, i.number, data, &actual)) return {};
        if (actual < 0 || static_cast<std::size_t>(actual) != data.size()) { error = EIO; return {}; }
        return data;
    }
    std::optional<bool> system_driver(const usb::HidInterface& i) override {
        int index = i.index;
        if (::ioctl(fd_, USB_IFACE_DRIVER_ACTIVE, &index) == 0) return true;
        if (errno == ENXIO) return false;
        error = errno;
        return {};
    }
    bool detach(const usb::HidInterface& i) override {
        int index = i.index;
        return call(USB_IFACE_DRIVER_DETACH, &index) == 0;
    }
    bool set_protocol(const usb::HidInterface& i, bool report) override {
        std::vector<std::uint8_t> none;
        return request(UT_WRITE_CLASS_INTERFACE, 0x0b, report ? 1 : 0, i.number, none, nullptr);
    }
    bool give_back() override {
        int unused = 0;
        return call(USB_DEVICEENUMERATE, &unused) == 0;
    }
private:
    bool request(std::uint8_t type, std::uint8_t what, unsigned value, unsigned index, std::vector<std::uint8_t>& data, int* actual) {
        usb_ctl_request r{};
        r.ucr_data = data.empty() ? nullptr : data.data();
        r.ucr_flags = USB_SHORT_XFER_OK;
        r.ucr_request.bmRequestType = type;
        r.ucr_request.bRequest = what;
        USETW(r.ucr_request.wValue, value);
        USETW(r.ucr_request.wIndex, index);
        USETW(r.ucr_request.wLength, data.size());
        if (call(USB_DO_REQUEST, &r) != 0) return false;
        if (actual) *actual = r.ucr_actlen;
        return true;
    }
    int fd_;
};
}  // namespace

std::vector<std::string> UgenBus::paths() {
    error = 0;
    std::set<std::pair<unsigned, unsigned>> found;
    if (DIR* dir = ::opendir("/dev")) {
        while (const dirent* e = ::readdir(dir)) {
            unsigned bus = 0, device = 0;
            int end = 0;
            if (std::sscanf(e->d_name, "ugen%u.%u%n", &bus, &device, &end) == 2 && !e->d_name[end]) found.insert({bus, device});
        }
        ::closedir(dir);
    } else error = errno;
    // In case the directory cannot be listed.
    for (unsigned bus = 0; bus < 4; ++bus)
        for (unsigned device = 2; device < 32; ++device) {
            struct stat s{};
            if (::stat(("/dev/ugen" + std::to_string(bus) + "." + std::to_string(device)).c_str(), &s) == 0) found.insert({bus, device});
        }
    std::vector<std::string> out;
    for (const auto& [bus, device] : found)
        if (device > 1) out.push_back("/dev/ugen" + std::to_string(bus) + "." + std::to_string(device));  // 1: the console's own hub
    return out;
}
std::unique_ptr<Port> UgenBus::open(const std::string& path, bool take) {
    const auto file = [&](int mode) -> std::unique_ptr<UgenPort> {
        const int fd = ::open(path.c_str(), mode | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) { error = errno; return nullptr; }
        return std::make_unique<UgenPort>(fd);
    };
    if (take) return file(O_RDWR);
    auto port = file(O_RDONLY);
    if (!port) return nullptr;
    // Reading a report description is a control request, and FreeBSD allows those only on a file
    // that is open for writing. Nothing is written to the device.
    if (const auto who = port->identity(); who && who->vendor != sony)
        if (auto better = file(O_RDWR)) return better;
    return port;  // what it cannot read is reported
}
}  // namespace kbm::diag
