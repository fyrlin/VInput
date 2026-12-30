// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test.hpp"
#include "../apps/desktop/page_keys.hpp"
#include "kbm/input.hpp"

using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Page {
    Input input;
    PageKeys keys;
    Time t{1s};
    bool pending = false;
    bool sdl(Key key, bool down, bool bindings = true) {
        return keys.allow(key, down, bindings, pending, input.snapshot(++t).capture);
    }
    void start() {
        CHECK(input.start_capture(++t));
        pending = true;
    }
    void finish(Key key) {
        const auto c = input.snapshot(++t).capture;
        CHECK(c.end == CaptureEnd::Captured && c.key == key);
        keys.observe(c);
        pending = false;
    }
};
constexpr Key shortcuts[]{Key::Tab, Key::Enter, Key::Up, Key::Down, Key::Left, Key::Right, Key::Delete,
                          Key::Q, Key::F1, Key::F2, Key::F3, Key::F4, Key::F5, Key::F6, Key::F7, Key::F8, Key::F9, Key::F10};
}  // namespace

TEST(page_keys_reader_before_sdl_cannot_operate_the_page) {
    for (auto k : shortcuts) for (bool drawn : {false, true}) {
        Page p;
        p.start();
        p.input.key(k, true, ++p.t);
        if (drawn) p.finish(k);  // the app may have polled the result before SDL delivers the down
        p.t += 2s;
        CHECK(!p.sdl(k, true));
        if (!drawn) p.finish(k);
        p.t += 2s;
        p.input.key(k, false, ++p.t);
        CHECK(!p.sdl(k, false));
        CHECK(p.sdl(k, true));
        CHECK(p.sdl(k, false) == (k == Key::Enter));
    }
}

TEST(page_keys_sdl_before_reader_does_not_consume_a_second_press) {
    for (auto k : shortcuts) {
        Page p;
        p.start();
        CHECK(!p.sdl(k, true));
        CHECK(!p.sdl(k, false));
        p.input.key(k, true, ++p.t);
        p.input.key(k, false, ++p.t);
        p.finish(k);
        CHECK(p.sdl(k, true));
    }
}

TEST(page_keys_wayland_feeds_the_same_key_to_capture_then_ignores_its_release) {
    for (auto k : shortcuts) {
        Page p;
        p.start();
        CHECK(!p.sdl(k, true));
        p.input.key(k, true, ++p.t);
        p.finish(k);
        CHECK(p.sdl(Key::A, true));  // unrelated keys work immediately
        p.t += 2s;
        CHECK(!p.sdl(k, false));
        p.input.key(k, false, ++p.t);
        CHECK(p.sdl(k, true));
    }
}

TEST(page_keys_only_an_enter_pressed_on_bindings_can_start_a_capture) {
    Page p;
    CHECK(!p.sdl(Key::Enter, false));
    CHECK(p.sdl(Key::Enter, true, false));
    CHECK(!p.sdl(Key::Enter, false));
    CHECK(p.sdl(Key::Enter, true));
    p.keys.focus_lost();
    CHECK(!p.sdl(Key::Enter, false));
    p.pending = true;
    CHECK(!p.sdl(Key::Enter, true));
    p.pending = false;
    CHECK(!p.sdl(Key::Enter, false));
    CHECK(p.sdl(Key::Enter, true));
    CHECK(p.sdl(Key::Enter, false));
}

TEST(page_keys_captured_ctrl_cannot_quit_even_after_capture_finishes) {
    for (auto ctrl : {Key::LCtrl, Key::RCtrl}) {
        Page p;
        p.start();
        p.input.key(ctrl, true, ++p.t);
        p.finish(ctrl);
        CHECK(!p.sdl(ctrl, true));
        p.t += 2s;
        CHECK(!p.sdl(Key::Q, true));
        CHECK(!p.sdl(Key::Q, false));
        p.input.key(ctrl, false, ++p.t);
        CHECK(!p.sdl(ctrl, false));
        CHECK(p.sdl(ctrl, true));
        CHECK(p.sdl(Key::Q, true));
    }
}

TEST(page_keys_cancellation_and_wheel_capture_leave_shortcuts_available) {
    Page p;
    p.start();
    p.input.key(Key::Escape, true, ++p.t);
    const auto cancelled = p.input.snapshot(++p.t).capture;
    CHECK(cancelled.end == CaptureEnd::Cancelled);
    p.keys.observe(cancelled);
    p.pending = false;
    CHECK(p.sdl(Key::Tab, true));
    p.start();
    p.input.wheel(1, ++p.t);
    p.finish(Key::WheelUp);
    CHECK(p.sdl(Key::F10, true));
}
