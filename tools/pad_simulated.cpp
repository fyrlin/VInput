// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The virtual controller test with a simulated system and devices, to try its output on a PC.
// usage: kbm_pad_simulated [steps|keys|play|auto|aim] [SECONDS] [FOLDER]
// SECONDS 0, with play or auto: as kbm_native, without a limit, and it goes on when the PC leaves. A signal ends it.
// FOLDER: keeps keys and sensitivity there, as the program for the console does.
// aim: as play, and it measures the mouse. Its movement is made up here; on the console it is real.
// auto: as play, with contexts from a made-up game. All it reports is marked "simulated".
#include "outbox.hpp"
#include "output.hpp"
#include "pad_guard.hpp"
#include "prompt_link.hpp"
#include "pad_test.hpp"
#include "settings_file.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include <cstdlib>
#include <string>

using namespace std::chrono_literals;

namespace {
struct MadeUpGame : kbm::FactSource {
    kbm::GameFacts facts;
    bool runs = true;
    std::optional<kbm::GameFacts> read(kbm::Time now) override {
        facts.time = now;
        return runs ? std::optional(facts) : std::nullopt;
    }
    void show(long scene) {
        facts = {};
        runs = scene != 5;
        facts.in_vehicle = scene == 1 || scene == 2;
        facts.minigame = scene == 2 ? "hotwire" : "";
        facts.gameplay_camera = scene != 3;
    }
};
}  // namespace

int main(int argc, char** argv) {
    using namespace kbm::diag;
    catch_signals();
    if (!bound_output()) return 1;
    PadTestOptions options;
    const std::string mode = argc > 1 ? argv[1] : "steps";
    options.mode = mode == "play" || mode == "auto" || mode == "aim" ? PadTestOptions::Mode::Play : mode == "keys" ? PadTestOptions::Mode::Keys : PadTestOptions::Mode::Steps;
    Outbox out([](const char* data, std::size_t size) { return ::write(STDOUT_FILENO, data, size); }, now);
    options.live = [&](const std::string& line) { return out.live(line); };
    options.read = [open = true]() mutable { return read_input(open); };
    MadeUpGame game;
    const bool automatic = mode == "auto";
    options.measure = mode == "aim";
    if (automatic) {
        options.facts = &game;
        options.facts_from = "simulated";
    }
    options.version = KBM_VERSION;
    options.system = "simulated";
    const bool stays = argc > 2 && std::string(argv[2]) == "0" && options.mode == PadTestOptions::Mode::Play;
    options.limit = stays ? 0s : argc > 2 ? std::chrono::seconds(std::max(1, std::atoi(argv[2]))) : 20s;
    PromptLink link;
    if (stays && link.send_to()) options.prompts = [&](const std::string& message) { link.send(message); };

    std::optional<SettingsFile> settings;
    if (argc > 3) {
        settings.emplace(argv[3]);
        options.config = play_defaults();
        options.kept_settings = settings->load(options.config);
        options.keep = [&](const kbm::Config& config) { settings->save(config); };
        options.kept = [&](bool last) { return last ? settings->finish() : settings->result(); };
    }

    SimulatedBus bus;
    auto& mouse = bus.devices["/dev/ugen0.2"] = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
    auto& keyboard = bus.devices["/dev/ugen0.3"] = simulated_keyboard();
    kbm::console::HidPad pad(kbm::console::SimulatedHid::call, now);
    if (!kbm::console::guard(pad)) return 1;
    {
        PadTest test(pad, bus, options, [&](const std::string& line) { return out.write(line) || stays; }, wait);
        const auto begin = now();
        test.start(begin);
        // F2, W, the mouse to the right, F3, W; then again.
        // With the made-up game F6 first, so that F3 near the end counts: on foot, car, hotwiring, menu, on foot, lost. Then F6 locks it again.
        constexpr std::uint8_t keys[] = {0x3b, 0, 0x1a, 0x1a, 0, 0x3c, 0, 0x1a, 0};
        constexpr std::uint8_t with_game[] = {0x3f, 0, 0x1a, 0x1a, 0, 0x1a, 0, 0x3c, 0};
        for (long step = 0;;) {
            const auto t = wait(1ms);
            for (; step < (t - begin) / 1ms; ++step) {
                const auto at = static_cast<std::size_t>(step / 400) % std::size(keys);
                if (step % 400 == 0) {
                    keyboard.waiting[0x81].push_back({0, 0, automatic ? with_game[at] : keys[at], 0, 0, 0, 0, 0});
                    game.show(step / 400 % 7);
                }
                if (step / 400 % static_cast<long>(std::size(keys)) == 3) mouse.waiting[0x81].push_back({0, 0, 0, 0, 3, 0, 0, 0});
            }
            if (stop_requested) test.stop("signal", t);
            else if (!out.flush() && !stays) test.stop("output_closed", t);
            if (!test.step(t)) break;
        }
    }
    while (!out.empty() && out.flush()) wait(1ms);
    const bool gone = pad.remove();
    kbm::console::unguard();
    return gone ? 0 : 1;
}
