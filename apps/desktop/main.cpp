// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop test application: real keyboard and mouse -> input core -> diagnostics.
// Plain on purpose; the real interface is designed elsewhere.
//
// Input is read only while this window is focused and has captured the pointer.
#include "demo_game.hpp"
#include "page_keys.hpp"
#include "evdev_reader.hpp"
#include "server.hpp"
#include "kbm/calibration.hpp"
#include "kbm/hid.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <numbers>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
Time now() { return std::chrono::duration_cast<Time>(std::chrono::steady_clock::now().time_since_epoch()); }
std::string str(std::string_view v) { return std::string(v); }

std::string default_config_path() {
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg == '/') return std::string(xdg) + "/kbm-workbench/kbm.cfg";
    if (const char* home = std::getenv("HOME"); home && *home) return std::string(home) + "/.config/kbm-workbench/kbm.cfg";
    return "kbm.cfg";
}

enum class Page { Monitor, Aim, Calibrate, Bindings, Latency, Count };
constexpr std::array page_names{"F1 Monitor", "F2 Aim", "F3 Calibrate", "F4 Bindings", "F5 Latency"};

struct Color { Uint8 r, g, b; };
constexpr Color text_color{226, 232, 238}, dim{130, 146, 158}, accent{122, 219, 207}, warn{255, 184, 108};
constexpr float width = 1120, height = 720, glyph = 16, line = 24;

class App {
public:
    App(Config config, std::string path, bool use_evdev) : input_(std::move(config)), path_(std::move(path)), reader_state_(input_.snapshot(now())) {
        input_.focus_lost(now());  // until the pointer is captured
        if (use_evdev) evdev_ = std::make_unique<evdev::Reader>(input_);
    }
    void start_live(std::uint16_t port) {
        const auto folder = std::filesystem::path(path_).parent_path();
        std::error_code ec;
        if (!folder.empty()) std::filesystem::create_directories(folder, ec);
        if (ec) { std::cerr << "Live settings directory: " << ec.message() << '\n'; return; }
        live::Options options;
        options.port = port;
        options.config_path = path_;
        options.root = KBM_SOURCE_DIR;
        options.now = now;
        if (evdev_) options.devices = [this] {
            live::Devices sample;
            const auto diagnostics = evdev_->diagnostics();
            sample.report_hz = diagnostics.report_hz;
            for (const auto& d : diagnostics.devices) sample.devices.push_back({d.name, d.keyboard, d.mouse});
            return sample;
        };
        server_ = std::make_unique<live::Server>(input_, std::move(options));
        if (server_->url().empty()) std::cerr << "Live settings unavailable: " << server_->error() << '\n';
        else std::cout << "Live settings: " << server_->url() << std::endl;
    }
    ~App() {
        server_.reset();
        evdev_.reset();
        if (renderer_) SDL_DestroyRenderer(renderer_);
        if (window_) SDL_DestroyWindow(window_);
        SDL_Quit();
    }
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    bool open() {
        SDL_SetAppMetadata("KBM input test", KBM_VERSION, "kbm-workbench");
        if (!SDL_Init(SDL_INIT_VIDEO)) return false;
        if (!SDL_CreateWindowAndRenderer("KBM input test", static_cast<int>(width), static_cast<int>(height),
                                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window_, &renderer_)) return false;
        SDL_SetRenderLogicalPresentation(renderer_, static_cast<int>(width), static_cast<int>(height), SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetRenderVSync(renderer_, 1);
        input_.set_viewport(width, height, now());
        return true;
    }

    void run() {
        while (!quit_) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) handle(e);
            step();
            draw();
            SDL_RenderPresent(renderer_);
            const auto presented = now();
            if (oldest_) { frame_latency_.add(presented - *oldest_); oldest_.reset(); }
            if (last_present_) frame_time_.add(presented - *last_present_);
            last_present_ = presented;
        }
        capture(false);
    }

    // Checks the real desktop without needing anyone at the keyboard.
    int self_check() {
        const auto deadline = now() + 3s;
        while (!focused_ && now() < deadline) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) handle(e);
            step(); draw(); SDL_RenderPresent(renderer_);
        }
        std::printf("video driver: %s, renderer: %s\nwindow focused: %s\n", SDL_GetCurrentVideoDriver(),
                    SDL_GetRendererName(renderer_), focused_ ? "yes" : "no");
        if (!focused_) return 1;
        capture(true);
        const auto until = now() + 500ms;
        while (now() < until) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) handle(e);
            step(); draw(); SDL_RenderPresent(renderer_);
        }
        const bool locked = SDL_GetWindowRelativeMouseMode(window_), active = input_.snapshot(now()).focused;
        std::printf("pointer capture: %s\ncore receiving input: %s\n", locked ? "yes" : "no", active ? "yes" : "no");
        if (evdev_) {
            const auto d = evdev_->diagnostics();
            for (const auto& device : d.devices)
                std::printf("evdev: %s (%s%s)\n", device.name.c_str(), device.keyboard ? "keyboard " : "", device.mouse ? "mouse" : "");
        }
        capture(false);
        std::this_thread::sleep_for(50ms);
        const bool closed = !evdev_ || evdev_->diagnostics().devices.empty();
        std::printf("devices closed after release: %s\n", closed ? "yes" : "no");
        return locked && active && closed && !SDL_GetWindowRelativeMouseMode(window_) ? 0 : 1;
    }

    // Draws one page from scripted input, for checking the layout without a display.
    bool screenshot(const std::string& file, int page) {
        const bool layers = page == static_cast<int>(Page::Count);
        page_ = layers ? Page::Monitor : static_cast<Page>(page);
        input_.focus_gained(now());
        if (layers) {
            input_.set_context(Context::Vehicle, now());
            for (const auto key : {Key::Q, Key::LAlt}) { input_.key(key, true, now()); input_.key(key, false, now()); }
            input_.mouse({0, 200}, now());
        }
        input_.key(Key::W, true, now());
        input_.mouse({400, -60}, now());
        step();
        input_.key(Key::E, true, now() - 300ms);
        step();
        if (page_ == Page::Bindings) finish_rebind(Key::R);
        if (page_ == Page::Calibrate) dpi_ = 1600;
        draw();
        SDL_Surface* surface = SDL_RenderReadPixels(renderer_, nullptr);
        const bool ok = surface && SDL_SaveBMP(surface, file.c_str());
        SDL_DestroySurface(surface);
        return ok;
    }

