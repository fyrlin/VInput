// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The virtual controller, first tried without a game (docs/PAD-TEST.md), then in one
// (docs/PLAY.md).
// Steps: a short fixed list of harmless moves. Keys: keyboard and mouse, through everything
// the mod will use except what the game itself reports. Play: the same, with live state for
// the PC and settings from it.
#include "key_editor.hpp"
#include "scheme_keys.hpp"
#include "tab_keys.hpp"
#include "prompt_link.hpp"
#include "diagnostic.hpp"
#include "kbm/aim_meter.hpp"
#include "kbm/context_rules.hpp"
#include "hid_pad.hpp"

namespace kbm::diag {

// What the play program starts with: the owner's choice from playing, 2026-12-26.
// "Back to default" in ui/web/play.js has the same two values.
inline Config play_defaults() {
    constexpr auto normal = Sensitivity::usual_normal, aiming = Sensitivity::usual_aim;
    auto config = default_config();
    config.mouse.sensitivity = normal;
    config.mouse.ads_sensitivity = aiming / normal;  // kept as a factor of the normal one
    return config;
}

struct PadTestOptions {
    enum class Mode { Steps, Keys, Play } mode = Mode::Steps;
    Time limit = std::chrono::seconds(180);  // of Keys and Play. 0 in Play: none
    std::uint32_t user = 1;                  // as in mkb-global; what it means on 14.40 is part of the test
    Config config = default_config();
    std::string version, system;
    // Only for Play. `live` writes a line that may be left out, and says whether it was written.
    // `read` returns what has arrived from the PC, and never waits.
    std::function<bool(const std::string& line)> live;
    std::function<std::string()> read;
    // Only for Play: the player's keys and sensitivity, kept on the console (settings_file.hpp).
    std::string kept_settings;                                 // for pad_hello: "console", "none" or "invalid". Empty: they are not kept
    std::function<void(const Config&)> keep;                   // when the player changed them. Never waits
    std::function<std::optional<std::string>(bool last)> kept;  // after a write: empty, or why it failed. The last one may wait
    // Only for Play: messages for the button prompts in the game (prompt_link.hpp). Never waits.
    std::function<void(const std::string& message)> prompts;
    std::function<std::string()> from_prompts;  // one message of theirs; empty: none
    // Unfinished: a mouse pointer in the game's menus, clicks on their rows, and the wheel there (docs/MENU-POINTER.md).
    // The owner put it aside on 2026-12-27; later an option for those who want to try it. Without it no part of it does anything.
    bool menu_pointer = false;
    // Only for Play. On the console only kbm_native.elf sets them.
    // With facts the contexts change by themselves, from the start. F1 to F5 do nothing until F6 allows the player to choose:
    // then F1 to F4 choose and F5 goes back. F6 again goes back too and locks them. Without facts F1 to F4 always choose.
    FactSource* facts = nullptr;
    std::function<std::string(Time now)> facts_note;  // more of what they were read from, for the log: JSON fields, empty if nothing changed. May be missing
    std::string facts_from;   // "simulated" or "game", shown with everything that comes from them
    AimSink* aim = nullptr;   // without one the stick aims
    std::function<void()> finish;  // once, when the controller is gone: what else must be undone
    // Only for Play: follow the real mouse through the native path and report it. The game gets nothing of it.
    bool measure = false;
};

class PadTest {
public:
    using Write = Diagnostic::Write;
    using Sleep = Diagnostic::Sleep;
    static constexpr Time pad_every = std::chrono::milliseconds(8);  // the rate mkb-global was tested with
    PadTest(console::HidPad& pad, Bus& bus, PadTestOptions options, Write write, Sleep sleep);
    void start(Time now);
    bool step(Time now);  // call about every millisecond; false: it has ended
    void stop(const char* reason, Time now);
private:
    void line(const char* type, Time now, const std::string& fields);
    void steps(Time now);
    void keys(Time now);
    void status(Time now);
    void show(const PadState& state, Time now);
    void end_pad(Time now);
    void live(Time now);
    void commands(Time now);
    void choose(std::optional<Context> context, const char* minigame, Time now);
    void follow(Time now);
    void measure(Time now);
    [[nodiscard]] std::string aim_fields() const;
    [[nodiscard]] std::string context_fields() const;
    void command(const std::string& text, Time now);
    void tell_sensitivity(Time now);
    [[nodiscard]] Sensitivity sensitivity() const;
    void use_sensitivity(const SensitivityWish& wish, Time now);
    void tell_keys(Time now);
    void use_tab(const TabAsk& ask, Time now);
    void use_tab_page(const TabPageAsk& ask, Time now);
    void edit_keys(bool removes, Time now);
    void change_keys(KeyChange change, Time now);
    bool look_at_keys(Time now);
    void tab_event(const char* how, std::uint32_t slot);
    void stop_waiting(Time now);
    void keep_key(Key key, bool removes, Time now);
    [[nodiscard]] bool in_menu() const;
    void tell_tab(Time now, bool at_once);
    void tell_scheme(Time now);
    struct { std::string message; std::uint64_t config = 0; Time repeat{0}; } scheme_;  // the texts beside the controller in the game's Settings
    void tell_kept(bool last, Time now);
    void tell_prompts(Time now);
    void hear_prompts(Time now);
    void tell_pointer(Time now);
    void share_mouse(Time now);
    void tend_click(Time now);
    void end_click(const char* how, Time now);
    [[nodiscard]] MenuPointer pointer_on(Vec2 position, Vec2 viewport) const;
    static bool uses(const Config& config, Key key);
    [[nodiscard]] bool playing() const { return options_.mode == PadTestOptions::Mode::Play; }

