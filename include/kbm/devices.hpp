// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Merges several keyboards and mice into one Input. Unplugging one device releases
// only the keys that no other device still holds, and ends what that device had started.
#include "kbm/input.hpp"
#include <map>

namespace kbm {

// Used by one adapter thread; Input itself is thread-safe.
class DeviceHub {
public:
    using Id = int;
    explicit DeviceHub(Input& input) : input_(input) {}

    // `down`: keys already held. They need a fresh press to act.
    void connect(Id id, const KeySet& down = {});
    void disconnect(Id id, Time t);
    // Events of devices that are not connected are ignored.
    void key(Id id, Key key, bool down, Time t);
    // Replaces a device's whole key state after its events were lost.
    void sync(Id id, const KeySet& down, Time t);
    void mouse(Id id, MouseCounts delta, Time t);
    void wheel(Id id, double notches, Time t);

    void focus_gained(Time t);
    void focus_lost(Time t);  // forgets every device

    [[nodiscard]] KeySet held() const;
    [[nodiscard]] std::size_t size() const { return devices_.size(); }
private:
    // Input tells 14 devices apart, besides its default ones. A device gets a place when it
    // first does something, because one keyboard may show up as several, most of them silent.
    // While all are taken, further devices are ignored.
    struct Device { std::optional<DeviceSlot> slot{}; KeySet down; };
    std::optional<DeviceSlot> slot(Device& device);
    Input& input_;
    std::map<Id, Device> devices_;
};

}  // namespace kbm