private:
    // ---- Input ----------------------------------------------------------------

    void capture(bool on) {
        if (on == captured_) return;
        // No pointer capture, no input: devices must never be read without both of these.
        if (on && (!focused_ || !SDL_SetWindowRelativeMouseMode(window_, true))) {
            SDL_SetWindowRelativeMouseMode(window_, false);
            message_ = "The pointer could not be captured, so no input is read.";
            return;
        }
        if (!on) SDL_SetWindowRelativeMouseMode(window_, false);
        captured_ = on;
        wheel_fraction_reset();
        if (on && evdev_) evdev_->set_active(true);
        else if (on) input_.focus_gained(now(), sdl_held());
        else {
            input_.focus_lost(now());  // at once; the reader thread follows
            if (evdev_) evdev_->set_active(false);
        }
    }
    void wheel_fraction_reset() { fraction_x_ = fraction_y_ = 0; }

    static KeySet sdl_held() {
        KeySet out;
        int count = 0;
        const bool* state = SDL_GetKeyboardState(&count);
        for (int i = 0; i < count; ++i)
            if (state[i]) if (const auto key = key_from_hid_usage(static_cast<unsigned>(i))) out.set(index(*key));
        return out;
    }
    static std::optional<Key> sdl_button(Uint8 button) {
        switch (button) {
            case SDL_BUTTON_LEFT: return Key::MouseLeft;
            case SDL_BUTTON_MIDDLE: return Key::MouseMiddle;
            case SDL_BUTTON_RIGHT: return Key::MouseRight;
            case SDL_BUTTON_X1: return Key::Mouse4;
            case SDL_BUTTON_X2: return Key::Mouse5;
            default: return std::nullopt;
        }
    }
    // SDL counts from its own start; the core uses steady_clock.
    static Time event_time(const SDL_Event& e) {
        const auto age = SDL_GetTicksNS() - std::min(SDL_GetTicksNS(), e.common.timestamp);
        return now() - Time(static_cast<std::int64_t>(age / 1000));
    }

    void handle(const SDL_Event& e) {
        switch (e.type) {
            case SDL_EVENT_QUIT: quit_ = true; return;
            case SDL_EVENT_WINDOW_FOCUS_GAINED: focused_ = true; return;
            case SDL_EVENT_WINDOW_FOCUS_LOST: focused_ = false; capture(false); return;
            case SDL_EVENT_KEY_DOWN: if (!e.key.repeat) app_key(e.key.scancode, e.key.mod, true); break;
            case SDL_EVENT_KEY_UP: app_key(e.key.scancode, e.key.mod, false); break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (!captured_) { capture(true); return; }  // the capturing click is not input
                break;
            default: break;
        }
        if (captured_ && !evdev_) feed_from_sdl(e);
    }

    // The Wayland path: SDL uses wl_keyboard and the relative-pointer protocol.
    void feed_from_sdl(const SDL_Event& e) {
        const auto t = event_time(e);
        const auto seen = [&] {
            wayland_latency_.add(now() - t);
            if (!oldest_) oldest_ = t;
        };
        switch (e.type) {
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                if (e.key.repeat) return;
                if (const auto key = key_from_hid_usage(e.key.scancode)) { input_.key(*key, e.key.down, t); seen(); }
                return;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (const auto key = sdl_button(e.button.button)) { input_.key(*key, e.button.down, t); seen(); }
                return;
            case SDL_EVENT_MOUSE_MOTION: {
                // The compositor may send fractions; carry them so none are lost.
                fraction_x_ += static_cast<double>(e.motion.xrel);
                fraction_y_ += static_cast<double>(e.motion.yrel);
                const auto x = std::trunc(fraction_x_), y = std::trunc(fraction_y_);
                fraction_x_ -= x;
                fraction_y_ -= y;
                input_.mouse({static_cast<std::int64_t>(x), static_cast<std::int64_t>(y)}, t);
                wayland_rate_.add(t);
                seen();
                return;
            }
            case SDL_EVENT_MOUSE_WHEEL: {
                const double notches = static_cast<double>(e.wheel.y);
                input_.wheel(e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -notches : notches, t);
                seen();
                return;
            }
            case SDL_EVENT_KEYBOARD_REMOVED: if (!SDL_HasKeyboard()) input_.keyboard_disconnected(t); return;
            case SDL_EVENT_MOUSE_REMOVED: if (!SDL_HasMouse()) input_.mouse_disconnected(t); return;
            default: return;
        }
    }

    // ---- Application controls ---------------------------------------------------

    void app_key(SDL_Scancode code, SDL_Keymod mod, bool down) {
        const auto t = now();
        const auto s = input_.snapshot(t);
        const auto key = key_from_hid_usage(code);
        if (!key || !focused_) return;
        if (!page_keys_.allow(*key, down, page_ == Page::Bindings, want_capture_ || capturing_, s.capture)) return;
        if (down) {
            if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F5) { page_ = static_cast<Page>(code - SDL_SCANCODE_F1); return; }
            switch (code) {
                case SDL_SCANCODE_Q: if (mod & SDL_KMOD_CTRL) quit_ = true; break;
                case SDL_SCANCODE_F6: game_.cycle_context(input_, s.context, t); return;
                case SDL_SCANCODE_F8: save(); return;
                case SDL_SCANCODE_F9: next_layout(); return;
                case SDL_SCANCODE_F10: capture(!captured_); return;
                default: break;
            }
        }
        if (page_ == Page::Aim && down) aim_key(code);
        if (page_ == Page::Calibrate) calibrate_key(code, down, s);
        if (page_ == Page::Bindings) bindings_key(code, down);
        if (page_ == Page::Latency && down && code == SDL_SCANCODE_R) {
            if (evdev_) evdev_->reset_diagnostics();
            wayland_latency_.reset(); wayland_rate_.reset(); frame_latency_.reset(); frame_time_.reset();
        }
    }
    void apply(Config c, const std::string& done) {
        const auto issues = input_.set_config(std::move(c), now());
        message_ = done;
        const auto numpad = std::count_if(issues.begin(), issues.end(), [](const Issue& i) { return i.code == IssueCode::NeedsNumpad; });
        if (numpad) message_ += " " + std::to_string(numpad) + " of your keys need a number pad.";
        for (const auto& i : issues) if (i.severity == Severity::Error) message_ = "Not applied: " + i.message;
    }
    void save() {
        std::error_code ignored;
        const auto folder = std::filesystem::path(path_).parent_path();
        if (!folder.empty()) std::filesystem::create_directories(folder, ignored);
        message_ = "Saved to " + path_;
        for (const auto& i : save_config_file(input_.config(), path_))
            if (i.severity == Severity::Error) message_ = "Not saved: " + i.message;
    }
    void next_layout() {
        const auto c = input_.config();
        const auto next = static_cast<KeyboardLayout>((index(c.layout) + 1) % layout_count);
        apply(switch_layout(c, next), "Keyboard: " + str(layout_label(next)) + ". F8 saves.");
        const auto actions = listed();
        if (row_ < static_cast<int>(actions.size()))  // an action may have fewer keys now
            slot_ = std::min(slot_, input_.config().keys(edit_context_, actions[static_cast<std::size_t>(row_)]).size());
    }
    void aim_key(SDL_Scancode code) {
        auto c = input_.config();
        switch (code) {
            case SDL_SCANCODE_LEFTBRACKET: c.mouse.sensitivity /= 1.05; break;
            case SDL_SCANCODE_RIGHTBRACKET: c.mouse.sensitivity *= 1.05; break;
            case SDL_SCANCODE_MINUS: c.mouse.ads_sensitivity /= 1.05; break;
            case SDL_SCANCODE_EQUALS: c.mouse.ads_sensitivity *= 1.05; break;
            case SDL_SCANCODE_I: c.mouse.invert_y = !c.mouse.invert_y; break;
            case SDL_SCANCODE_BACKSPACE: yaw_ = pitch_ = 0; return;
            default: return;
        }
        apply(c, "Sensitivity changed. F8 saves.");
    }
    void calibrate_key(SDL_Scancode code, bool down, const Snapshot& s) {
        if (!down) return;
        switch (code) {
            case SDL_SCANCODE_LEFT: ruler_cm_ = std::max(2., ruler_cm_ - 1); return;
            case SDL_SCANCODE_RIGHT: ruler_cm_ = std::min(50., ruler_cm_ + 1); return;
            case SDL_SCANCODE_UP: turn_cm_ = std::min(200., turn_cm_ + 1); return;
            case SDL_SCANCODE_DOWN: turn_cm_ = std::max(5., turn_cm_ - 1); return;
            case SDL_SCANCODE_RETURN:
                if (!captured_) { message_ = "Click the window first to capture the mouse."; return; }
                if (!ruler_start_) { ruler_start_ = s.motion; message_ = "Measuring..."; return; }
                {
                    const MouseCounts moved{s.motion.x - ruler_start_->x, s.motion.y - ruler_start_->y};
                    ruler_start_.reset();
                    if (const auto dpi = measured_dpi(moved, ruler_cm_)) { dpi_ = *dpi; message_ = "Measured. Repeat to check it."; }
                    else message_ = "Too little movement to measure. Try again.";
                }
                return;
            case SDL_SCANCODE_SPACE: {
                if (dpi_ <= 0) { message_ = "Measure the mouse first."; return; }
                auto c = input_.config();
                const auto value = sensitivity_for_turn(c.mouse, dpi_, turn_cm_);
                if (!value) { message_ = "That distance needs a sensitivity outside the valid range."; return; }
                c.mouse.sensitivity = *value;
                apply(c, "Sensitivity applied. F8 saves.");
                return;
            }
            default: return;
        }
    }

    [[nodiscard]] std::vector<Action> listed() const {
        std::vector<Action> out;
        for (std::size_t a = 0; a < action_count; ++a)
            if (action_available(static_cast<Action>(a), edit_context_)) out.push_back(static_cast<Action>(a));
        return out;
    }
    void bindings_key(SDL_Scancode code, bool down) {
        const auto actions = listed();
        const auto count = static_cast<int>(actions.size());
        const auto action = actions.at(static_cast<std::size_t>(row_));
        const auto slots = input_.config().keys(edit_context_, action).size();
        if (!down) {
            // On release, so the Enter that starts a capture cannot be captured itself.
            if (code == SDL_SCANCODE_RETURN) {
                capture(true);
                if (captured_) {
                    want_capture_ = true;
                    message_ = "Press a key, button or wheel. Esc cancels.";
                    // The next Wayland event may be in this same SDL batch.
                    if (!evdev_) begin_rebind(now());
                }
            }
            return;
        }
        switch (code) {
            case SDL_SCANCODE_UP: row_ = (row_ + count - 1) % count; slot_ = 0; return;
            case SDL_SCANCODE_DOWN: row_ = (row_ + 1) % count; slot_ = 0; return;
            case SDL_SCANCODE_LEFT: slot_ = slot_ ? slot_ - 1 : 0; return;
            case SDL_SCANCODE_RIGHT: slot_ = std::min({slot_ + 1, slots, max_bindings_per_action - 1}); return;
            case SDL_SCANCODE_TAB:
                edit_context_ = Scope::at((index(edit_context_) + 1) % scope_count);
                row_ = 0; slot_ = 0;
                return;
            case SDL_SCANCODE_DELETE: finish_rebind(std::nullopt); return;
            default: return;
        }
    }
    void finish_rebind(std::optional<Key> key) {
        const auto action = listed().at(static_cast<std::size_t>(row_));
        auto result = rebind(input_.config(), edit_context_, action, slot_, key);
        if (!result.ok()) {
            for (const auto& i : result.issues) if (i.severity == Severity::Error) message_ = "Not changed: " + i.message;
            return;
        }
        std::string text = str(action_label(action)) + (key ? " is now " + str(key_name(*key)) : " changed");
        for (const auto& c : result.conflicts) {
            text += ". Warning: also used by";
            for (const auto a : c.actions) if (a != action) text += " " + str(action_label(a)) + ",";
            text.pop_back();
        }
        apply(std::move(result.config), text + ". F8 saves.");
        slot_ = std::min(slot_, input_.config().keys(edit_context_, action).size());
    }

    void begin_rebind(Time t) {
        want_capture_ = false;
        capturing_ = input_.start_capture(t);
        if (!capturing_) message_ = "Could not start key capture.";
    }
    void step() {
        const auto t = now();
        auto s = input_.snapshot(t);
        page_keys_.observe(s.capture);
        if (!focused_) page_keys_.focus_lost();
        if (want_capture_ && !captured_) want_capture_ = false;
        if (want_capture_ && s.focused) {  // the evdev thread needs a moment to open devices
            begin_rebind(t);
        } else if (capturing_ && (!s.capture.waiting || s.capture.started != capturing_)) {
            const bool ours = s.capture.started == capturing_;
            capturing_ = 0;
            if (ours && s.capture.end == CaptureEnd::Captured) finish_rebind(s.capture.key);
            else message_ = "Cancelled.";
        }
        frame_ = reader_state_.read(input_.snapshot(t));
        // Rebinding and calibrating should not walk the demo through menus.
        if (page_ == Page::Monitor || page_ == Page::Aim) game_.update(input_, frame_, t);
        ui_ = input_.ui_state(t);
        yaw_ += frame_.look.yaw;
        pitch_ = std::clamp(pitch_ + frame_.look.pitch, -std::numbers::pi / 2, std::numbers::pi / 2);
        for (std::size_t a = 0; a < action_count; ++a)
            if (frame_.presses[a]) recent_ = str(action_label(static_cast<Action>(a))) + " x" + std::to_string(frame_.presses[a]);
        if (evdev_)
            if (const auto oldest = evdev_->take_oldest_event()) oldest_ = oldest;
    }

    // ---- Drawing ----------------------------------------------------------------

    void color(Color c) const { SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255); }
    void text(float x, float y, Color c, const std::string& s) const {
        color(c);
        SDL_SetRenderScale(renderer_, 2, 2);
        SDL_RenderDebugText(renderer_, x / 2, y / 2, s.c_str());
        SDL_SetRenderScale(renderer_, 1, 1);
    }
    [[gnu::format(printf, 5, 6)]] void textf(float x, float y, Color c, const char* format, ...) const {
        char buffer[256];
        va_list args;
        va_start(args, format);
        std::vsnprintf(buffer, sizeof buffer, format, args);
        va_end(args);
        text(x, y, c, buffer);
    }
    void fill(float x, float y, float w, float h, Color c) const {
        color(c);
        const SDL_FRect r{x, y, w, h};
        SDL_RenderFillRect(renderer_, &r);
    }
    static std::string names(const std::vector<Binding>& keys) {
        std::string out;
        for (const auto& k : keys) out += (out.empty() ? "" : " / ") + binding_text(k);
        return out.empty() ? "unbound" : out;
    }

    static std::string path(const std::vector<PromptStep>& steps) {
        std::string out;
        for (const auto& s : steps) out += (out.empty() ? "" : ", ") + std::string(s.keep ? "keep " : "") + binding_text(s.binding);
        return out.empty() ? "no key" : out;
    }

    void draw() {
        color({16, 20, 25});
        SDL_RenderClear(renderer_);
        float x = 20;
        for (std::size_t i = 0; i < page_names.size(); ++i) {
            text(x, 16, i == index(page_) ? accent : dim, page_names[i]);
            x += (static_cast<float>(std::string_view(page_names[i]).size()) + 2) * glyph;
        }
        switch (page_) {
            case Page::Monitor: draw_monitor(); break;
            case Page::Aim: draw_aim(); break;
            case Page::Calibrate: draw_calibrate(); break;
            case Page::Bindings: draw_bindings(); break;
            case Page::Latency: draw_latency(); break;
            case Page::Count: break;
        }
        if (!message_.empty()) text(20, height - 72, warn, message_.substr(0, 67));
        text(20, height - 36, captured_ ? accent : warn,
             captured_ ? "Captured. F10 releases, F6 context, Ctrl+Q quits" : "Click to capture the mouse. F6 context, Ctrl+Q quits");
    }

    void draw_monitor() const {
        float y = 64;
        textf(20, y, text_color, "Context  %s", str(context_id(ui_.context)).c_str()); y += line;
        textf(20, y, text_color, "Device   %s", str(device_id(ui_.device)).c_str()); y += line;
        textf(20, y, text_color, "Backend  %s", evdev_ ? "evdev" : "Wayland via SDL"); y += line;
        textf(20, y, text_color, "Move %+.2f %+.2f  steer %+.0f  lean %+.0f", frame_.move.x, frame_.move.y, frame_.steer, frame_.lean); y += line;
        textf(20, y, text_color, "Flight thr %+.0f yaw %+.0f roll %+.0f pitch %+.0f", frame_.flight.throttle, frame_.flight.yaw,
              frame_.flight.roll, frame_.flight.pitch); y += line;
        const auto s = reader_state_snapshot();
        textf(20, y, text_color, "Counts %lld %lld  wheel %lld", static_cast<long long>(s.motion.x), static_cast<long long>(s.motion.y),
              static_cast<long long>(s.wheel)); y += line;
        std::string open;
        for (std::size_t l = 0; l < layer_count; ++l) if (ui_.layers[l]) open += str(scope_id(static_cast<Layer>(l))) + " ";
        textf(20, y, text_color, "Layers   %s", open.empty() ? "none" : open.c_str()); y += line;
        if (const auto& push = ui_.pressure; push.open || push.left < 1 || push.right < 1) {
            textf(20, y, push.open ? accent : dim, "Pressure %3.0f%% %3.0f%%  %s", push.left * 100, push.right * 100, push.open ? "mouse sets it" : ""); y += line;
        }
        textf(20, y, text_color, "Last press  %s", recent_.c_str()); y += line * 1.5f;

        for (const auto& p : ui_.prompts) {
            const auto shade = p.visible ? text_color : dim;
            textf(20, y, shade, "[%s] %s  %s x%u", path(p.path).c_str(), str(action_label(p.action)).c_str(),
                  str(prompt_state_id(p.state)).c_str(), p.completions);
            y += line;
            if (p.hold > 0us) {
                fill(20, y, 300, 8, {40, 52, 60});
                fill(20, y, static_cast<float>(300 * p.progress), 8, accent);
                y += line * 0.75f;
            }
        }
        y += line / 2;
        text(20, y, dim, "Held"); y += line;
        for (const auto& b : ui_.bindings)
            if (b.held && y < height - 100) { text(20, y, accent, str(action_label(b.action))); y += line; }

        draw_radial(880, 260);
        textf(740, 420, dim, "Hold %s, move, release", names(input_.config().keys(Context::Gameplay, Action::Inventory)).c_str());
        textf(740, 444, dim, "Chosen slot: %d", game_.wheel_choice());
        if (ui_.cursor.visible) {
            const auto px = static_cast<float>(ui_.cursor.position.x), py = static_cast<float>(ui_.cursor.position.y);
            fill(px, py, 3, 20, warn);
            fill(px, py, 20, 3, warn);
        }
    }
    [[nodiscard]] Snapshot reader_state_snapshot() const { return input_.snapshot(now()); }

    void draw_radial(float cx, float cy) const {
        const auto& r = ui_.radial;
        for (int i = 0; i < DemoGame::radial_slots; ++i) {
            const auto angle = 2 * std::numbers::pi * i / DemoGame::radial_slots;
            const auto x = cx + static_cast<float>(110 * std::sin(angle)), y = cy - static_cast<float>(110 * std::cos(angle));
            fill(x - 18, y - 18, 36, 36, r.open && r.selected == i ? accent : Color{40, 52, 60});
            text(x - 8, y - 8, r.open && r.selected == i ? Color{16, 20, 25} : dim, std::to_string(i));
        }
        color(r.open ? text_color : dim);
        SDL_RenderLine(renderer_, cx, cy, cx + static_cast<float>(80 * r.direction.x), cy - static_cast<float>(80 * r.direction.y));
    }

    void draw_aim() const {
        const auto c = input_.config().mouse;
        const float cx = width / 2, cy = 300;
        // A 90 degree wide view of a compass with a mark every 15 degrees.
        const double pixels_per_degree = width / 90;
        const double yaw = yaw_ * 180 / std::numbers::pi, pitch = pitch_ * 180 / std::numbers::pi;
        for (int mark = 0; mark < 360; mark += 15) {
            const auto offset = std::remainder(mark - yaw, 360.);
            if (std::abs(offset) > 46) continue;
            const auto x = cx + static_cast<float>(offset * pixels_per_degree);
            const auto y = cy + static_cast<float>(pitch * pixels_per_degree);
            fill(x - 1, y - (mark % 90 ? 30.f : 60.f), 3, mark % 90 ? 60.f : 120.f, mark ? dim : warn);
            if (mark % 45 == 0) text(x - 20, y + 66, mark ? dim : warn, std::to_string(mark));
        }
        fill(cx - 10, cy - 1, 20, 2, accent);
        fill(cx - 1, cy - 10, 2, 20, accent);
        textf(20, 480, text_color, "Yaw %.2f deg   pitch %.2f deg   ADS %s", yaw, pitch, ui_.ads ? "on" : "off");
        textf(20, 504, text_color, "Sensitivity %.3f  ADS x%.3f  invert Y %s", c.sensitivity, c.ads_sensitivity, c.invert_y ? "yes" : "no");
        if (dpi_ > 0) textf(20, 528, text_color, "One turn takes %.1f cm at %.0f DPI", cm_per_turn(c, dpi_), dpi_);
        else text(20, 528, dim, "Measure the mouse on F3 to see cm per turn");
        text(20, 576, dim, "[ ] sensitivity   - = ADS   I invert   Backspace recentre");
        text(20, 600, dim, "Works on foot and in vehicles. F6 changes context.");
    }

    void draw_calibrate() const {
        const auto c = input_.config().mouse;
        float y = 80;
        text(20, y, accent, "1. Measure your mouse"); y += line * 1.3f;
        textf(20, y, text_color, "Ruler distance: %.0f cm   (Left / Right)", ruler_cm_); y += line;
        text(20, y, dim, "Press Enter, move exactly that far in a straight"); y += line;
        text(20, y, dim, "line along a ruler, then press Enter again."); y += line * 1.3f;
        if (ruler_start_) {
            const auto s = reader_state_snapshot();
            textf(20, y, warn, "Counts so far: %.0f", std::hypot(static_cast<double>(s.motion.x - ruler_start_->x),
                                                                 static_cast<double>(s.motion.y - ruler_start_->y)));
        } else if (dpi_ > 0) textf(20, y, text_color, "Measured: %.0f counts per inch", dpi_);
        else text(20, y, dim, "Not measured yet");
        y += line * 2.5f;
        text(20, y, accent, "2. Choose how far a full turn should take"); y += line * 1.3f;
        textf(20, y, text_color, "Target: %.0f cm per turn   (Up / Down)", turn_cm_); y += line;
        if (dpi_ > 0) {
            textf(20, y, text_color, "Now:    %.1f cm per turn", cm_per_turn(c, dpi_)); y += line;
            const auto needed = sensitivity_for_turn(c, dpi_, turn_cm_);
            if (needed) textf(20, y, text_color, "Sensitivity %.3f -> %.3f   (Space applies)", c.sensitivity, *needed);
            else text(20, y, warn, "Outside the valid sensitivity range");
        }
        y += line * 2.5f;
        text(20, y, accent, "3. Check on F2"); y += line * 1.3f;
        text(20, y, dim, "Recentre, move the target distance, and the compass"); y += line;
        text(20, y, dim, "should come back to 0.");
    }

    void draw_bindings() const {
        const auto config = input_.config();
        const auto actions = listed();
        textf(20, 60, accent, "Profile: %s   (Tab changes)   Keyboard: %s", str(scope_label(edit_context_)).c_str(),
              str(layout_id(config.layout)).c_str());
        constexpr int visible = 20;
        const int first = std::clamp(row_ - visible / 2, 0, std::max(0, static_cast<int>(actions.size()) - visible));
        float y = 96;
        for (int i = first; i < std::min(first + visible, static_cast<int>(actions.size())); ++i, y += line) {
            const auto action = actions[static_cast<std::size_t>(i)];
            const auto& keys = config.keys(edit_context_, action);
            if (i == row_) fill(12, y - 4, width - 24, line, {32, 44, 52});
            text(20, y, i == row_ ? text_color : dim, str(action_label(action)));
            float x = 460;
            for (std::size_t k = 0; k <= keys.size() && k < max_bindings_per_action; ++k) {
                const bool selected = i == row_ && k == slot_;
                if (k == keys.size() && !selected) break;
                const auto name = k < keys.size() ? binding_text(keys[k]) : std::string("+");
                text(x, y, selected ? (capturing_ || want_capture_ ? warn : accent) : text_color, selected ? "<" + name + ">" : name);
                x += (static_cast<float>(name.size()) + 3) * glyph;
            }
        }
        text(20, 596, dim, "Enter rebinds, Delete removes, F9 number pad on/off, F8 saves");
    }

    void row(float y, const char* name, const LatencySummary& s) const {
        const auto ms = [](Time t) { return static_cast<double>(t.count()) / 1000; };
        textf(20, y, text_color, "%-17s %6zu %8.3f %8.3f %8.3f %8.3f", name, s.samples, ms(s.median), ms(s.p95), ms(s.p99), ms(s.max));
        if (s.rejected) textf(960, y, warn, "%zu bad", s.rejected);
    }
    void draw_latency() const {
        float y = 64;
        text(20, y, dim, "Milliseconds       count   median      p95      p99      max"); y += line;
        if (evdev_) {
            const auto d = evdev_->diagnostics();
            row(y, "Kernel to core", d.read_latency); y += line;
            row(y, "Kernel to present", frame_latency_.summary()); y += line;
            row(y, "Frame time", frame_time_.summary()); y += line * 2;
            textf(20, y, text_color, "Mouse report rate %.0f Hz", d.report_hz); y += line;
            textf(20, y, text_color, "Reports %llu  resyncs %llu  plugged %u  unplugged %u", static_cast<unsigned long long>(d.reports),
                  static_cast<unsigned long long>(d.resyncs), d.connected, d.disconnected); y += line * 1.5f;
            text(20, y, dim, captured_ ? "Open devices" : "Devices are open only while captured"); y += line;
            for (const auto& device : d.devices) {
                textf(20, y, text_color, "%s (%s%s%s)", device.name.substr(0, 45).c_str(), device.keyboard ? "keyboard" : "",
                      device.keyboard && device.mouse ? ", " : "", device.mouse ? "mouse" : "");
                y += line;
            }
        } else {
            row(y, "SDL to core", wayland_latency_.summary()); y += line;
            row(y, "SDL to present", frame_latency_.summary()); y += line;
            row(y, "Frame time", frame_time_.summary()); y += line * 2;
            textf(20, y, text_color, "Mouse report rate %.0f Hz (as delivered)", wayland_rate_.hertz()); y += line * 1.5f;
            text(20, y, dim, "Starts when SDL stamps the event, not at the kernel."); y += line;
        }
        text(20, 572, dim, "Not included: the mouse itself, USB, the compositor");
        text(20, 596, dim, "after present, and the display. R resets.");
    }

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    mutable Input input_;  // drawing takes snapshots, which advance hold timers
    std::string path_;
    FrameReader reader_state_;
    std::unique_ptr<evdev::Reader> evdev_;
    std::unique_ptr<live::Server> server_;
    DemoGame game_;
    Frame frame_;
    UiState ui_;
    Page page_ = Page::Monitor;
    bool quit_ = false, focused_ = false, captured_ = false;
    std::string message_, recent_ = "none";
    double yaw_ = 0, pitch_ = 0, fraction_x_ = 0, fraction_y_ = 0;

    double ruler_cm_ = 10, turn_cm_ = 30, dpi_ = 0;
    std::optional<MouseCounts> ruler_start_;

    Scope edit_context_ = Context::Gameplay;
    int row_ = 0;
    std::size_t slot_ = 0;
    PageKeys page_keys_;
    bool want_capture_ = false;
    std::uint32_t capturing_ = 0;

    LatencyStats wayland_latency_, frame_latency_{1024}, frame_time_{1024};
    ReportRate wayland_rate_;
    std::optional<Time> oldest_, last_present_;
};

