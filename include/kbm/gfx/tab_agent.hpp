// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A tab of our own in the Settings of GTA VI: what the function in the game (src/gfx/tab_agent.cpp) and the program
// outside (src/gfx/settings_tab.cpp) share. docs/INGAME-SETTINGS.md
// How the game keeps its tabs, groups and rows was learned from ML6 `e876ce5` (MIT, ClumsyPandal1): facts only,
// checked in the owner's own copy of 01.002.001. The code here is written anew, and comes in at other places.
#include <cstddef>
#include <cstdint>

namespace kbm::gfx {
// All from the start of the game's image. The two free places lie at a fixed distance from each other.
namespace tab_at {
constexpr std::uint64_t code = 0x0860FEA0, code_end = 0x08610C80;  // ran once when the game started, never again
constexpr std::uint32_t code_check = 0xE55D6AA1;                   // CRC-32 of what the game has there
constexpr std::uint64_t box = 0x0E0E4000, box_end = 0x0E0E7570;    // end of a buffer that is only for crash reports
}

struct GameText { std::uint64_t table = 0, text = 0; };  // what the game's own search for a text gives back

struct SettingsRow {  // a button
    std::uint64_t main = 0, second = 0, third = 0;  // tables of functions
    std::uint32_t order = 0, label = 0;             // the higher, the further up
    std::uint32_t about = 0, unused_24 = 0;
    std::uint64_t unused_28 = 0;
    std::uint32_t unused_30 = 0, widget = 0;
    std::uint8_t disabled = 0, enabled = 1, unused_3a[6]{};
    std::uint64_t number = 0;                       // what it sends when it is pressed
    std::uint64_t rest[9]{};
};
static_assert(sizeof(SettingsRow) == 0x90 && offsetof(SettingsRow, order) == 0x18 && offsetof(SettingsRow, label) == 0x1C &&
              offsetof(SettingsRow, about) == 0x20 && offsetof(SettingsRow, widget) == 0x34 && offsetof(SettingsRow, disabled) == 0x38 &&
              offsetof(SettingsRow, number) == 0x40);

struct SettingsSlider {  // a number to move left and right. It begins as the button does
    std::uint64_t main = 0, second = 0, third = 0;
    std::uint32_t order = 0, label = 0;
    std::uint32_t about = 0, unused_24 = 0;
    std::uint64_t unused_28 = 0;
    std::uint32_t unused_30 = 0, widget = 0;
    std::uint8_t disabled = 0, enabled = 1, unused_3a[6]{};
    std::uint64_t unused_40 = 0, property = 1, unused_50 = 0;
    std::uint32_t list = 0, unused_5c = 0;
    std::uint64_t listener = 0;
    float value = 0, low = 0, high = 0, step = 0;
    float from_low = 0, range = 0;                  // value - low, high - low: for the bar
    std::uint64_t unused_80[2]{};
};
static_assert(sizeof(SettingsSlider) == 0x90 && offsetof(SettingsSlider, enabled) == 0x39 && offsetof(SettingsSlider, property) == 0x48 && offsetof(SettingsSlider, list) == 0x58 &&
              offsetof(SettingsSlider, listener) == 0x60 && offsetof(SettingsSlider, value) == 0x68 && offsetof(SettingsSlider, range) == 0x7C);
union TabRowInGame {
    TabRowInGame() : one() {}
    SettingsRow one;
    SettingsSlider slider;
};

// The page "Control Scheme" of the game shows up to five texts in turn for each button of the controller, for one of eight
// situations. In place of the game's own we can give it ours, by numbers of texts that only we have.
struct SchemeUse {
    static constexpr std::uint32_t most = 5;
    struct Text { std::uint32_t number = 0, held = 0; };  // as the game keeps them
    std::uint32_t count = 0;  // 0: the game's own
    Text text[most];
};
struct SchemeArea {  // in memory the game gave. Of the two halves one is used, and the other is free to be written
    static constexpr std::uint32_t places = 18, situations = 8, most_texts = 128, words_size = 32;
    GameText text[2][most_texts];
    char words[2][most_texts][words_size];
    SchemeUse use[2][situations][places];
    std::uint32_t scheme, situation, fills;  // what the game asked for last
    std::uint32_t game[places][2];           // the game's own then: how many, and the first
};
static_assert(offsetof(SchemeArea, words) == 4096);

struct TabBox {
    static constexpr std::uint64_t expected_magic = 0x38424154'4d424bULL;  // "KBMTAB8"
    static constexpr std::uint32_t slider_widget = 0x80F3187A, button_widget = 0xB45C2D5A;  // as on the game's own pages
    static constexpr std::uint32_t most_rows = 96, most_groups = 16, most_sliders = 4, words_size = 2304;
    // Texts that stay, and behind them those that change. Each of these has a place of its own.
    static constexpr std::uint32_t most_fixed = 64, most_names = 88, most_texts = most_fixed + most_names, name_size = 48;
    // Our texts, the page and the buttons: numbers no other mod read so far uses. The game's own are hashes, spread over all 32 bits.
    static constexpr std::uint32_t first_text = 0x4B4D5400, page = 0x4B4D54F0, link = 0x4B4D54F1, first_button = 0x4B4D5600, first_caption = 0x4B4D5800;
    static constexpr std::uint32_t scheme_page = 0x1B243ADF;
    static constexpr std::uint32_t circle = 0x37418674;  // what is looked up when the player goes back; seen on the console
    // The game loads no more lines of a page as a whole. A title takes one, and there is one more above each but the first.
    static constexpr std::uint32_t most_lines = 17;
    struct Group { std::uint32_t title = 0, first = 0, count = 0, unused = 0; };
    enum Kind : std::uint8_t { Slider, Button };
    // All rows are on one page of the game, and it shows those of one view: 0 is the list, the others are pages below it.
    // `from` belongs to the view of this number: the row it was opened from.
    struct More { std::uint8_t view = 0, opens = stays, from = 0, unused = 0; };
    static constexpr std::uint8_t stays = 0xFF, goes_back = 0xFE;  // else a view
    // What the program outside wants. The game takes `label` and `view` over when `go` says so.
    struct Wanted { std::uint32_t label = 0, about = 0; std::uint8_t kind = Button, slider = 0, view = 0, unused = 0; };
    struct Limits { float low = 0, high = 0, step = 0; };
    // 0: nothing new. Else there are new labels, and if `rows` is set, other rows as well: they are shown if the player is
    // still at view `from`.
    struct Go {
        static constexpr std::uint32_t labels = 1, rows = 3;
        static constexpr std::uint32_t to(std::uint32_t from, std::uint32_t view, std::uint32_t row) { return rows | from << 8 | view << 16 | row << 24; }
    };

