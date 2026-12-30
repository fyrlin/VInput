// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A tab of our own in the Settings of GTA VI. docs/INGAME-SETTINGS.md
// This changes the running game, in its memory only: a jump at five places, a little code where the game had code for
// its start, and data in a buffer that is only for crash reports. Other mods with a tab use other places.
#include "kbm/gfx/prompt_keys.hpp"
#include "kbm/gfx/tab_agent.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace kbm::gfx {
struct TabRange { double low = 0, high = 1, step = 1; };
// A row with a range is a slider, any other one a button: Enter opens the page `opens` of the tab (0 is its list), or goes
// back to the row this page was opened from, or is only told (News::pressed).
// `changes`: the label may become another one. Then it has at most 47 letters.
struct TabRow { std::string label, about; double value = 0; std::optional<TabRange> range{}; std::optional<unsigned> opens{}; bool goes_back = false, changes = false; };
// The rows of a page together with its titles have to fit into what the game loads at once (tab_lines).
struct TabGroup { std::string title; std::vector<TabRow> rows; unsigned page = 0; bool changes = false; };
struct TabPage { std::string title; std::vector<TabGroup> groups; };
inline constexpr unsigned tab_nowhere = 0xFD;  // a page that is never shown, for rows that wait
[[nodiscard]] std::size_t tab_lines(const TabPage& page, unsigned number);

class SettingsTab {
public:
    SettingsTab(ChangeableMemory& memory, std::uint64_t image, std::span<const std::uint8_t> code) : memory_(memory), image_(image), code_(code.begin(), code.end()) {}
    // Empty: the tab is there the next time Settings opens. Otherwise why not. Call it once.
    // Only one program at a time may use this: what an earlier one left in this run of the game is taken over.
    std::string install(const TabPage& page);
    // What the player did, from the start.
    struct News {
        std::uint32_t tabs_made = 0, pages_made = 0, other_pages = 0, texts_read = 0, changes = 0, refused = 0;
        std::uint32_t presses = 0, pressed = 0;     // how many buttons, and the row of the last one
        std::uint32_t view = 0;                     // which page is shown
        bool taken = false, waits = false;          // the menu tells our code first; what was sent last has not been taken over yet
        std::optional<std::size_t> selected{};      // on a page below the list: the row the player is at
        std::uint32_t first = 0, end = 0, lines = 0;  // which lines of how many the game has loaded
        bool settled = true;                        // after going to another page they are up to date
        std::vector<double> values;                 // of the sliders
    };
    [[nodiscard]] std::optional<News> news() const;
    // The value of a slider, a row counted through all groups. It shows the next time the page is opened, or shown again with send().
    bool set(std::size_t row, double value);
    // Of a row or a group that `changes`. A new label shows after send(). A new title when its page is opened, so not while it is shown.
    bool label(std::size_t row, const std::string& text);
    bool title(std::size_t group, const std::string& text);
    // The page a row is on, and the row a page leads back to: for the next send() that shows rows.
    bool move(std::size_t row, unsigned page);
    bool opened_from(unsigned page, std::size_t row);
    // The game takes it over with its next picture. `Rows`: a page, or the same one with other rows, if the player is still at `from`.
    struct Rows { unsigned from = 0, page = 0; std::size_t row = 0; };
    bool send(const std::optional<Rows>& rows = {});
    // The game's page "Control Scheme": our texts for the buttons of one situation (SchemeArea). Those without one keep the game's.
    // They show at once, also if the page is open. Empty: all are the game's own. False: not possible (yet), as the game first has to
    // open its Settings once, or someone else has changed that place.
    struct Caption { std::uint32_t situation = 0, place = 0; bool held = false; std::string words; };
    bool captions(const std::vector<Caption>& all, std::uint32_t scheme = 0);
    // What the game asked for last, and what it would have shown itself: how many texts for each button, and the number of the first.
    struct Scheme { std::uint32_t scheme = 0, situation = 0, fills = 0; std::array<std::array<std::uint32_t, 2>, SchemeArea::places> game{}; bool operator==(const Scheme&) const = default;
        std::array<std::vector<std::uint32_t>, SchemeArea::places> there{};  // the numbers that are on the page now: the game's where we have none
    };
    [[nodiscard]] std::optional<Scheme> scheme() const;
    // What that page shows at this moment. Each button shows its texts one after the other.
    struct Controller {
        bool page = false;  // Settings is open at it; otherwise only Settings is open
        std::uint32_t scheme = 0, situation = 0;
        std::array<std::optional<std::uint32_t>, SchemeArea::places> text{};  // which one of ours, in the order they were given; none: one of the game
        bool operator==(const Controller&) const = default;
    };
    [[nodiscard]] std::optional<Controller> controller() const;  // empty: Settings is closed
    // No tab from the next time Settings opens. The other jumps and what they need stay until the game ends, as
    // Settings may be open right now; without the tab they do nothing. False: the tab could not be taken back.
    bool uninstall();
    [[nodiscard]] bool changed() const { return changed_; }  // something was written into the game
    static std::uint32_t checksum(std::span<const std::uint8_t> bytes);  // CRC-32
private:
    enum class Is { Game, Ours, Other };
    using Bytes = std::array<std::uint8_t, 8>;
    struct Way { std::uint64_t at, entry; std::size_t size; Bytes game; };  // the instructions the jump stands for
    static const Way ways[5];  // the last is only for the page of the controller: the tab works without it
    [[nodiscard]] std::uint64_t area() const;  // address of the SchemeArea; 0: none yet
    std::uint32_t half_ = 0, scheme_is_ = 0;  // the half to write next; the scheme the game has been told
    bool has_scheme_ = false, scheme_on_ = false;  // the place for it is ours to use; our texts may be in use
    [[nodiscard]] static Bytes with_jump(const Way& way);
    [[nodiscard]] Is look(const Way& way) const;
    bool set(const Way& way, bool ours);
    std::string make_box(const TabPage& page, TabBox& box);
    ChangeableMemory& memory_;
    std::uint64_t image_;
    std::vector<std::uint8_t> code_;
    template <class T> bool put(std::size_t at, const T& value) { return changed_ && memory_.write(image_ + tab_at::box + at, {reinterpret_cast<const std::uint8_t*>(&value), sizeof value}); }
    std::vector<bool> sliders_;  // of each row
    // Of the places for texts that change: what is there, and when it was last given. A title keeps its place.
    struct Name { std::string is; unsigned given = 0; bool title = false; };
    std::vector<Name> names_;
    std::vector<std::optional<std::size_t>> name_of_, title_of_;  // of each row and group
    unsigned given_ = 0;
    [[nodiscard]] std::optional<std::size_t> place_for(const std::string& name) const;
    bool put_name(std::size_t place, const std::string& name);
    bool changed_ = false;
};
}  // namespace kbm::gfx
