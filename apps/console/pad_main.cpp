// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The virtual controller test as a program for the console. KBM_PAD_KEYS: 0 runs the fixed
// steps, 1 keyboard and mouse, 2 the same for playing, 3 as 2 and it measures the mouse: docs/RAW-MOUSE.md, 4 as 3 and
// the mouse turns the camera of GTA VI directly. 0 to 3 change no game, no memory of other programs
// and no rights of their own. 4 changes the code of the running game: docs/NATIVE-AIM.md.
// KBM_ALONE, with 4: the one file for players. It carries the program for the button prompts and the tab in the game's
// Settings, gives it to the loader of the console once the game is found, and tells the player on the screen how it goes.
// docs/PAD-TEST.md, docs/PLAY.md, docs/RELEASE.md
#include "only_one.hpp"
#include "outbox.hpp"
#include "output.hpp"
#include "pad_guard.hpp"
#include "prompt_link.hpp"
#include "pad_test.hpp"
#include "settings_file.hpp"
#include "ugen.hpp"
#if KBM_PAD_KEYS == 4
#include "game/game_process.hpp"
#include "kbm/gta6/more_facts.hpp"
#endif
#ifdef KBM_ALONE
#include "carried.hpp"
#include "notify.hpp"
#endif
#include <sys/ioctl.h>
#include <sys/utsname.h>

namespace {
int hid = -1;
int call(unsigned long request, void* argument) { return ioctl(hid, request, argument); }
constexpr const char* profile =
#include "profile.inc"
    ;
#if KBM_PAD_KEYS == 4
kbm::console::Ps5Game& process() {
    static kbm::console::Ps5Game p;
    return p;
}
#endif
#ifdef KBM_ALONE
#define KBM_NAME "VInput"
extern "C" const std::byte kbm_carried[], kbm_carried_end[];
asm(".section .rodata\n.balign 16\n.globl kbm_carried\nkbm_carried:\n.incbin \"" KBM_ALONE "\"\n.globl kbm_carried_end\nkbm_carried_end:\n.previous\n");
// Whoever starts a program from the console itself may leave it without an output.
void have_output() {
    for (const int f : {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO})
        if (fcntl(f, F_GETFL) < 0)
            if (const int null = open("/dev/null", O_RDWR); null >= 0 && null != f) {
                dup2(null, f);
                close(null);
            }
}
void tell(const char* text) { kbm::console::notify(text); }
#endif
}  // namespace