    std::uint64_t magic = 0;
    std::uint32_t on = 0;                    // 1: the tab is added when Settings opens
    std::uint32_t title = 0;                 // of the tab
    std::uint32_t rows = 0, groups = 0;
    // What happened, for the program outside
    std::uint32_t tabs_made = 0, pages_made = 0, other_pages = 0, texts_read = 0, changes = 0, refused = 0;
    std::uint32_t pressed = 0;               // the last button: its row, and from bit 8 on how many there were
    std::uint32_t go = 0;
    std::uint64_t place = 0;                 // most_rows of TabRowInGame, and behind them a SchemeArea: memory the game gave, as there is not enough free in its image. It is never given back
    std::uint32_t value[most_rows]{};        // of a slider: the bits of a float
    std::uint32_t view = 0, menu_taken = 0;  // what is shown; the menu tells us first
    std::uint32_t new_lines = 0, unused = 0; // 1: other rows are shown, and the game has not loaded all of them yet
    std::uint64_t menu = 0, menu_pictures = 0, menu_closes = 0;  // the open Settings, and the game's own functions
    More more[most_rows];
    Wanted wanted[most_rows];
    Group group[most_groups];
    Limits limits[most_sliders];
    std::uint64_t second[8]{}, third[12]{}, slider[19]{}, slider_listener[5]{}, button[18]{}, menu_table[34]{};  // copies of the game's tables, from 16 bytes before
    GameText text[most_texts];
    char words[words_size]{};
    char names[most_names][name_size]{};
    std::uint32_t scheme = 0;                // the half of SchemeArea that counts, plus one; 0: the page is the game's own
    std::uint32_t scheme_is = 0;             // only for this controller scheme of the game
    std::uint32_t scheme_anew = 0;           // 1: if the page is open, the game fills it again
};
static_assert(sizeof(TabBox) <= tab_at::box_end - tab_at::box && TabBox::most_rows < TabBox::goes_back);

// The ways into the function in the game, from its start.
struct TabEntry { static constexpr std::uint64_t tabs = 0, rows = 32, text = 80, slider = 144, slider_listener = 160, there = 176, menu_pictures = 192, menu_closes = 208, way_out = 224, scheme = 256, last = scheme; };
}  // namespace kbm::gfx
