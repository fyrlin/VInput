// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The button prompts of GTA VI show the player's keys. docs/INGAME-PROMPTS.md
// This changes the running game: one stored function pointer, a little code in unused room, and
// what the menu functions of the game do when called. All but unused memory is put back at the end.
#include "kbm/gfx/key_shapes.hpp"
#include "kbm/gfx/menu_agent.hpp"
#include "kbm/gfx/menu_list.hpp"
#include "kbm/gfx/menu_rows.hpp"
#include <map>
#include <set>
#include <type_traits>

namespace kbm::gfx {
class ChangeableMemory : public Memory {
public:
    [[nodiscard]] virtual bool write(std::uint64_t address, std::span<const std::uint8_t> from) = 0;  // 8 aligned bytes in one step
};
// Addresses of functions in the game's process; 0: not there, and not used.
struct GameFunctions {
    std::uint64_t mmap = 0, error = 0;                     // __error
    std::uint64_t direct = 0, map_direct = 0;              // sceKernelAllocateMainDirectMemory, sceKernelMapDirectMemory
    std::uint64_t malloc = 0;
    std::uint64_t flexible_left = 0, direct_left = 0;      // sceKernelAvailable...MemorySize
};

// What the buttons should show.
struct PromptPictures {
    PromptPictures() = default;
    PromptPictures(std::vector<ButtonPicture> all) : now(std::move(all)) {}  // NOLINT(google-explicit-constructor)
    std::vector<ButtonPicture> now;
    std::vector<ButtonPicture> map;  // for a menu that shows the prompts of the map; empty: the same
    std::vector<ButtonPicture> pair; // for L3 and R3 as one prompt, both at once; empty: the same
    bool soon = false;               // they are for what is about to open: only icons without a key yet go by them
    std::vector<ButtonPicture> page;  // for the game's page with the controller; empty: it keeps the game's
    bool page_plain = false;         // the page of a menu, which has L1 and R1 above it, keeps the pictures of the game
};

// Where the mouse pointer is while the player is in a menu, on a screen of 1920 by 1080. `layer`: in which of the menus
// that are open it is drawn, counted from the likeliest, as another may cover it.
// `click`: the player's side wants to know how to get from the chosen row to the one it clicked on.
struct PointerAt { double x = 0, y = 0; bool shown = false; unsigned layer = 0; std::optional<ClickAt> click{}; bool operator==(const PointerAt&) const = default; };

struct PromptHost {
    std::function<std::uint64_t()> now;             // ms
    std::function<void(unsigned ms)> wait;
    std::function<bool()> go_on;                    // false: the game or the PC is gone, or it should end
    std::function<bool()> game_runs;
    std::function<void(const std::string&)> write;  // a JSON line
    // The pictures for what the player does now, when that has changed. May be missing.
    std::function<std::optional<PromptPictures>()> pictures;
    // Whether the prompts of the game's map are on the screen. Each time round, so it repeats itself. May be missing.
    std::function<void(bool open)> map;
    std::function<void(bool open, bool scrolls)> phone{};  // the game has the menu of its phone; and the prompt for scrolling
    std::function<void(bool there)> scope{};               // the prompt for the D-pad left and right is there
    std::function<void(bool both)> triggers{};             // a minigame with both triggers: L2, R2 and Circle in one line, and no other face or shoulder button but Cross
    std::function<void(bool open, bool tabs)> shop{};      // a menu of its own that opened later and has pages or lists: in a car that is a shop for it. tabs: with L1 and R1, and on foot too
    std::function<void(bool open)> list{};                 // one line has Cross and Circle, and besides at most Square, Triangle, R2 and the D-pad: choose, and back
    std::function<std::optional<PointerAt>()> pointer{};  // empty: in no menu, or not known. May be missing
    std::function<void(bool drawn)> pointer_drawn{};           // whether it is on the screen. Each time round
    std::function<void(const ClickAnswer&)> row{};             // the answer to a click. May be missing
};

class PromptKeys {
public:
    PromptKeys(ChangeableMemory& memory, std::uint64_t image, const GameFunctions& functions, std::span<const std::uint8_t> code,
               PromptPictures pictures, PromptHost host)
        : memory_(memory), image_(image), menu_rows_(memory, image), functions_(functions), code_(code.begin(), code.end()), pictures_(std::move(pictures)), host_(std::move(host)) {}
    static constexpr std::uint64_t wait_for_play = 60000;
    bool run(std::uint64_t duration, std::uint64_t wait = wait_for_play);  // at most so long for normal play to begin. False: it did not
    // Hands on where the pointer is now. Call it as often as possible while run() is at work, also in the middle of its
    // access to the memory: it only writes the two numbers of the PointerList. Not from another thread.
    void follow_pointer();
private:
    struct Watch { Menu menu; std::uint32_t root = 0, passes = 0; std::uint64_t shown = 0; bool late = false, lists = false, tabs = false, hud = false, plain = false; };  // root 0: free. late: opened after we came. hud: what the game shows all the time, made anew
    struct Icon {
        std::uint32_t node = 0, root = 0;
        Menu in;
        unsigned number = 0;
        std::uint64_t object = 0, shape = 0, graphics = 0, cover = 0;
        std::vector<std::uint64_t> own;  // values with the pictures of the game that are hidden while the key shows
        std::string key;                 // what it shows; empty: the picture of the game
        bool settled = false;            // it shows what it should, or never will
        int failures = 0;
        std::uint64_t since = 0, retry = 0, gone = 0;
        bool told = false;               // the log says that it kept the picture of the game
        bool old = false;                // only a node to give back: its icon goes on under another
        std::vector<std::uint64_t> kit;  // drawn in the game: all places that were made ready for it
        std::uint32_t drawn = 0, changed = 0;  // then what the log knows: Recipe::id and Cover::changed
        bool asked_off = false;
        bool visible = true;             // it and all it is in
        bool tab = false;                // L1 or R1 above the pages of a menu: Recipe::tab_left and tab_right
    };
    bool put_bytes(std::uint64_t address, std::span<const std::uint8_t> bytes);
    template <class T> requires std::is_trivially_copyable_v<T> bool put(std::uint64_t address, const T& value) { return put_bytes(address, {reinterpret_cast<const std::uint8_t*>(&value), sizeof value}); }
    template <class T> bool get(std::uint64_t address, T& value) const { return memory_.read(address, {reinterpret_cast<std::uint8_t*>(&value), sizeof value}); }
    [[nodiscard]] std::uint32_t play_state() const;
    const char* install();  // null: done
    // Other mods use the same place. Whoever is there already is called by us, and is put back at the end. If someone came after us, they
    // call us: then our code stays and does nothing, and the next start uses it again.
    enum class Asleep { None, Again, Unknown };
    Asleep wake();
    void stay_in_place();
    std::optional<std::uint64_t> called_from(std::uint64_t call, std::uint64_t* word) const;
    const char* go_before_the_picture();
    bool leave_the_picture();
    bool uninstall();
    bool get_memory();
    struct Answer { std::uint64_t value = 0, cells[2]{}; std::uint32_t error = 0; };
    std::optional<Answer> call(std::uint64_t function, std::array<std::uint64_t, 6> arguments);  // on the game's thread; empty: no answer
    bool use(const char* way, std::uint64_t size, std::uint64_t at, std::uint32_t error);  // whether this memory will do, and then take it
    bool no_answer_ = false;
    bool learn_text();  // how this game gives text
    void try_letting_go(const Menu& menu, std::uint64_t root, std::uint64_t value);
    // A list of calls for one menu
    std::uint64_t slot();  // 0: none left
    MenuCall& ask(MenuCall::Kind kind, std::uint64_t object, std::uint64_t out, const char* name, std::initializer_list<double> numbers = {}, std::uint64_t value = 0);
    void ask_visible(std::uint64_t object, bool visible);
    void ask_shape(std::uint64_t graphics, std::span<const std::int32_t> shape);
    void let_go(std::uint64_t root, std::uint64_t slot);  // with the next list; the place is free after it
    bool perform(const Menu& menu);
    [[nodiscard]] std::string results() const;  // of the last calls, a digit each: MenuCall::Result
    MenuValue take(std::uint64_t slot);  // and give the place back if the movie does not hold it
    std::optional<double> take_number(std::uint64_t slot);
    [[nodiscard]] std::string text_at(std::uint64_t address) const;
    [[nodiscard]] std::uint64_t node_at(std::uint32_t node) const { return nodes_ + std::uint64_t{node} * sizeof(WatchNode); }