int usage() {
    std::cerr << "usage: kbm_desktop [--backend auto|evdev|wayland] [--config FILE] [--live [PORT]]\n"
                 "       kbm_desktop --list-devices\n"
                 "       kbm_desktop --self-check           (opens a window for about a second)\n"
                 "       kbm_desktop --screenshot FILE.bmp PAGE   (1..5; 6 is page 1 with radio and pressure meter)\n";
    return 2;
}
}  // namespace

int main(int argc, char** argv) {
    std::string backend = "auto", path = default_config_path(), shot;
    bool explicit_path = false, check = false;
    std::optional<std::uint16_t> live_port;
    int page = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--backend" && i + 1 < argc) backend = argv[++i];
        else if (arg == "--config" && i + 1 < argc) { path = argv[++i]; explicit_path = true; }
        else if (arg == "--live") {
            live_port = 8714;
            if (i + 1 < argc && !std::string_view(argv[i + 1]).starts_with("--")) {
                const std::string_view value(argv[++i]);
                const auto* end = value.data() + value.size();
                const auto [p, ec] = std::from_chars(value.data(), end, *live_port);
                if (ec != std::errc{} || p != end) return usage();
            }
        }
        else if (arg == "--self-check") check = true;
        else if (arg == "--screenshot" && i + 2 < argc) {
            shot = argv[++i];
            const std::string number = argv[++i];
            std::from_chars(number.data(), number.data() + number.size(), page);
            if (page < 1 || page > static_cast<int>(Page::Count) + 1) return usage();
        } else if (arg == "--list-devices") {
            const auto access = evdev::probe_access();
            for (const auto& d : access.usable)
                std::cout << d.path << "  " << d.name << "  " << (d.keyboard ? "keyboard " : "") << (d.mouse ? "mouse" : "") << '\n';
            std::cout << access.denied << " keyboards or mice are not readable\n";
            return 0;
        } else return usage();
    }
    if (backend != "auto" && backend != "evdev" && backend != "wayland") return usage();

    Config config = default_config();
    if ((explicit_path && !live_port) || std::filesystem::exists(path)) {
        auto loaded = load_config_file(path);
        for (const auto& i : loaded.issues) std::cerr << path << ':' << i.line << ": " << i.message << '\n';
        if (!loaded.ok()) return 1;  // never replace a file the user can still repair
        config = std::move(loaded.config);
    }
    const auto access = evdev::probe_access();
    const auto any = [&](bool evdev::DeviceInfo::*kind) {
        return std::any_of(access.usable.begin(), access.usable.end(), [&](const auto& d) { return d.*kind; });
    };
    const bool usable = any(&evdev::DeviceInfo::keyboard) && any(&evdev::DeviceInfo::mouse);
    if (backend == "evdev" && !usable) {
        std::cerr << "evdev needs read access to a keyboard and a mouse in /dev/input. Use --backend wayland.\n";
        return 1;
    }
    try {
        App app(std::move(config), path, shot.empty() && backend != "wayland" && usable);
        if (!app.open()) { std::cerr << "SDL: " << SDL_GetError() << '\n'; return 1; }
        if (!shot.empty()) return app.screenshot(shot, page - 1) ? 0 : 1;
        if (check) return app.self_check();
        if (live_port) app.start_live(*live_port);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
