// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/replay.hpp"
#include <cmath>
#include <locale>
#include <sstream>
#include <utility>

namespace kbm {
namespace {
std::optional<bool>& facts_of(Facts& f, std::string_view name) {
    return name == "gun_in_hand" ? f.gun_in_hand : name == "radio_open" ? f.radio_open : name == "wheel_open" ? f.wheel_open : f.split_triggers;
}
}  // namespace

ReplayResult parse_replay(std::string_view text) {
    ReplayResult result;
    std::istringstream lines{std::string(text)};
    std::string line;
    Time now{0};
    Facts facts;
    int number = 0;
    const auto fail = [&](const std::string& message) {
        result.events.clear();
        result.error = "line " + std::to_string(number) + ": " + message;
        return result;
    };
    while (std::getline(lines, line)) {
        ++number;
        std::istringstream in(line);
        in.imbue(std::locale::classic());
        std::string op, word;
        if (!(in >> op) || op.front() == '#') continue;
        if (op.front() == '@') {
            std::istringstream stamp(op.substr(1));
            stamp.imbue(std::locale::classic());
            double ms = 0;
            if (!(stamp >> ms) || stamp.peek() != std::istringstream::traits_type::eof() || ms < 0 || ms > 1e12)
                return fail("invalid timestamp " + op);
            const Time t{std::llround(ms * 1000)};
            if (t < now) return fail("timestamps must not go backwards");
            now = t;
            if (!(in >> op)) return fail("missing command");
        }
        const Time t = now;
        ReplayEvent event{t, number, false, {}};
        if (op == "down" || op == "up") {
            in >> word;
            const auto key = parse_key(word);
            if (!key || is_wheel(*key)) return fail("unknown key " + word);
            event.apply = [t, k = *key, down = op == "down"](Input& i) { i.key(k, down, t); };
        } else if (op == "mouse") {
            MouseCounts d;
            if (!(in >> d.x >> d.y)) return fail("expected: mouse DX DY (whole counts)");
            event.apply = [t, d](Input& i) { i.mouse(d, t); };
        } else if (op == "wheel") {
            double notches = 0;
            if (!(in >> notches)) return fail("expected: wheel NOTCHES");
            event.apply = [t, notches](Input& i) { i.wheel(notches, t); };
        } else if (op == "context") {
            in >> word;
            // "game" and "aircraft" are the names in older recordings.
            const auto context = parse_context(word == "game" ? "gameplay" : word == "aircraft" ? "helicopter" : word);
            if (!context) return fail("unknown context " + word);
            event.apply = [t, c = *context](Input& i) { i.set_context(c, t); };
        } else if (op == "controller") {
            event.apply = [t](Input& i) { i.controller_button(t); };
        } else if (op == "stick") {
            double magnitude = 0;
            if (!(in >> magnitude)) return fail("expected: stick MAGNITUDE");
            event.apply = [t, magnitude](Input& i) { i.controller_stick(magnitude, t); };
        } else if (op == "blur") {
            event.apply = [t](Input& i) { i.focus_lost(t); };
        } else if (op == "focus") {
            KeySet down;
            while (in >> word) {
                const auto key = parse_key(word);
                if (!key || is_wheel(*key)) return fail("unknown key " + word);
                down.set(index(*key));
            }
            in.clear();
            event.apply = [t, down](Input& i) { i.focus_gained(t, down); };
        } else if (op == "viewport") {
            double w = 0, h = 0;
            if (!(in >> w >> h) || w < 1 || h < 1) return fail("expected: viewport WIDTH HEIGHT");
            event.apply = [t, w, h](Input& i) { i.set_viewport(w, h, t); };
        } else if (op == "ads") {
            in >> word;
            std::optional<bool> ads;
            if (word == "on") ads = true;
            else if (word == "off") ads = false;
            else if (word != "auto") return fail("expected: ads on|off|auto");
            event.apply = [t, ads](Input& i) { i.set_ads(ads, t); };
        } else if (op == "fact") {
            std::string value;
            in >> word >> value;
            const bool known = word == "gun_in_hand" || word == "radio_open" || word == "wheel_open" || word == "split_triggers";
            if (!known || (value != "yes" && value != "no" && value != "unknown"))
                return fail("expected: fact gun_in_hand|radio_open|wheel_open|split_triggers yes|no|unknown");
            if (value == "unknown") facts_of(facts, word).reset();
            else facts_of(facts, word) = value == "yes";
            event.apply = [t, facts](Input& i) { i.set_facts(facts, t); };
        } else if (op == "prompt") {
            double hold = 0;
            in >> word;
            const auto action = parse_action(word);
            if (!action || !(in >> hold) || hold < 0 || hold > 1e9) return fail("expected: prompt ACTION HOLD_MS [disabled]");
            bool enabled = true;
            if (in >> word) {
                if (word != "disabled") return fail("unexpected " + word);
                enabled = false;
            }
            in.clear();
            event.apply = [t, a = *action, h = Time{std::llround(hold * 1000)}, enabled](Input& i) {
                i.show_prompt(a, h, enabled, t);
            };
        } else if (op == "radial") {
            in >> word;
            int slots = 0;
            if (word == "confirm" || word == "cancel") {
                event.apply = [t, confirm = word == "confirm"](Input& i) { i.close_radial(confirm, t); };
            } else {
                std::istringstream digits(word);
                if (!(digits >> slots) || digits.peek() != std::istringstream::traits_type::eof() || slots < 2 || slots > 16)
                    return fail("expected: radial SLOTS|confirm|cancel");
                event.apply = [t, slots](Input& i) { i.open_radial(slots, t); };
            }
        } else if (op == "capture") {
            event.apply = [t](Input& i) { i.start_capture(t); };
        } else if (op == "unprompt") {
            in >> word;
            const auto action = parse_action(word);
            if (!action) return fail("unknown action " + word);
            event.apply = [t, a = *action](Input& i) { i.hide_prompt(a, t); };
        } else if (op == "frame") {
            event.frame = true;
        } else {
            return fail("unknown command " + op);
        }
        if (in >> word) return fail("unexpected " + word);
        result.events.push_back(std::move(event));
    }
    return result;
}

std::vector<Frame> run_at_fps(Input& input, const std::vector<ReplayEvent>& events, int fps,
                              const std::function<void(Time, const Frame&)>& on_frame) {
    std::vector<Frame> frames;
    if (fps <= 0) return frames;
    FrameReader reader(input.snapshot(Time{0}));
    std::size_t next = 0;
    // The tick is computed from the index, so rounding never accumulates.
    for (std::int64_t i = 1; next < events.size(); ++i) {
        const Time tick{i * 1'000'000 / fps};
        for (; next < events.size() && events[next].time <= tick; ++next)
            if (events[next].apply) events[next].apply(input);
        frames.push_back(reader.read(input.snapshot(tick)));
        if (on_frame) on_frame(tick, frames.back());
    }
    return frames;
}
}  // namespace kbm
