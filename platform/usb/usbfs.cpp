// Copyright (C) 2026 coru182, PS5 Control Hub
// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// See usbfs.hpp for the origin and the changes.
#include "usbfs.hpp"
#include <algorithm>
#include <cerrno>
#include <utility>

namespace kbm::usb {
namespace {
// usb_error_t in FreeBSD's dev/usb/usbdi.h
constexpr int cancelled = 5, stalled = 22;
constexpr int max_refused = 50;  // starts, or questions for finished transfers, in a row
}  // namespace

UsbFs::UsbFs(Ioctl call, OnReport on_report, OnLost on_lost)
    : call_(std::move(call)), on_report_(std::move(on_report)), on_lost_(std::move(on_lost)) {
    usb_fs_init init{};
    init.pEndpoints = kernel_.data();
    init.ep_index_max = max_endpoints;
    ready_ = call_(USB_FS_INIT, &init) == 0;
    if (!ready_) counters_.last_error = errno;
}
UsbFs::~UsbFs() {
    if (!ready_) return;
    for (int i = 0; i < used_; ++i)
        if (endpoints_[static_cast<std::size_t>(i)].pending) {
            usb_fs_stop stop{};
            stop.ep_index = static_cast<std::uint8_t>(i);
            call_(USB_FS_STOP, &stop);
        }
    take(false);  // what the stops have cancelled
    for (int i = 0; i < used_; ++i) {
        usb_fs_close close{};
        close.ep_index = static_cast<std::uint8_t>(i);
        call_(USB_FS_CLOSE, &close);
    }
    usb_fs_uninit uninit{};
    call_(USB_FS_UNINIT, &uninit);
}
int UsbFs::open(std::uint8_t address, std::size_t report) {
    if (!ready_ || used_ == max_endpoints || !(address & 0x80) || !report || report > max_report) return -1;
    usb_fs_open open{};
    open.ep_index = static_cast<std::uint8_t>(used_);
    open.ep_no = address;
    open.max_bufsize = max_report;
    open.max_frames = 1;
    if (call_(USB_FS_OPEN, &open) != 0) { counters_.last_error = errno; return -1; }
    auto& e = endpoints_[static_cast<std::size_t>(used_)];
    e.buffers[0] = e.buffer.data();
    e.open = true;
    // Whole packets, and no more than the longest report needs: with a longer request the
    // controller waits for further packets and glues several reports together.
    const std::uint32_t packet = open.max_packet_length ? open.max_packet_length : 8u;
    const auto wanted = (static_cast<std::uint32_t>(report) + packet - 1) / packet * packet;
    e.request = std::min({wanted, max_report, open.max_bufsize ? open.max_bufsize : max_report});
    return used_++;
}
bool UsbFs::start(int index) {
    auto& e = endpoints_[static_cast<std::size_t>(index)];
    auto& k = kernel_[static_cast<std::size_t>(index)];
    e.lengths[0] = e.request;
    k.ppBuffer = e.buffers;
    k.pLength = e.lengths;
    k.nFrames = 1;
    k.aFrames = 0;
    k.status = 0;
    k.timeout = USB_FS_TIMEOUT_NONE;  // an idle device simply has nothing to say
    k.flags = USB_FS_FLAG_SINGLE_SHORT_OK | USB_FS_FLAG_MULTI_SHORT_OK;
    if (e.clear_stall) k.flags |= USB_FS_FLAG_CLEAR_STALL;
    usb_fs_start start{};
    start.ep_index = static_cast<std::uint8_t>(index);
    if (call_(USB_FS_START, &start) == 0) {
        e.pending = true;
        e.clear_stall = false;
        e.refused = 0;
        return true;
    }
    const int error = errno;
    // Still running. It will arrive through the queue; stopping it would lose a report.
    if (error == EBUSY) return e.pending = true;
    ++counters_.not_started;
    counters_.last_error = error;
    return error != ENXIO && error != ENODEV && ++e.refused < max_refused;
}
void UsbFs::finished(int index, bool deliver) {
    auto& e = endpoints_[static_cast<std::size_t>(index)];
    const auto& k = kernel_[static_cast<std::size_t>(index)];
    e.pending = false;
    if (k.status == 0) {
        const auto length = k.aFrames ? std::min(e.lengths[0], e.request) : 0u;
        if (!length) { ++counters_.empty; return; }
        ++counters_.reports;
        if (deliver) on_report_(index, {e.buffer.data(), length});
        return;
    }
    if (k.status == cancelled && !deliver) return;
    if (k.status == stalled) { ++counters_.stalled; e.clear_stall = true; }
    else { ++counters_.failed; counters_.last_error = k.status; }
    if (deliver) on_lost_(index);
}
bool UsbFs::take(bool deliver) {
    for (int i = 0; i < 256; ++i) {  // a broken device must not hold this thread
        usb_fs_complete done{};
        if (call_(USB_FS_COMPLETE, &done) != 0) {
            const int error = errno;
            if (error == EINTR) continue;
            if (error == EBUSY) { unanswered_ = 0; return true; }  // nothing left
            counters_.last_error = error;
            if (error == ENXIO || error == ENODEV || error == ENOTTY) return false;
            return ++unanswered_ < max_refused;
        }
        unanswered_ = 0;
        if (done.ep_index >= used_) { ++counters_.bad_index; continue; }
        finished(done.ep_index, deliver);
    }
    return true;
}
bool UsbFs::service() {
    if (!ready_ || !take(true)) return false;
    for (int i = 0; i < used_; ++i)
        if (!endpoints_[static_cast<std::size_t>(i)].pending && !start(i)) return false;
    return true;
}
}  // namespace kbm::usb
