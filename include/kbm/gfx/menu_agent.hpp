// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// What prompt_keys.cpp and the small function it puts into the game (src/gfx/menu_agent.cpp) share.
// The shape of a value and of the five menu functions are facts from gta6-phone-menu 66f2e92
// (src/cave_ipc.h, src/cave_ui.h). No code is copied.
#include <cstddef>
#include <cstdint>

namespace kbm::gfx {
// Where the function goes. The game ran this code once when it started and never again: nothing leads to it but its list of
// what to do at the start, and it calls nothing. The unused end of the code, where it was before, is what other mods use.
// Places: ML6 e876ce5, database/memory_map.json; checked again in the owner's own copy (docs/INGAME-PROMPTS.md).
struct AgentPlace {
    std::uint64_t begin, end;  // from the start of the image
    std::uint32_t check;       // CRC-32 of what the game has there
    [[nodiscard]] constexpr bool has(std::uint64_t at) const { return at >= begin && at < end; }
};
constexpr AgentPlace agent_places[]{{0x08893330, 0x08896980, 0xA0A75CEC}, {0x0673A970, 0x0673D0B0, 0xF39323DD}};

// GFx::Value. With `managed` in the type, the movie keeps a list that runs through the value itself:
// it must then stay where it is, unchanged, for as long as the game runs.
struct MenuValue {
    std::uint64_t link[2]{~std::uint64_t{0}, ~std::uint64_t{0}}, owner = 0;
    std::uint32_t type = 0, pad = 0;
    std::uint64_t value = 0, extra = 0;
    static constexpr std::uint32_t boolean = 2, integer = 3, whole = 4, number = 5, text = 6, managed = 0x40;
};
static_assert(sizeof(MenuValue) == 0x30);

struct MenuCall {
    enum Kind : std::uint32_t { Find, Create, Get, Set, Call };
    enum Result : std::uint32_t { NotRun, True, False, NoObject, SlotInUse };
    std::uint32_t kind = 0, count = 0;
    std::uint64_t object = 0;  // address of a value that holds it
    std::uint64_t out = 0, name = 0, args = 0;
    std::uint32_t result = 0;
    std::uint32_t release = 0;  // 1: out holds an object, which the menu lets go when it writes its answer there
    std::uint64_t needs = 0;  // a value: the call is left out if it holds no object
};
static_assert(sizeof(MenuCall) == 56);

// The game's own picture inside an icon that shows a key: it must stay hidden. The game may turn it on again.
struct Cover {
    static constexpr std::uint32_t most = 14;
    std::uint64_t own[most]{};  // addresses of values; 0: the end
    std::int32_t children = 0;  // how many the icon has, with our key
    std::uint32_t changed = 0;  // set in the game when that is no longer so; for one made ready: how often the game's side has followed it
    // One that is made ready outside and put on in the game, in the pass that finds the icon: so the
    // game's own picture is never seen. `own` then has empty values, which the game's pictures go into.
    // From Ready on, only the function in the game changes it. Over: it did not work, or it was taken off
    // as asked (AgentBox::take_off); then the program outside may use all of it again.
    enum State : std::uint32_t { Free, Ready, Used, Over };
    std::uint64_t shape = 0, graphics = 0;  // addresses of values; 0: the program outside draws this one
    std::uint64_t object = 0;               // the icon it is on
    std::uint32_t node = 0, menu = 0;
    std::uint32_t drawn = 0;                // Recipe::id; 0: the game's own picture shows
    std::uint32_t state = Free;
    std::uint32_t hid = 0, pad = 0;         // bits: which of `own` were hidden for the key. The others were hidden by the game
};
static_assert(sizeof(Cover) == 168);

// The key for a button now, by the number of the button.
struct Recipe {
    static constexpr std::uint32_t most = 64;
    static constexpr std::uint32_t tables = 4;  // one after the other, by KeyTable
    // Numbers no button of the game has, for the L1 and R1 above the pages of a menu. The page with the whole controller has those two
    // buttons again, with other keys. The program outside writes these over the numbers of the game in WatchNode::flags.
    static constexpr std::uint32_t tab_left = 62, tab_right = 63;
    std::uint64_t shape = 0;  // address of the drawing, as in key_shapes.hpp
    std::uint32_t size = 0;   // of it, in numbers
    std::uint32_t id = 0;     // the same for the same key; 0: the game's own picture
};
static_assert(sizeof(Recipe) == 16);

// One object of a menu that is watched. Never moved, as the movie holds the values. Used again only
// once the movie has let go of them.
struct WatchNode {
    enum Flag : std::uint32_t { Gone = 1, Hidden = 2, Skipped = 4, Known = 8, Leaf = 16, Button = 32, Refused = 64, Tried = 256, Tries = 15 * Tried };  // Refused: it keeps the picture of the game; Tried: counts
    static constexpr std::uint32_t number_shift = 16, no_number = 0xffff;  // of a Button, in the upper half of flags
    MenuValue self, text;       // text: what toString says, once it was visible
    std::uint32_t parent = 0, next = 0, flags = 0, depth = 0;
    std::int32_t children = -1;  // when last looked at; -1: look again
    std::uint32_t menu = 0;      // the root of it
    std::uint64_t cover = 0;     // address of a Cover, for an icon that shows a key
};
static_assert(sizeof(WatchNode) == 128);

struct WatchedMenu {
    std::uint64_t object = 0, movie = 0;
    std::uint32_t first = 0, last = 0;  // nodes; first is the root
    std::uint32_t on = 0;               // 1: watched. 2: closed, its nodes can be used again; then 0
    std::uint32_t news = 0;             // goes up with each change
    std::uint32_t passes = 0, live = 0;
    std::uint32_t hidden_again = 0, looks = 0;  // pictures the game had turned on again
    std::uint64_t longest = 0, total = 0, called = 0;  // time stamp counter; called: when the last look began
    std::uint64_t in_time = 0;   // when it was last looked at right before its picture; then the other place need not
    std::uint64_t rest = 0;      // a look that takes long is not repeated before this
    std::uint32_t most = 0;      // so many objects of it are followed; 0: all. So the HUD leaves room for the prompts
    std::uint32_t table = 0;     // a KeyTable: which keys it shows
};
static_assert(sizeof(WatchedMenu) == 96);

// The line of prompts at the bottom of the map, by numbers of icons. It has L3 and R3 next to Square,
// however the map was opened. The page with the controller on it has them too, but also the others.
// L3 and R3 without Square are one prompt, for both at once: the tip for Focus. With both sticks and R2 it is the page with the
// whole controller (Square is not there for the parachute): there the pictures say which button it is, and our texts beside them which key. `Plain` is a table without keys.
struct KeyTable {
    // The time of the alarm goes up and down, but the game shows the directional pad sideways: `Pair` has the right keys for that too.
    enum : std::uint32_t { Now = 0, Map = 1, Pair = 2, Plain = 3, which = 3, Fixed = 4 };  // Fixed: the program outside has chosen
    static constexpr std::uint64_t square = std::uint64_t{1} << 32, l3 = 1u << 16, r3 = 1u << 25;
    static constexpr std::uint64_t sticks = 1u << 17 | 1u << 26, r2 = std::uint64_t{1} << 37;
    static constexpr std::uint64_t alarm = 1u << 10 | 1u << 30 | 1u << 31;  // alone: sleeping, with the time to choose
    static constexpr std::uint64_t others = std::uint64_t{0b11101010} << 32 | 1u << 26 | 1u << 17 | 0b11110000u;  // 33, 35, 37 to 39, 26, 17, 4 to 7
    // R3 depends on the zoom, so one of the two is enough to go on.
    static constexpr std::uint32_t of(std::uint64_t icons, std::uint32_t before) {
        if (before & Fixed) return before;
        // As short as it gets, as there is one byte left: with the numbers of the tables. In words:
        //   others:  Plain if both sticks and R2 are there, or else Now
        //   Square:  Map if L3 is there, or R3 and it was Map before (or Plain, which is on its way out then), or else Now
        //   neither: Pair if L3 and R3 are there, or for the alarm, or else Now
        static_assert(Now == 0 && Map == 1 && Pair == 2 && Plain == 3 && l3 == 1u << 16 && r3 == 1u << 25);
        const auto low = static_cast<std::uint32_t>(icons), high = static_cast<std::uint32_t>(icons >> 32);
        constexpr auto press = static_cast<std::uint32_t>(l3 | r3);
        if (icons & others) return Plain * !(~icons & (sticks | r2));
        if (high & 1) return (low >> 16 | (low >> 25 & before)) & 1;
        return Pair * (!(~low & press) || icons == alarm);
    }
};

// Which places in the game call the function, and which of them comes first after an icon was made.
struct Caller {
    static constexpr std::uint32_t most = 7;
    std::uint64_t from = 0;  // return address
    std::uint32_t calls = 0, found = 0;
    std::uint64_t waited = 0;  // ticks since the call before, all of those that found an icon
};
static_assert(sizeof(Caller) == 24);

struct AgentWords { char visible[16]{"visible"}, children[16]{"numChildren"}, contains[16]{"contains"}, child_at[16]{"getChildAt"}, to_string[16]{"toString"}, root[16]{"root"},
    graphics[16]{"graphics"}, clear[16]{"clear"}, begin_fill[16]{"beginFill"}, move_to[16]{"moveTo"}, line_to[16]{"lineTo"}, end_fill[16]{"endFill"}, add_child[16]{"addChild"}, shape[24]{"flash.display.Shape"}; };
static_assert(sizeof(AgentWords) <= 256);

// Where our mouse pointer is. The program outside only changes the two numbers; the function in the game gives them to
// the pointer with every picture, so that it moves as smoothly as the game itself.
struct PointerList {
    std::uint64_t object = 0, movie = 0;  // the menu it is in
    MenuCall calls[2];                    // set x, set y
    MenuValue at[2];
};

struct AgentBox {
    static constexpr std::uint64_t expected_magic = 0x3459454b4d424bULL;  // "KBMKEY4"
    static constexpr std::uint32_t most_menus = 24;  // 12 to 17 were open at a time
    enum Phase : std::uint32_t { Idle, Asked, Running, Done };
    std::uint64_t magic = 0;
    std::uint64_t original = 0;                      // the game's own function, always called first
    std::uint64_t play = 0;                          // address of the state of the game
    std::uint32_t play_value = 0, inside = 0;        // only then anything is done; threads inside
    std::uint64_t object = 0, movie = 0;             // the menu the calls are for
    std::uint64_t functions[5]{};                    // by Kind
    // One call of a function of the console, on the thread of the game: asking for memory.
    std::uint64_t function = 0, arguments[6]{}, answer = 0;  // function 0: fill arguments[1] bytes from arguments[0] with 0
    std::uint64_t error_of = 0;                      // __error, for what went wrong on that thread
    std::uint64_t cells[2]{};                        // for functions that answer through a pointer
    std::uint32_t error = 0, function_phase = 0;
    std::uint32_t phase = 0, spare = 0;
    std::uint64_t calls = 0;                         // address of the list
    std::uint32_t count = 0, seen = 0;               // how often the game came by
    // Watching
    std::uint64_t words = 0, nodes = 0, scratch = 0;  // scratch: a value for answers that the movie does not hold
    std::uint32_t scratch_left = 0, watching = 0;
    std::uint32_t used = 0, capacity = 0;             // nodes; the first is never used
    std::uint32_t text_form = 0;                      // 0: not known, nothing is watched. 1: text, 2: pointer to text
    std::uint32_t full = 0;
    // Icons that were found, in a ring. The reader says how far it came; until then none is lost.
    static constexpr std::uint32_t ring = 128, most_let_go = 16;
    std::uint64_t found = 0;                          // address of node numbers
    std::uint32_t found_count = 0, found_read = 0;
    // Using nodes again: only after it was seen that a menu lets go of a value (try_letting_go).
    std::uint32_t may_release = 0, still_held = 0;
    std::uint32_t free_head = 0, freed = 0, reused = 0, pad = 0;
    std::uint32_t let_go[most_let_go]{};              // icons that are no longer needed; 0 once done
    // Drawing in the game. The table is exchanged as a whole, so all icons change in one pass.
    static constexpr std::uint32_t most_ready = 32, most_dressed = 20;  // the last: in one pass
    static constexpr std::uint32_t most_switched = 40, most_off = 8;
    std::uint64_t take_off[most_off]{};               // addresses of covers whose icon was taken away; emptied when looked at
    std::uint64_t recipes = 0;                        // address of Recipe[Recipe::tables][Recipe::most]; 0: the program outside draws
    std::uint64_t covers = 0, ready = 0;              // all of them, and a ring of addresses of those that are ready
    std::uint32_t cover_count = 0;
    std::uint32_t hold = 0;                           // 1: the table is for what is about to open. Icons with a key keep it, new ones go by the table
    std::uint32_t ready_given = 0, ready_taken = 0;
    std::uint32_t dressed = 0, switched = 0, refused = 0, this_pass = 0;
    // The second place: the game moves a menu on, and hands its picture to the renderer right after.
    static constexpr std::uint64_t second_entry = 32;  // where the code for it starts
    static constexpr std::uint32_t most_looks = 4;     // for one picture, when one look was not enough
    std::uint64_t advance = 0;                         // the game's own function there
    std::uint32_t more = 0, too_busy = 0;              // the last look left something; how often another thread was in the way
    std::uint64_t menus = 0;                           // address of WatchedMenu[most_menus]
    Caller callers[Caller::most];
    std::uint64_t pointer = 0;                         // address of a PointerList; 0: none
    std::uint64_t left = 0;                            // 1: nobody calls it any more. Only for the next start (PromptKeys::wake)
};
static_assert(sizeof(AgentBox) % 8 == 0 && sizeof(AgentBox) <= 1536);
}  // namespace kbm::gfx
