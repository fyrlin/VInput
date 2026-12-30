// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "kbm/snapshot.hpp"

namespace kbm {

// SDL operates the pages. Either SDL or a separate reader delivers keys to Input.
class PageKeys {
public:
    void observe(const Capture& capture) {
        if (capture.started != number_) {
            number_ = capture.started;
            seen_.reset();
        }
        if (capture.captured == total_) return;
        total_ = capture.captured;
        const auto key = capture.key;
        // The reader can finish before SDL even sees the down. If SDL already
        // saw the whole press, leave the next press of that key alone.
        if (key != Key::Count && !is_mouse_button(key) && !is_wheel(key) && !seen_[index(key)]) taken_.set(index(key));
    }

    bool allow(Key key, bool down, bool bindings, bool pending, const Capture& capture) {
        observe(capture);
        if (index(key) >= key_count) return false;
        const auto i = index(key);
        const bool busy = pending || capture.waiting;
        if (!down) {
            taken_.reset(i);
            if (key != Key::Enter) return false;
            const bool start = enter_ && bindings && !busy;
            enter_ = false;
            return start;
        }
        if (capture.waiting) seen_.set(i);
        if (busy) taken_.set(i);
        if (key == Key::Enter) enter_ = bindings && !taken_[i];
        // A Ctrl claimed by capture must not turn a later Q into Quit.
        if (key == Key::Q && (taken_[index(Key::LCtrl)] || taken_[index(Key::RCtrl)])) return false;
        return !taken_[i];
    }

    void focus_lost() {
        taken_.reset();
        seen_.reset();
        enter_ = false;
    }

private:
    KeySet taken_, seen_;
    std::uint32_t number_ = 0, total_ = 0;
    bool enter_ = false;
};

}  // namespace kbm
