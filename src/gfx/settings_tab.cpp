// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/settings_tab.hpp"
#include <algorithm>
#include <bit>
#include <cstring>
#include <map>
#include <memory>
#include <utility>

namespace kbm::gfx {
namespace {
constexpr std::uint64_t image_code_end = 0x08F692DC;
// Tables of functions of the game's own rows (the first of its switch), and a function that does nothing.
constexpr std::uint64_t main_table = 0x0A31EA48, second_table = 0x0A0DD990, third_table = 0x0A0DD9D0, text_table = 0x0A3B7D20;
constexpr std::uint64_t slider_table = 0x0A0E0E30, slider_listener_table = 0x0A0E0ED0;
constexpr std::uint64_t does_nothing = 0x000012D0;
constexpr std::uint64_t button_table = 0x0A31EE68, menu_table = 0x0A0C5038;
constexpr std::size_t menu_pictures = 20, menu_closes = 13;
constexpr std::size_t jump_size = 5;
std::uint32_t bits(double value) { return std::bit_cast<std::uint32_t>(static_cast<float>(value)); }
constexpr std::uint32_t name_text(std::size_t place) { return TabBox::first_text + TabBox::most_fixed + static_cast<std::uint32_t>(place); }
}  // namespace

std::size_t tab_lines(const TabPage& page, unsigned number) {
    std::size_t lines = 0;
    for (const auto& g : page.groups) if (g.page == number) lines += g.rows.size() + 2;
    return lines ? lines - 1 : 0;
}

// Where the game's list of tabs is complete, where the rows of a page are about to be sorted, where a text is looked up,
// where a screen looks for a way out, and where the texts for a button of the controller are together. The jump lies within 8 aligned bytes, so the game sees all of it or nothing.
const SettingsTab::Way SettingsTab::ways[5]{
    {0x051D2513, TabEntry::tabs, 7, {0x48, 0x8D, 0x05, 0x86, 0xBC, 0x0E, 0x00}},
    {0x052BF088, TabEntry::rows, 7, {0x48, 0xC1, 0xE6, 0x05, 0x48, 0x01, 0xFE}},
    {0x01F6B351, TabEntry::text, 6, {0x49, 0x89, 0xCF, 0x49, 0x89, 0xFE}},
    {0x08CFCAA0, TabEntry::way_out, 6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56}},
    {0x052B3FF2, TabEntry::scheme, 8, {0x48, 0x8D, 0x75, 0xA8, 0x48, 0xC1, 0xE2, 0x03}},
};

std::uint32_t SettingsTab::checksum(std::span<const std::uint8_t> bytes) {
    std::uint32_t v = ~0u;
    for (const auto b : bytes) {
        v ^= b;
        for (int i = 0; i < 8; ++i) v = v >> 1 ^ (v & 1 ? 0xEDB88320u : 0u);
    }
    return ~v;
}
SettingsTab::Bytes SettingsTab::with_jump(const Way& way) {
    auto bytes = way.game;
    const auto far = static_cast<std::int32_t>(static_cast<std::int64_t>(tab_at::code + way.entry) - static_cast<std::int64_t>(way.at + jump_size));
    bytes[0] = 0xE9;
    std::memcpy(bytes.data() + 1, &far, 4);
    return bytes;
}
SettingsTab::Is SettingsTab::look(const Way& way) const {
    Bytes now{};
    if (!memory_.read(image_ + way.at, std::span(now).first(way.size))) return Is::Other;
    return now == way.game ? Is::Game : now == with_jump(way) ? Is::Ours : Is::Other;
}
bool SettingsTab::set(const Way& way, bool ours) {
    const auto word_at = way.at & ~std::uint64_t{7};
    static_assert(sizeof(std::uint64_t) == 8);
    std::array<std::uint8_t, 8> word;
    if (!memory_.read(image_ + word_at, word)) return false;
    const auto bytes = ours ? with_jump(way) : way.game;
    std::copy_n(bytes.begin(), jump_size, word.begin() + static_cast<std::ptrdiff_t>(way.at - word_at));
    return memory_.write(image_ + word_at, word) && look(way) == (ours ? Is::Ours : Is::Game);
}