int main() {
    using namespace kbm::diag;
    catch_signals();
#ifdef KBM_ALONE
    have_output();
#endif
    const auto refuse = [](const char* where, const char* text) {
#ifdef KBM_ALONE
        const std::string why = where;
        tell(why == "already_running" ? KBM_NAME " is already on. F10 turns it off."
             : why == "no_game"       ? KBM_NAME ": GTA VI is not running. Start it, load your save, then load this again."
                                      : (std::string(KBM_NAME " did not start: ") + text).c_str());
#endif
        write_line("{\"diag\":1,\"type\":\"error\",\"time_us\":" + std::to_string(now().count()) + ",\"where\":\"" + where + "\",\"errno\":" +
                   std::to_string(errno) + ",\"text\":\"" + text + "\"}\n");
        return 1;
    };
    PadTestOptions options;
    constexpr bool play = KBM_PAD_KEYS >= 2;
    options.measure = KBM_PAD_KEYS >= 3;
    options.mode = play ? PadTestOptions::Mode::Play : KBM_PAD_KEYS ? PadTestOptions::Mode::Keys : PadTestOptions::Mode::Steps;
    // The one for playing goes on without the PC and without a limit. It ends with F10, with the game, or on a signal.
    constexpr bool stays = KBM_PAD_KEYS == 4;
    if (play) options.limit = stays ? kbm::Time{0} : std::chrono::minutes(10);
    options.version = KBM_VERSION;
    if (utsname u{}; uname(&u) == 0) options.system = std::string(u.sysname) + " " + u.release;
    if (play && !unblocked_output()) return refuse("output", "writing could hold up the controller, so nothing is done");
    if (!bound_output()) return refuse("output", "writing could block, so nothing is done");
    if (!only_one()) return refuse("already_running", "another program of ours is running");
#ifdef KBM_ALONE
    // Without the game nothing is taken, neither the keyboard nor the mouse.
    for (const auto until = now() + std::chrono::seconds(10); !process().identity();) {
        if (stop_requested || now() >= until) return refuse("no_game", "GTA VI is not running");
        wait(std::chrono::milliseconds(200));
    }
#endif
    if (play && KBM_PAD_KEYS != 3) options.config = play_defaults();  // measuring stays at 1
    if (*profile) {
        auto parsed = kbm::parse_config(profile);
        if (!parsed.ok()) return refuse("profile", "the profile built in is not valid");
        options.config = std::move(parsed.config);
    }
    // A profile built in decides, so then nothing is read or kept. Nor for measuring.
    SettingsFile settings("/data/kbm-workbench");
    if (play && KBM_PAD_KEYS != 3 && !*profile) {
        options.kept_settings = settings.load(options.config);
        if (settings.lost()) return refuse("settings", "the thread that writes them did not answer, so no controller is made");
        options.keep = [&](const kbm::Config& config) { settings.save(config); };
        options.kept = [&](bool last) { return last ? settings.finish() : settings.result(); };
    }
    hid = open("/dev/hid", O_RDWR | O_CLOEXEC);
    if (hid < 0) return refuse("hid", "/dev/hid does not open");
    kbm::console::HidPad pad(call, now);
    if (!kbm::console::guard(pad)) return refuse("guard", "no timer, so no controller is made");
    {
        UgenBus bus;
        if (!play) {
            PadTest test(pad, bus, options, write_line, wait);
            run(test);
        } else {
            Outbox out([](const char* data, std::size_t size) { return ::write(STDOUT_FILENO, data, size); }, now);
            options.live = [&](const std::string& line) { return out.live(line); };
            options.read = [open = true]() mutable { return read_input(open); };
            PromptLink link;
            if (stays && link.send_to()) {
                options.prompts = [&](const std::string& message) { link.send(message); };
                options.from_prompts = [&] { return link.read(); };
            }
            // Everything the program does passes through here at least every millisecond, except
            // the waits for USB devices: then the timer in pad_guard.hpp keeps watch.
#if KBM_PAD_KEYS == 4
            static kbm::gta6::HookedGame game(process());
            static kbm::gta6::MoreFacts facts(game, process());
            options.facts = &facts;
            options.facts_note = [](kbm::Time now) { return facts.news(now); };
            options.facts_from = "game";
            options.aim = &game;
            std::string told;
            kbm::Time latest = now();  // of the loop. A later time here would make the last records of the test look old
            const auto tell_camera = [&](bool removed, bool ok) {
                const auto& run = game.run();
                const auto fields = std::string(",\"hook\":\"") + (removed ? (ok ? "removed" : "not_removed") : std::string(hook_state_id(game.hook()))) +
                                    "\",\"game\":" + (run ? "true" : "false") + ",\"version\":\"" + (run ? run->version : "") +
                                    "\",\"version_from\":\"" + process().version_from() + "\",\"follow_held\":" + (game.follow_held() ? "true" : "false");
                if (std::exchange(told, fields) != fields)
                    out.write("{\"diag\":1,\"type\":\"pad_camera\",\"time_us\":" + std::to_string(latest.count()) + fields + "}\n");
            };
            options.finish = [&] { tell_camera(true, game.uninstall()); };  // before the last records
#endif
            PadTest test(pad, bus, options, [&](const std::string& line) { return out.write(line) || stays; }, wait);
            test.start(now());
#if KBM_PAD_KEYS == 4
            constexpr kbm::Time game_gone = std::chrono::seconds(10);
            kbm::Time look_for_game{0};
            kbm::Time game_seen = now();
            std::optional<kbm::gta6::Identity> game_was;
#endif
#ifdef KBM_ALONE
            CarriedProgram prompts({kbm_carried, static_cast<std::size_t>(kbm_carried_end - kbm_carried)});
            const auto began = now();
            constexpr kbm::Time known_within = std::chrono::seconds(15);
            bool told_player = false, told_failed = false;
            const auto pass_on = [&](const std::string& line) {
                out.live(line);
                if (line.find("\"type\":\"tab_only\"") != std::string::npos)
                    tell(KBM_NAME ": the key pictures are not there. Another mod may be in their place. Playing works.");
            };
            const auto tend = [&](kbm::Time t) {
                using S = CarriedProgram::State;
                const auto hook = game.hook();
                const bool works = hook == kbm::gta6::HookState::Installed || hook == kbm::gta6::HookState::Adopted;
                if (works) prompts.start(t);
                prompts.step(t, pass_on);
                if (!told_player && (works || t - began >= known_within)) {
                    told_player = true;
                    tell(works ? KBM_NAME " is on. F10 turns it off."
                               : KBM_NAME ": this GTA VI cannot be used. It needs version 01.002.001, without another mouse mod. F10 turns it off.");
                }
                if (!told_failed && prompts.state() == S::Failed) {
                    told_failed = true;
                    out.write("{\"prompts\":1,\"type\":\"not_started\",\"errno\":" + std::to_string(prompts.error()) + "}\n");
                    tell(KBM_NAME ": the key pictures and the settings tab are not there. Another mod may be in their place. Playing works.");
                }
            };
#endif
            for (bool on = true; on;) {
                const auto t = wait(std::chrono::milliseconds(1));
                if (stop_requested) test.stop("signal", t);
                else if ((!out.flush() || reader_left()) && !stays) test.stop("output_closed", t);
#if KBM_PAD_KEYS == 4
                latest = t;
                // Without the game there is nothing left to do, and the keyboard and mouse go back to the system.
                // Before it was found, the PC can still end this, so it stays as long as the PC does.
                if (t >= look_for_game) {
                    look_for_game = t + std::chrono::milliseconds(500);
                    if (const auto found = process().identity()) {
                        if (game_was && *game_was != *found) test.stop("game_closed", t);  // and started again
                        game_was = found;
                        game_seen = t;
                    } else if (t - game_seen >= game_gone && (game_was || out.closed() || reader_left()))
                        test.stop(game_was ? "game_closed" : "output_closed", t);
                }
#endif
                on = test.step(t);
#if KBM_PAD_KEYS == 4
                if (on) tell_camera(false, true);
#endif
#ifdef KBM_ALONE
                if (on) tend(t);
#endif
            }
#ifdef KBM_ALONE
            // The other program puts the game back by itself. What it says about that is only for the log.
            for (const auto until = now() + std::chrono::seconds(3); prompts.state() == CarriedProgram::State::Running && now() < until;) {
                prompts.step(wait(std::chrono::milliseconds(1)), pass_on);
                out.flush();
            }
            tell(KBM_NAME " is off.");
#endif
            for (const auto until = now() + Outbox::patience; !out.empty() && out.flush() && now() < until;) wait(std::chrono::milliseconds(1));
        }
    }
    const bool gone = pad.remove();
    kbm::console::unguard();
    close(hid);
    return gone ? 0 : 1;
}