    struct Watched : PadSink {
        explicit Watched(console::HidPad& p) : pad(p) {}
        bool send(const PadState& of_the_player, Time now) override {
            auto s = of_the_player;
            // By what this very frame is for: the menu may just have closed, or a key gone down.
            const bool click = extra && known && chosen == Context::Menu && of_the_player.buttons.none();
            if (click) s.buttons.set(index(*extra));
            // It ends with everything that makes it another moment: another context, another button, or a frame that failed.
            const bool same = enter.known == known && (!known || (enter.context == chosen && enter.minigame == chosen_minigame));
            const bool over = enter.sent && !enter.held && now - enter.since >= Enter::shortest;
            enter.on = enter.on && same && !over && of_the_player.buttons.none();
            if (enter.on) s.buttons.set(index(PadOutput::Cross));
            const bool ok = pad.send(s, now);
            if (!ok) enter.on = false;
            else if (enter.on && !std::exchange(enter.sent, true)) enter.since = now;
            clicked |= ok && click;
            if (!ok || (extra && !click)) {  // nothing is pressed again later, nor on an answer from before: by then the menu may be another
                extra.reset();
                click_lost = true;
            }
            // A guard neutral reached the controller even though the requested frame didn't.
            if (ok || pad.held_back()) {
                failures = 0;
                last = ok ? s : PadState{};
                own = of_the_player.buttons;
                confirmed_at = now;
                context = chosen;
                context_known = known;
                minigame = chosen_minigame;
            } else ++failures;
            return ok;
        }
        // The game has `last`, as far as we know. Ask once for each line: the guard may come at any time.
        [[nodiscard]] bool confirmed() const { return failures == 0 && !pad.overtaken(); }
        std::string fields(bool confirmed) const;
        console::HidPad& pad;
        Context chosen = Context::Menu;  // by the player, for the next frame
        std::string chosen_minigame;
        bool known = true;       // false: the automatic has no answer, and the frame is neutral
        PadState last;
        // Enter as Cross where nobody else uses it (greets_), from one press to its end.
        struct Enter {
            static constexpr Time shortest = std::chrono::milliseconds(40);  // also for a tap between two frames
            bool on = false, held = false, sent = false;
            Time since{0};       // when the first frame with it arrived
            bool known = false;  // what it was pressed in
            Context context = Context::Menu;
            std::string minigame;
        } enter;
        std::optional<PadOutput> extra;     // pressed for a click in a menu (Click), never a stick or a trigger
        bool clicked = false;               // it has arrived
        bool click_lost = false;            // a frame has not, or not with it
        decltype(PadState::buttons) own;    // of the last frame, without that
        std::optional<Time> confirmed_at;
        Context context = Context::Menu;
        bool context_known = true;
        std::string minigame;
        bool shown_confirmed = true;
        Context shown_context = Context::Menu;
        int failures = 0;  // in a row
    } sink_;
    PadTestOptions options_;
    Write write_;
    Input input_;
    DeviceHub hub_{input_};
    // The game shows only that its camera stopped, not why. If we pressed the map button just
    // before, it is the map; else a menu. The map key also says so while a menu is open, and so does
    // the program for the prompts, which sees those of the map, also when it was opened from the menu.
    struct MapWatch : FactSource {
        static constexpr Time opens_within = std::chrono::seconds(2);
        std::optional<GameFacts> read(Time now) override;
        FactSource* game = nullptr;
        std::optional<Time> pressed;
        bool open = false, by_key = false;  // by_key: until the camera runs again, whatever the prompts say
        std::optional<Time> seen;  // when we last heard that its prompts are on the screen
        static constexpr Time seen_counts = std::chrono::seconds(2);  // it is repeated twice a second
        // A shop, a wardrobe or a barber opens and the camera goes on: for the game that is walking or driving, but its pages want the keys of
        // a menu. Not with a foot on a pedal, not while aiming or shooting, and not right after a menu, which may still be fading. On foot only
        // a page with L1 and R1 counts: menu keys in the middle of a fight would be worse than none in a shop.
        static constexpr Time shop_after = std::chrono::milliseconds(1500), shop_counts = std::chrono::milliseconds(1200);
        // On foot a clerk is spoken to with the aim held: once that is let go, the page counts this soon.
        static constexpr Time calm_after = std::chrono::milliseconds(200);
        std::optional<Time> shop_seen, tabs_seen, plays, may_begin, calm;
        bool resumes = false;  // the game was paused inside a shop: it is there again at once, whatever is held
        // A counter, a barber, a cash machine or a lift has a plain list on foot, with Cross and Circle alone. Those two could be together
        // elsewhere, so it has to come right after Triangle or Square was pressed (Square: the bed). The next list of the same place
        // follows the last one. Nobody buys a meal in a fight: not for a while after a shot, and Square, which also reloads, not after
        // aiming either. The console does not tell whether there is a gun in the hand.
        static constexpr Time list_after_button = std::chrono::seconds(5), next_list = std::chrono::seconds(2), after_fight = std::chrono::seconds(10);
        std::optional<Time> list_seen, list_since, asked, listed;  // asked: that button. listed: when such a list or a shop was last open
        std::optional<Time> shot, aimed;
        // The weapon wheel shows Cross, Circle and Square alone as well. What appears while it is held open, or right after, is no list.
        static constexpr Time after_wheel = std::chrono::seconds(1);
        std::optional<Time> wheel;  // last held open
        bool of_wheel = false;      // the list that is there now
        void list_opens(Time now);
        bool triangle = false, square = false;  // held: only the moment they are pressed counts
        void buttons(const PadState& pad, Time now);
        [[nodiscard]] bool list_begins() const {
            return list_since && !of_wheel && ((asked && *list_since >= *asked && *list_since - *asked < list_after_button) || (listed && *list_since - *listed < next_list));
        }
        bool sits = false;               // in a vehicle, since `plays`
        bool busy = false, shop = false;  // busy: a pedal, a gun, or a wheel that is held open
    } map_;
    std::optional<Time> phone_seen_, scroll_seen_, scope_seen_;  // the same program says that the phone is open, that it scrolls, that there is a scope
    static constexpr Time phone_counts = std::chrono::milliseconds(1200);
    [[nodiscard]] bool phone_open(Time now) const { return phone_seen_ && now - *phone_seen_ < phone_counts; }
    [[nodiscard]] bool phone_scrolls(Time now) const { return phone_open(now) && scroll_seen_ && now - *scroll_seen_ < phone_counts; }
    std::optional<Time> triggers_seen_;  // and a minigame for both triggers
    [[nodiscard]] bool both_triggers(Time now) const { return triggers_seen_ && now - *triggers_seen_ < phone_counts; }
    [[nodiscard]] bool scope_there(Time now) const { return scope_seen_ && now - *scope_seen_ < phone_counts; }
    bool by_hand_ = false;  // F6: the player may choose the context
    // The console asks who the new controller belongs to, while the game behind it still says that the player walks. There Enter is
    // nobody's key, so for a minute, or until it was used once, it is Cross. A keyboard that was unplugged ends that.
    bool greets_ = true;
    std::size_t devices_ = 0;
    static constexpr Time greets_for = std::chrono::minutes(1);
    void greet(Time now, bool edits);
    std::array<bool, 5> told_seen_{};  // the last pad_sees line
    std::optional<AutomaticContext> automatic_;
    AssumableSource context_;
    GameLink link_;
    std::string told_;  // the last pad_context line, without its time
    AimRecorder recorder_;
    AimMeter meter_;
    Time next_aim_{0}, next_aim_log_{0};
    Diagnostic usb_;
    Time started_{0}, next_pad_{0}, next_status_{0}, next_show_{0}, next_live_{0}, repeat_prompts_{0};
    KeySet before_;
    PadState shown_;
    std::size_t next_step_ = 0;
    std::string received_;
    // The last message for the prompts, and what it was made from.
    struct PromptsFor { std::optional<Context> context; std::string minigame; std::optional<Layer> layer; std::uint64_t config = 0; bool soon = false, scrolls = false; bool operator==(const PromptsFor&) const = default; };
    std::optional<PromptsFor> prompts_for_;
    std::string prompts_;
    // Right after Options or the map button the game opens the menu or the map, and its prompts are there before
    // the camera has stopped for long enough to say so. Only for the pictures.
    struct Opening {
        static constexpr Time within = std::chrono::seconds(1);
        std::optional<Context> what;
        Time since{0};
        bool options = false, touchpad = false;  // down before
    } opening_;
    // The same on the way out: behind the pause menu a shop makes its prompts anew before play is certain again.
    // Esc is Circle there. It may also only go back one page, whose prompts come at once, those behind the menu later.
    struct Leaving {
        static constexpr Time after = std::chrono::milliseconds(250);
        std::optional<Time> since;
        decltype(PadState::buttons) before;
        std::optional<Context> play;  // what was on before the menu
        std::string minigame;
        bool from_menu = false;       // the map, opened from the pause menu: Circle goes back there
    } leaving_;
    // And after a menu has closed, its prompts are still there for a moment while they fade. They keep their keys.
    static constexpr Time closing = std::chrono::seconds(1);
    std::optional<Time> menu_seen_;
    static constexpr Time prompts_stay = std::chrono::seconds(1);  // what was shown, while nothing is certain
    std::optional<Time> prompts_known_;
    // The mouse pointer in a menu: it comes with the mouse and goes with the D-pad, so that there is one way to choose at a time.
    struct Pointer {
        std::optional<Vec2> at;   // empty: in no menu
        bool shown = false;
        unsigned layer = 0;
        decltype(PadState::buttons) before;
        bool next = false;        // F7 was pressed
        std::optional<Time> since;  // when it was last asked for
        std::optional<Time> drawn;  // when it was last said to be on the screen
        std::optional<Time> heard;  // when the program that draws it last said anything about it
        bool failed = false;        // it did not come the last time
        bool there = false;         // it counts as drawn: a left click is for the row under it
        static constexpr Time expected = std::chrono::milliseconds(500);  // so long the mouse waits for it to come
        std::optional<MenuPointer> told;
        int goodbyes = 0;         // the message that it is over may get lost
        Time repeat{0};
    } pointer_;
    // A click on a row of a menu. The game knows no mouse, so its own choice is moved there with the D-pad. After each
    // press the program for the prompts reads what the game has chosen now. Cross follows only when that is the row.
    // The wheel moves the choice too, a row for each step.
    struct Click {
        enum class Stage { None, Asking, Pressing, Released } stage = Stage::None;
        static constexpr Time press = std::chrono::milliseconds(40);  // longer than a picture of the game at 30 in a second
        static constexpr Time answers_within = std::chrono::seconds(2), moves_within = std::chrono::milliseconds(300), longest_hold = std::chrono::seconds(10);
        static constexpr unsigned most_presses = 60, most_turns = 2;
        static constexpr int most_rows = 6;
        std::optional<Vec2> wanted;      // the button went down here
        MenuClick at;
        std::optional<RowAnswer> answer;
        PadOutput button = PadOutput::Cross;
        bool last = false;               // after this press it is over
        bool wheel = false;
        Time began{0}, since{0}, pressed{0};
        std::uint32_t chosen = 0;        // before the last press
        unsigned presses = 0, turns = 0, unmoved = 0;
        int rows = 0;                    // still to go for the wheel, down is positive
        std::optional<std::array<std::uint64_t, 2>> steps;  // of the wheel so far, up and down
    } click_;
    // Changing keys in our tab of the game's Settings. The program that shows the tab says where the player is.
    struct Choosing {
        // A question is repeated ten times a second. `settles`: until the tab has seen where a button of ours led to.
        static constexpr Time patience = std::chrono::seconds(15), silence = std::chrono::milliseconds(600), settles = tab_settles, holds = std::chrono::milliseconds(500);
        TabKeyState state;                // what is said about it
        TabAsk at;                        // the last question
        std::uint32_t capture = 0;        // while waiting for a key, or keeping the keyboard
        std::optional<Key> typed;         // until the tab has said what for
        bool removes = false;             // it was Backspace or Delete, and no key was waited for
        Time heard{0}, repeat{0}, moved{0}, until{0};  // moved: a button for the menu was down last; until: the typed key is kept
        std::uint64_t config = ~std::uint64_t{0};
        std::uint32_t named = 0;          // the page whose names are in it
    } choosing_;
    bool skipping_ = false;  // the rest of a line that is too long
    std::uint64_t dropped_ = 0;
    bool ended_ = false, pad_ended_ = false, writable_ = true;
};
}  // namespace kbm::diag
