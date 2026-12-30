// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Replays recorded input through the real core and prints what a consumer would see.
#include "kbm/layouts.hpp"
#include "kbm/replay.hpp"
#include "kbm/settings.hpp"
#include <charconv>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
using namespace kbm;

namespace {
int usage() {
    std::cerr << "usage: kbm_probe [--config FILE] [--fps N] [--ui] < replay\n"
                 "       kbm_probe --print-default-config [standard|compact]\n"
                 "       kbm_probe --check-config FILE\n"
                 "       kbm_probe --list-keys     (name and glyph id, tab separated)\n"
                 "       kbm_probe --pad-layout    (the buttons we believe the game uses, as JSON)\n"
                 "       kbm_probe --button-keys   (the key to show for each button, with the default keys)\n"
                 "       kbm_probe --settings FILE  (docs/SETTINGS-API.md)\n"
                 "Without --fps, output appears at each \"frame\" line. --ui prints UI state as JSON lines.\n";
    return 2;
}
void print(const std::vector<Issue>& issues) {
    for (const auto& i : issues) {
        std::cerr << (i.severity == Severity::Error ? "error" : "warning");
        if (i.line) std::cerr << " (line " << i.line << ')';
        std::cerr << ": " << i.message << '\n';
    }
}
void print(Time t, const Frame& f) {
    std::cout << std::fixed << std::setprecision(3) << std::setw(9) << static_cast<double>(t.count()) / 1000. << "ms "
              << context_id(f.context) << ' ' << device_id(f.device) << " move=(" << f.move.x << ',' << f.move.y
              << ") steer=" << f.steer << std::setprecision(5) << " look_rad=(" << f.look.yaw << ',' << f.look.pitch
              << ") counts=(" << f.motion.x << ',' << f.motion.y << ')' << std::setprecision(1) << " cursor=("
              << f.cursor.position.x << ',' << f.cursor.position.y << (f.cursor.visible ? ",visible" : ",hidden")
              << ") wheel=" << f.wheel;
    for (std::size_t i = 0; i < action_count; ++i) {
        const auto id = action_id(static_cast<Action>(i));
        if (f.presses[i]) std::cout << " +" << id << 'x' << f.presses[i];
        if (f.releases[i]) std::cout << " -" << id << 'x' << f.releases[i];
        if (f.completions[i]) std::cout << " !" << id << 'x' << f.completions[i];
    }
    std::cout << '\n';
}
// One request, replay command or "wait MS" per line; replies on standard output. For tests of a UI.
int serve(const std::string& path) {
    auto loaded = load_config_file(path);
    Input input(loaded.config);
    SettingsService service(input, path);
    Time now{0};
    const auto show = [](const std::vector<SettingsMessage>& replies) {
        for (const auto& r : replies) std::cout << r.json << std::endl;
    };
    for (std::string line; std::getline(std::cin, line);) {
        now += std::chrono::milliseconds(1);
        if (line.starts_with('{')) { show(service.handle(1, line, now)); continue; }
        int wait = 0;
        if (line.starts_with("wait ")) {
            const auto [end, error] = std::from_chars(line.data() + 5, line.data() + line.size(), wait);
            if (error != std::errc{} || end != line.data() + line.size() || wait < 0) return usage();
            now += std::chrono::milliseconds(wait);
        } else {
            const auto replay = parse_replay(line);
            if (!replay.error.empty()) { std::cerr << "error: " << replay.error << '\n'; return 1; }
            input.snapshot(now);  // the event itself then counts as happening now
            for (const auto& event : replay.events) if (!event.frame) event.apply(input);
        }
        show(service.poll(now));
    }
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    int fps = 0;
    bool ui = false;
    Config config = default_config();
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--ui") ui = true;
        else if (arg == "--settings" && argc == 3) return serve(argv[++i]);
        else if (arg == "--print-default-config" && i == 1 && argc <= 3) {
            const auto layout = argc == 3 ? parse_layout(argv[2]) : KeyboardLayout::Standard;
            if (!layout) return usage();
            std::cout << serialize_config(default_config(*layout), true);
            return 0;
        } else if (arg == "--print-config" && argc == 3) {
            const auto loaded = load_config_file(argv[2]);
            print(loaded.issues);
            if (!loaded.ok()) return 1;
            std::cout << serialize_config(loaded.config, true);
            return 0;
        } else if (arg == "--pad-layout" && argc == 2) {
            const char* before = "[\n ";
            for (const auto& b : candidate_buttons()) {
                std::cout << before << "{\"context\":\"" << context_id(b.context) << "\",\"layer\":";
                if (b.layer) std::cout << '"' << scope_id(*b.layer) << '"';
                else std::cout << "null";
                std::cout << ",\"action\":\"" << action_id(b.action) << "\",\"button\":\"" << pad_outputs_text(b.buttons)
                          << "\",\"evidence\":\"" << evidence_id(b.evidence) << "\"}";
                before = ",\n ";
            }
            std::cout << "\n]\n";
            return 0;
        } else if (arg == "--button-keys" && argc == 2) {
            const auto print_keys = [&](Context c, std::optional<Layer> open) {
                const auto keys = button_keys(default_config(), candidate_layout(), c, open);
                std::cout << context_id(c) << (open ? "." + std::string(scope_id(*open)) : "") << ':';
                for (std::size_t o = 0; o < pad_output_count; ++o)
                    if (keys[o]) std::cout << ' ' << pad_output_id(static_cast<PadOutput>(o)) << '=' << key_name(keys[o]->key);
                std::cout << '\n';
            };
            for (const auto c : {Context::Gameplay, Context::Vehicle, Context::Menu, Context::Map}) print_keys(c, {});
            for (const auto c : {Context::Gameplay, Context::Vehicle})
                for (const auto l : {Layer::WeaponWheel, Layer::Radio}) print_keys(c, l);
            return 0;
        } else if (arg == "--list-keys" && argc == 2) {
            for (std::size_t k = 0; k < key_count; ++k)
                std::cout << key_name(static_cast<Key>(k)) << '\t' << key_glyph(static_cast<Key>(k)) << '\n';
            return 0;
        } else if ((arg == "--config" || arg == "--check-config") && i + 1 < argc) {
            auto loaded = load_config_file(argv[++i]);
            print(loaded.issues);
            if (!loaded.ok()) return 1;
            if (arg == "--check-config") { std::cout << "Configuration is valid.\n"; return 0; }
            config = std::move(loaded.config);
        } else if (arg == "--fps" && i + 1 < argc) {
            const std::string value = argv[++i];
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), fps);
            if (error != std::errc{} || end != value.data() + value.size() || fps < 1 || fps > 10000) return usage();
        } else return usage();
    }
    const std::string text(std::istreambuf_iterator<char>(std::cin), {});
    const auto replay = parse_replay(text);
    if (!replay.error.empty()) { std::cerr << "error: " << replay.error << '\n'; return 1; }

    Input input(config);
    const auto show = [&](Time t, const Frame& frame) {
        if (ui) std::cout << to_json(input.ui_state(t)) << '\n';
        else print(t, frame);
    };
    if (fps) {
        run_at_fps(input, replay.events, fps, show);
        return 0;
    }
    FrameReader reader(input.snapshot(Time{0}));
    for (const auto& event : replay.events) {
        if (event.frame) show(event.time, reader.read(input.snapshot(event.time)));
        else event.apply(input);
    }
}