std::string SettingsTab::make_box(const TabPage& page, TabBox& box) {
    std::size_t words = 0;
    std::uint32_t texts = 0;
    bool fits = true;
    std::map<std::string, std::uint32_t> known;
    const auto text = [&](const std::string& s) -> std::uint32_t {
        if (const auto it = known.find(s); it != known.end()) return it->second;
        if (texts == TabBox::most_fixed || s.size() + 1 > TabBox::words_size - words) { fits = false; return 0; }
        std::memcpy(box.words + words, s.c_str(), s.size() + 1);
        box.text[texts] = {image_ + text_table, image_ + tab_at::box + offsetof(TabBox, words) + words};
        words += s.size() + 1;
        return known[s] = TabBox::first_text + texts++;
    };
    const auto table = [&](std::uint64_t from, std::span<std::uint64_t> into) {
        // The two values in front belong to it. A table has functions of the game and nothing else.
        if (!memory_.read(image_ + from - 16, {reinterpret_cast<std::uint8_t*>(into.data()), into.size_bytes()})) return false;
        return std::all_of(into.begin() + 2, into.end(), [&](auto v) { return v >= image_ && v < image_ + image_code_end; });
    };
    std::uint64_t plain[2 + 17]{};  // the game's switch, only to look at
    if (!table(main_table, plain) || !table(second_table, box.second) || !table(third_table, box.third) || !table(slider_table, box.slider) ||
        !table(slider_listener_table, box.slider_listener) || !table(button_table, box.button) || !table(menu_table, box.menu_table)) return "other_version";
    const auto code = image_ + tab_at::code;
    std::copy_n(plain + 2 + 4, 4, box.slider + 2 + 4);  // what kind it is: a plain row, as Restore Default asks the others for the game's setting
    for (auto* t : {box.slider, box.button}) {
        t[2 + 14] = code + TabEntry::there;  // is it there
        t[2 + 15] = image_ + does_nothing;   // read the value again
    }
    box.slider[2 + 13] = image_ + does_nothing;  // read the limits again
    box.second[2 + 1] = box.third[2 + 1] = box.slider[2 + 1] = box.slider_listener[2 + 1] = box.button[2 + 1] = image_ + does_nothing;  // giving it back: it is not the game's
    box.slider[2 + 16] = code + TabEntry::slider;  // it was changed
    box.slider_listener[2 + 2] = code + TabEntry::slider_listener;

    box.menu_pictures = std::exchange(box.menu_table[2 + menu_pictures], code + TabEntry::menu_pictures);
    box.menu_closes = std::exchange(box.menu_table[2 + menu_closes], code + TabEntry::menu_closes);

    for (std::uint32_t i = 0; i < TabBox::most_names; ++i) box.text[TabBox::most_fixed + i] = {image_ + text_table, image_ + tab_at::box + offsetof(TabBox, names) + i * TabBox::name_size};
    names_.assign(TabBox::most_names, {});
    // A text that will change. A title must stay alone in its place, as that is written anew.
    const auto changing = [&](const std::string& s, bool title) -> std::optional<std::size_t> {
        const auto at = title ? place_for({}) : place_for(s);
        if (!at || s.size() >= TabBox::name_size) { fits = false; return {}; }
        names_[*at] = {s, ++given_, title};
        std::memcpy(box.names[*at], s.c_str(), s.size() + 1);
        return at;
    };
    std::uint32_t sliders = 0;
    box.magic = TabBox::expected_magic;
    box.on = 1;
    box.title = text(page.title);
    for (const auto& g : page.groups) {
        if (box.groups == TabBox::most_groups || g.rows.empty() || g.rows.size() > TabBox::most_rows - box.rows || (g.page >= TabBox::most_rows && g.page != tab_nowhere) ||
            tab_lines(page, g.page) > TabBox::most_lines) return "too_much";
        title_of_.push_back(g.changes ? changing(g.title, true) : std::nullopt);
        if (!fits) return "too_much";
        box.group[box.groups++] = {g.changes ? name_text(*title_of_.back()) : text(g.title), box.rows, static_cast<std::uint32_t>(g.rows.size()), 0};
        for (const auto& r : g.rows) {
            auto& row = box.wanted[box.rows];
            name_of_.push_back(r.changes ? changing(r.label, false) : std::nullopt);
            if (!fits || (r.opens && *r.opens >= TabBox::most_rows)) return "too_much";
            row.label = r.changes ? name_text(*name_of_.back()) : text(r.label);
            row.about = text(r.about);
            row.view = static_cast<std::uint8_t>(g.page);
            box.more[box.rows] = {row.view, r.goes_back ? TabBox::goes_back : static_cast<std::uint8_t>(r.opens.value_or(TabBox::stays)), 0, 0};
            if (r.range) {
                if (sliders == TabBox::most_sliders) return "too_much";
                row.kind = TabBox::Slider;
                row.slider = static_cast<std::uint8_t>(sliders);
                box.limits[sliders++] = {static_cast<float>(r.range->low), static_cast<float>(r.range->high), static_cast<float>(r.range->step)};
                box.value[box.rows] = bits(r.value);
            }
            sliders_.push_back(r.range.has_value());
            ++box.rows;
        }
    }
    return !fits || !box.groups ? "too_much" : "";
}
// Where the text is already, or a place nobody uses, the one that has been free for longest: the game may still show what was there.
std::optional<std::size_t> SettingsTab::place_for(const std::string& name) const {
    if (name.size() >= TabBox::name_size) return {};
    std::optional<std::size_t> best;
    for (std::size_t i = 0; i < names_.size(); ++i) {
        if (names_[i].title) continue;
        if (names_[i].given && !name.empty() && names_[i].is == name) return i;
        if (std::find(name_of_.begin(), name_of_.end(), i) == name_of_.end() && (!best || names_[i].given < names_[*best].given)) best = i;
    }
    return best;
}
bool SettingsTab::put_name(std::size_t place, const std::string& name) {
    std::array<char, TabBox::name_size> bytes{};
    std::memcpy(bytes.data(), name.data(), name.size());
    const bool title = names_[place].title;
    names_[place] = {{}, names_[place].given, title};  // if this fails, nobody knows what is there
    if (!put(offsetof(TabBox, names) + place * TabBox::name_size, bytes)) return false;
    names_[place] = {name, ++given_, title};
    return true;
}