    void find_menus();
    void read_news();
    [[nodiscard]] std::uint32_t new_root();
    void add_icon(std::uint32_t node);
    // Drawing in the game (Cover, Recipe): here is only prepared for it, and noted what was done.
    bool send_recipes();
    void make_ready();
    void collect();  // what was put on since
    void attach(Icon& icon, std::uint64_t cover, const Cover& c);
    void follow(Icon& icon, const Cover& c);
    [[nodiscard]] bool pass_over();
    bool taken_off(Icon& icon);  // asks for it, and is true once it is done
    [[nodiscard]] std::size_t cover_index(std::uint64_t cover) const;
    void tend_icons();
    [[nodiscard]] bool map_shown();
    [[nodiscard]] bool both_triggers() const;
    [[nodiscard]] bool list_shown() const;
    [[nodiscard]] bool shows(std::initializer_list<unsigned> numbers) const;
    void know_menus();
    void know_tabs(std::uint32_t root);
    void number_tab(const Icon& icon);
    // The mouse pointer: a drawing of ours in the root of a menu.
    struct Pointer {
        Menu in;
        std::uint32_t root = 0;
        std::uint64_t shape = 0, graphics = 0, retry = 0, checked = 0;
        int failures = 0;
        bool shown = false;
        double width = 0, height = 0;  // of the menu, in its own numbers
    };
    [[nodiscard]] std::array<double, 2> size_of(const Menu& menu) const;
    bool steady(const Pointer* p);  // the game's side places this one from now on; null: none. True: and it has let go of the last one
    void tend_pointer();
    // The rows of the menus, for clicks: only reads.
    void tend_rows();
    void answer_click(const ClickAt& click);
    void tell_click();
    [[nodiscard]] std::uint32_t pointer_menu(unsigned layer);  // its root; 0: none
    bool make_pointer(Pointer& p);
    void drop_pointers(std::uint32_t root);  // the movie has emptied its values
    std::optional<std::vector<WatchNode>> read_nodes(std::uint32_t* text_form) const;
    [[nodiscard]] std::string kind_of(const WatchNode& node, std::uint32_t text_form) const;  // "?": not known
    void tell_kinds();  // which kinds of objects the menus have, for icons that are still missed
    [[nodiscard]] const ButtonPicture* wanted(const Icon& icon) const;
    enum class Done { Yes, Later, Never };
    Done paint(Icon& icon, const WatchNode& node, const ButtonPicture* picture);
    Done look_again(Icon& icon);  // the game changed the pictures in it
    bool set_cover(Icon& icon, std::int32_t children);
    void drop_cover(Icon& icon);
    void forget(const Icon& icon);  // the movie has emptied its values
    bool put_away(Icon& icon);  // it left the menu: as it was, and nothing of it held any more
    void hide();
    void tell(const std::string& type, const std::string& more = {});

