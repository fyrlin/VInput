// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/devices.hpp"
#include <algorithm>
#include <vector>

namespace kbm {
KeySet DeviceHub::held() const {
    KeySet out;
    for (const auto& [id, device] : devices_) out |= device.down;
    return out;
}
void DeviceHub::connect(Id id, const KeySet& down) { devices_[id].down = down; }
std::optional<DeviceSlot> DeviceHub::slot(Device& device) {
    for (DeviceSlot s = 0; !device.slot && s < keyboard_slot; ++s)
        if (std::none_of(devices_.begin(), devices_.end(), [&](const auto& d) { return d.second.slot == s; })) device.slot = s;
    return device.slot;
}
void DeviceHub::key(Id id, Key key, bool down, Time t) {
    const auto device = devices_.find(id);
    if (device == devices_.end() || index(key) >= key_count || device->second.down[index(key)] == down) return;
    device->second.down[index(key)] = down;
    if (const auto from = slot(device->second)) input_.key(key, down, t, *from);
}
void DeviceHub::sync(Id id, const KeySet& down, Time t) {
    if (!devices_.contains(id)) return;
    for (std::size_t k = 0; k < key_count; ++k) key(id, static_cast<Key>(k), down[k], t);
}
void DeviceHub::disconnect(Id id, Time t) {
    const auto device = devices_.find(id);
    if (device == devices_.end()) return;
    const auto from = device->second.slot;
    devices_.erase(device);
    if (from) input_.device_disconnected(*from, t);
}
void DeviceHub::mouse(Id id, MouseCounts delta, Time t) {
    const auto device = devices_.find(id);
    if (device == devices_.end()) return;
    if (const auto from = slot(device->second)) input_.mouse(delta, t, *from);
}
void DeviceHub::wheel(Id id, double notches, Time t) {
    const auto device = devices_.find(id);
    if (device == devices_.end()) return;
    if (const auto from = slot(device->second)) input_.wheel(notches, t, *from);
}
void DeviceHub::focus_gained(Time t) {
    std::vector<Input::Holding> down;
    for (auto& [id, device] : devices_)
        if (device.down.any())
            if (const auto from = slot(device)) down.push_back({*from, device.down});
    input_.focus_gained(t, down);
}
void DeviceHub::focus_lost(Time t) {
    devices_.clear();
    input_.focus_lost(t);
}
}  // namespace kbm