std::string SettingsTab::install(const TabPage& page) {
    const auto box = std::make_unique<TabBox>();
    if (auto why = make_box(page, *box); !why.empty()) return why;
    const auto code_at = image_ + tab_at::code, box_at = image_ + tab_at::box;
    if (code_.size() <= TabEntry::last || code_.size() > tab_at::code_end - tab_at::code) return "bad_code";

    std::vector<std::uint8_t> there(tab_at::code_end - tab_at::code), data(tab_at::box_end - tab_at::box);
    if (!memory_.read(code_at, there) || !memory_.read(box_at, data)) return "unreadable";
    // Left by ourselves in this run of the game: used again only if it is the very same, as the game may still use it.
    std::uint64_t magic;
    std::memcpy(&magic, data.data(), sizeof magic);
    const bool left = magic == TabBox::expected_magic;
    if (left && !std::equal(code_.begin(), code_.end(), there.begin())) return "restart_game";
    if (!left && checksum(there) != tab_at::code_check) return "code_taken";
    if (!left && std::any_of(data.begin(), data.end(), [](auto b) { return b != 0; })) return "data_taken";
    for (const auto& way : ways) if (const auto is = look(way); is == Is::Other || (is == Is::Ours && !left)) {
        if (&way != &ways[4]) return "place_taken";
        has_scheme_ = false;
    } else has_scheme_ = true;  // the last one decides

    const std::span bytes(reinterpret_cast<const std::uint8_t*>(box.get()), sizeof *box);
    std::vector<std::uint8_t> check(code_.size()), box_check(sizeof *box);
    changed_ = true;
    half_ = scheme_is_ = 0;
    scheme_on_ = false;
    // Rows the game may still have from before lie in memory of its own, which is used again.
    if (left) std::memcpy(&box->place, data.data() + offsetof(TabBox, place), sizeof box->place);
    bool ok = left || memory_.write(code_at, code_);
    ok = ok && memory_.write(box_at, bytes);
    ok = ok && memory_.read(code_at, check) && check == code_ && memory_.read(box_at, box_check) && std::equal(bytes.begin(), bytes.end(), box_check.begin());
    // The way to the tab comes last: whoever sees the tab finds its rows and texts.
    for (const auto* way : {&ways[3], &ways[2], &ways[1], &ways[0]}) ok = ok && (look(*way) == Is::Ours || set(*way, true));
    if (ok) {
        has_scheme_ = has_scheme_ && (look(ways[4]) == Is::Ours || set(ways[4], true));
        return "";
    }
    uninstall();
    return "write_failed";
}
std::optional<SettingsTab::News> SettingsTab::news() const {
    // Only the front part, as this is asked for often.
    constexpr auto size = offsetof(TabBox, wanted);
    alignas(TabBox) std::array<std::uint8_t, size> front;
    if (!memory_.read(image_ + tab_at::box, front)) return {};
    const auto word = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, front.data() + at, sizeof v); return v; };
    const auto two = [&](std::size_t at) { std::uint64_t v; std::memcpy(&v, front.data() + at, sizeof v); return v; };
    if (two(offsetof(TabBox, magic)) != TabBox::expected_magic) return {};
    News n;
    n.tabs_made = word(offsetof(TabBox, tabs_made));
    n.pages_made = word(offsetof(TabBox, pages_made));
    n.other_pages = word(offsetof(TabBox, other_pages));
    n.texts_read = word(offsetof(TabBox, texts_read));
    n.changes = word(offsetof(TabBox, changes));
    n.refused = word(offsetof(TabBox, refused));
    n.presses = word(offsetof(TabBox, pressed)) >> 8;
    n.pressed = word(offsetof(TabBox, pressed)) & 0xFF;
    n.view = word(offsetof(TabBox, view));
    n.taken = word(offsetof(TabBox, menu_taken)) != 0;
    n.waits = word(offsetof(TabBox, go)) != 0;
    n.settled = word(offsetof(TabBox, new_lines)) == 0;
    for (std::size_t i = 0; i < sliders_.size(); ++i) if (sliders_[i]) n.values.push_back(double{std::bit_cast<float>(word(offsetof(TabBox, value) + 4 * i))});
    if (!n.view) return n;  // in the list nobody asks
    const auto menu = two(offsetof(TabBox, menu));
    std::array<std::uint32_t, 5> block;  // the first line loaded, the end, two more, and how many there are
    if (menu && memory_.read(menu + 0xFD0 + 0x118, {reinterpret_cast<std::uint8_t*>(block.data()), sizeof block})) n.first = block[0], n.end = block[1], n.lines = block[4];
    std::uint32_t selected;  // among the rows that are shown: as the game has them, not as they were wanted last
    if (menu && memory_.read(menu + 0x1B40, {reinterpret_cast<std::uint8_t*>(&selected), sizeof selected}))
        for (std::size_t i = 0; i < sliders_.size() && !n.selected; ++i) if (front[offsetof(TabBox, more) + i * sizeof(TabBox::More) + offsetof(TabBox::More, view)] == n.view && !selected--) n.selected = i;
    return n;
}
bool SettingsTab::set(std::size_t row, double value) {
    if (row >= sliders_.size() || !sliders_[row] || !put(offsetof(TabBox, value) + 4 * row, bits(value))) return false;
    // The game takes that over when it makes the rows. Once they are made, the slider has a value of its own.
    std::uint64_t place = 0;
    float low = 0;
    const auto field = [&](std::size_t at, auto& into) { return memory_.read(place + row * sizeof(TabRowInGame) + at, {reinterpret_cast<std::uint8_t*>(&into), sizeof into}); };
    const auto write = [&](std::size_t at, float is) { return memory_.write(place + row * sizeof(TabRowInGame) + at, {reinterpret_cast<const std::uint8_t*>(&is), sizeof is}); };
    std::uint32_t widget = 0;
    if (!memory_.read(image_ + tab_at::box + offsetof(TabBox, place), {reinterpret_cast<std::uint8_t*>(&place), sizeof place}) || !place) return true;
    if (!field(offsetof(SettingsSlider, widget), widget) || widget != TabBox::slider_widget || !field(offsetof(SettingsSlider, low), low)) return true;
    const auto is = static_cast<float>(value);
    return write(offsetof(SettingsSlider, value), is) && write(offsetof(SettingsSlider, from_low), is - low);
}
bool SettingsTab::label(std::size_t row, const std::string& text) {
    if (!changed_ || row >= name_of_.size() || !name_of_[row]) return false;
    const auto at = place_for(text);
    if (!at || (names_[*at].is != text && !put_name(*at, text))) return false;
    names_[*at].given = ++given_;
    if (!put(offsetof(TabBox, wanted) + row * sizeof(TabBox::Wanted) + offsetof(TabBox::Wanted, label), name_text(*at))) return false;
    name_of_[row] = at;
    return true;
}
bool SettingsTab::title(std::size_t group, const std::string& text) {
    return changed_ && group < title_of_.size() && title_of_[group] && text.size() < TabBox::name_size && put_name(*title_of_[group], text);
}
bool SettingsTab::move(std::size_t row, unsigned page) {
    return row < sliders_.size() && put(offsetof(TabBox, wanted) + row * sizeof(TabBox::Wanted) + offsetof(TabBox::Wanted, view), static_cast<std::uint8_t>(page));
}
bool SettingsTab::opened_from(unsigned page, std::size_t row) {
    return page < TabBox::most_rows && row < sliders_.size() && put(offsetof(TabBox, more) + page * sizeof(TabBox::More) + offsetof(TabBox::More, from), static_cast<std::uint8_t>(row));
}
bool SettingsTab::send(const std::optional<Rows>& rows) {
    return put(offsetof(TabBox, go), rows ? TabBox::Go::to(rows->from, rows->page, static_cast<std::uint32_t>(rows->row)) : TabBox::Go::labels);
}
std::uint64_t SettingsTab::area() const {
    std::uint64_t place = 0;
    if (!changed_ || !has_scheme_ || !memory_.read(image_ + tab_at::box + offsetof(TabBox, place), {reinterpret_cast<std::uint8_t*>(&place), sizeof place}) || !place) return 0;
    return place + sizeof(TabRowInGame) * TabBox::most_rows;
}
bool SettingsTab::captions(const std::vector<Caption>& all, std::uint32_t scheme) {
    const auto to = area();
    if (!to) return false;
    const auto write = [&](std::size_t at, const auto& what) { return memory_.write(to + at, {reinterpret_cast<const std::uint8_t*>(&what), sizeof what}); };
    std::uint32_t on = 0;
    if (!all.empty()) {
        const auto it = std::make_unique<SchemeArea>();  // only one half of it is written
        std::map<std::string, std::uint32_t> known;
        for (const auto& c : all) {
            if (c.situation >= SchemeArea::situations || c.place >= SchemeArea::places || c.words.empty() || c.words.size() >= SchemeArea::words_size) return false;
            auto& use = it->use[half_][c.situation][c.place];
            const auto [text, fresh] = known.try_emplace(c.words, static_cast<std::uint32_t>(known.size()));
            if (use.count == SchemeUse::most || text->second >= SchemeArea::most_texts) return false;
            const auto n = text->second;
            if (fresh) {
                std::memcpy(it->words[half_][n], c.words.c_str(), c.words.size() + 1);
                it->text[half_][n] = {image_ + text_table, to + offsetof(SchemeArea, words) + (half_ * SchemeArea::most_texts + n) * SchemeArea::words_size};
            }
            use.text[use.count++] = {TabBox::first_caption + half_ * SchemeArea::most_texts + n, c.held};
        }
        // The other half is still used, and the game may show its texts.
        if (!write(offsetof(SchemeArea, words) + half_ * sizeof it->words[0], it->words[half_]) || !write(offsetof(SchemeArea, text) + half_ * sizeof it->text[0], it->text[half_]) ||
            !write(offsetof(SchemeArea, use) + half_ * sizeof it->use[0], it->use[half_])) return false;
        on = half_ + 1;
    }
    // Texts are never there for a scheme they are not for, also if one of these fails.
    if (on && scheme != scheme_is_) {
        if (!put(offsetof(TabBox, scheme), std::uint32_t{0}) || !put(offsetof(TabBox, scheme_is), scheme)) return false;
        scheme_is_ = scheme;
    }
    scheme_on_ = scheme_on_ || on;
    if (!put(offsetof(TabBox, scheme), on)) return false;
    scheme_on_ = on != 0;
    if (on) half_ ^= 1;
    return put(offsetof(TabBox, scheme_anew), std::uint32_t{1});
}
std::optional<SettingsTab::Scheme> SettingsTab::scheme() const {
    const auto from = area();
    Scheme s;
    std::array<std::uint32_t, 3 + 2 * SchemeArea::places> all;
    static_assert(offsetof(SchemeArea, game) == offsetof(SchemeArea, scheme) + 12);
    if (!from || !memory_.read(from + offsetof(SchemeArea, scheme), {reinterpret_cast<std::uint8_t*>(all.data()), sizeof all}) || !all[2]) return {};
    s.scheme = all[0], s.situation = all[1], s.fills = all[2];
    for (std::size_t i = 0; i < SchemeArea::places; ++i) s.game[i] = {all[3 + 2 * i], all[4 + 2 * i]};
    std::uint64_t menu = 0;
    if (!memory_.read(image_ + tab_at::box + offsetof(TabBox, menu), {reinterpret_cast<std::uint8_t*>(&menu), sizeof menu}) || !menu) return s;
    std::array<std::array<std::uint32_t, 15>, SchemeArea::places> page;  // each: its size, how many, the pairs, and more
    static_assert(sizeof page == 0x3C * SchemeArea::places);
    if (memory_.read(menu + 0x1518, {reinterpret_cast<std::uint8_t*>(page.data()), sizeof page}))
        for (std::size_t i = 0; i < page.size(); ++i) for (std::uint32_t k = 0; k < page[i][1] && k < SchemeUse::most; ++k) s.there[i].push_back(page[i][2 + 2 * k]);
    return s;
}
std::optional<SettingsTab::Controller> SettingsTab::controller() const {
    // In the game's menu, as in tab_agent.cpp.
    constexpr std::uint64_t state = 0x22, page_number = 0xFD0 + 0x22C, page_at = 0x1518, place_size = 0x3C, scheme_at = 0x438;
    const auto get = [&](std::uint64_t at, auto& into) { return memory_.read(at, {reinterpret_cast<std::uint8_t*>(&into), sizeof into}); };
    std::uint64_t menu = 0;
    std::uint8_t is = 0;
    std::uint32_t number = 0;
    if (!area() || !get(image_ + tab_at::box + offsetof(TabBox, menu), menu) || !menu || !get(menu + state, is) || is != 2 || !get(menu + page_number, number)) return {};
    Controller c;
    c.page = number == TabBox::scheme_page;
    if (!c.page) return c;
    std::array<std::uint32_t, scheme_at / 4 + 2> all;
    static_assert(place_size * SchemeArea::places == scheme_at);
    if (!get(menu + page_at, all)) return {};
    c.scheme = all[scheme_at / 4], c.situation = all[scheme_at / 4 + 1];
    for (std::size_t i = 0; i < SchemeArea::places; ++i) {
        const std::span<const std::uint32_t> place(all.data() + i * place_size / 4, place_size / 4);  // its size, how many, for each its number and one more, and at 0x30 the one it shows
        const auto shown = place[12];
        if (shown < TabBox::first_caption || shown >= TabBox::first_caption + 2 * SchemeArea::most_texts) continue;
        for (std::uint32_t k = 0; k < place[1] && k < SchemeUse::most; ++k) if (place[2 + 2 * k] == shown) { c.text[i] = k; break; }
    }
    return c;
}
bool SettingsTab::uninstall() {
    if (!changed_) return true;
    const bool given_back = !scheme_on_ || captions({});  // the page of the controller is the game's own again, at once
    const auto first = look(ways[0]);
    if (first == Is::Ours && !set(ways[0], false)) return false;
    if (first == Is::Other) return false;  // someone built on it
    std::uint32_t off = 0;
    (void)memory_.write(image_ + tab_at::box + offsetof(TabBox, on), {reinterpret_cast<const std::uint8_t*>(&off), sizeof off});
    // The rest stays until the game ends. It may be on its way through the code, or still have Settings open with our rows
    // and texts. Without the tab the other jumps only look at a number and go on.
    return given_back;
}
}  // namespace kbm::gfx