    ChangeableMemory& memory_;
    std::uint64_t image_;
    MenuRows menu_rows_;
    GameFunctions functions_;
    std::vector<std::uint8_t> code_;
    PromptPictures pictures_;
    PromptHost host_;
    std::uint64_t begun_ = 0, code_at_ = 0, box_at_ = 0, arena_ = 0, arena_size_ = 0, next_slot_ = 0, nodes_ = 0;
    std::vector<std::uint64_t> free_, leaving_;
    std::vector<MenuCall> calls_, answers_;
    std::vector<std::uint8_t> names_;
    std::vector<MenuValue> args_;
    std::array<Watch, AgentBox::most_menus> watched_;
    std::uint32_t found_ = 0, roots_ = 1;
    std::vector<Icon> icons_;
    std::vector<bool> covers_;
    bool fast_ = false, recipes_due_ = false;
    std::uint64_t slots_ = 0;  // where the places for values begin
    std::uint32_t half_ = 0, given_ = 0;
    std::vector<std::string> ids_;  // keys by Recipe::id, from 1
    std::map<std::uint64_t, std::vector<std::uint64_t>> kits_;  // by cover: made ready, and not yet part of an icon here
    std::vector<unsigned> begun_with_;
    std::set<std::string> kinds_;            // that the log has
    std::map<std::uint32_t, std::uint64_t> kind_of_;  // node: the object it had when it was asked
    std::uint64_t count_ = 0, told_ = 0, put_away_ = 0;
    std::uint32_t text_form_ = 0;
    std::optional<std::uint64_t> word_before_;  // the game's code where we go before the picture
    std::uint64_t before_ = 0;                          // what was called before us: the game's own function, or another mod
    bool hooked_ = false, stuck_ = false, releases_ = false, asleep_ = false;
    std::optional<std::uint64_t> list_seen_;
    bool list_told_ = false;
    std::array<bool, 2> shop_told_{};  // the last line in the log about it
    bool phone_open_ = false, came_ = false;  // came_: the menus that were there before us are known
    bool map_open_ = false;         // the prompts of the map are on the screen
    std::uint64_t map_looked_ = 0;
    std::optional<std::uint64_t> map_since_;  // since when the screen says otherwise
    std::vector<Pointer> pointers_;
    std::uint32_t pointer_root_ = 0;         // where it is now
    unsigned pointer_layer_ = 0;
    struct Steady { bool on = false; std::uint32_t root = 0;  // root: whose places the game may still use
        double width = 0, height = 0; PointerAt at; std::array<MenuValue, 2> values; } steady_;
    std::uint64_t pointer_moves_ = 0, rounds_ = 0, longest_round_ = 0;
    std::uint64_t rows_next_ = 0, rows_since_ = 0, answered_at_ = 0;
    bool answering_ = false;
    std::string rows_told_;
    std::optional<ClickAt> clicked_;         // the last one that was answered
    ClickAnswer answered_;
    bool click_told_ = true;
    std::string full_;                       // what of the room was taken, for the log
    std::vector<std::uint8_t> was_;          // what was there before our code. Empty: not known, so our code stays
};
}  // namespace kbm::gfx
