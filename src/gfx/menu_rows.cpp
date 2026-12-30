// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/menu_rows.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace kbm::gfx {
namespace {
// From the start of the image
constexpr std::uint64_t image_size = 0x0E7C8000, screen_kind = 0x0A3CEFA0, mark_kind = 0x0A3BDCF8;
constexpr std::uint64_t screen_in_entry = 0x18;
// In every object of a screen
constexpr std::size_t up = 0x70, parts = 0x78, self = 0xE0, size_at = 0x118, place_at = 0x120, name_at = 0x134, children = 0x168, child_list = 0x170, object_bytes = 0x178;
// In the part that says whether its object is chosen
constexpr std::size_t mark_link = 0x30, mark_on = 0x3E, mark_since = 0x40, mark_bytes = 0x48;
constexpr std::size_t most_objects = 8000, most_children = 1024, most_parts = 64, most_rows = 512, most_others = 400;

bool plausible(std::uint64_t p) { return p >= 0x100000 && p < (std::uint64_t{1} << 47) && !(p & 7); }
template <class T> T in(std::span<const std::uint8_t> bytes, std::size_t at) {
    T v;
    std::memcpy(&v, bytes.data() + at, sizeof v);
    return v;
}
std::optional<MenuRows::Box> box_of(std::span<const std::uint8_t> bytes) {
    const auto w = in<float>(bytes, size_at), h = in<float>(bytes, size_at + 4), x = in<float>(bytes, place_at), y = in<float>(bytes, place_at + 4);
    for (const float v : {w, h, x, y}) if (!std::isfinite(v) || std::abs(v) > 1e6f) return {};
    if (w < 0 || h < 0) return {};
    return MenuRows::Box{x, y, x + w, y + h};
}
double area(const MenuRows::Box& b) { return static_cast<double>(b.right - b.left) * (b.bottom - b.top); }
bool overlap(float a, float b, float c, float d) { return std::min(b, d) - std::max(a, c) > 1; }
}  // namespace

const char* click_way_id(ClickWay way) {
    constexpr std::array<const char*, 7> names{"wait", "up", "down", "left", "right", "here", "none"};
    return names[static_cast<std::size_t>(way)];
}
MenuRows::Box MenuRows::Box::within(const Box& o) const { return {std::max(left, o.left), std::max(top, o.top), std::min(right, o.right), std::min(bottom, o.bottom)}; }

void MenuRows::begin(const MenuList& menus) {
    next_.clear();
    later_.clear();
    met_.clear();
    new_rows_.clear();
    new_others_.clear();
    new_count_ = {};
    looking_ = true;
    for (const auto& menu : menus.menus) {
        if (!menu.entry) continue;
        const auto screen = menu.entry + screen_in_entry;
        const auto kind = memory_.pointer(screen);
        if (!kind || *kind != image_ + screen_kind) continue;
        const Box all{0, 0, 3840, 2160};
        const bool hud = menu.entry >= image_ && menu.entry - image_ < image_size;
        (hud ? later_ : next_).push_back({screen, 0, screen, all, all});
        ++new_count_.screens;
    }
}
bool MenuRows::look(const std::function<bool()>& go_on) {
    if (!looking_) return false;
    while (true) {
        if (next_.empty()) {
            if (later_.empty() || std::any_of(new_rows_.begin(), new_rows_.end(), [](const Row& r) { return r.chosen; })) break;
            next_.swap(later_);
        }
        if (!go_on()) return false;
        const auto next = next_.back();
        next_.pop_back();
        visit(next);
    }
    looking_ = false;
    rows_.swap(new_rows_);
    others_.swap(new_others_);
    count_ = new_count_;
    ++looks_;
    return true;
}
void MenuRows::forget() {
    looking_ = false;
    next_.clear();
    later_.clear();
    rows_.clear();
    others_.clear();
    count_ = {};
}
// The game may change all this while we read, so nothing is believed that does not name itself.
void MenuRows::visit(const Next& next) {
    if (!plausible(next.object) || !met_.insert(next.object).second) return;
    if (new_count_.objects >= most_objects) { new_count_.full = true; return; }
    std::array<std::uint8_t, object_bytes> o;
    if (!memory_.read(next.object, o) || in<std::uint64_t>(o, self) != next.object) return;
    const auto box = box_of(o);
    if (!box || in<std::uint64_t>(o, up) != next.parent) return;
    ++new_count_.objects;
    // Something larger than what it is in: a list that is moved behind a window.
    auto clip = next.clip;
    if (!next.around.empty() && (box->bottom - box->top > next.around.bottom - next.around.top + 1 || box->right - box->left > next.around.right - next.around.left + 1))
        clip = clip.within(next.around);

    const auto link = in<std::uint64_t>(o, parts);
    std::array<std::uint8_t, 0x18> l;
    if (plausible(link) && memory_.read(link, l) && in<std::uint64_t>(l, 0x10) == next.object) {
        const auto list = in<std::uint64_t>(l, 0);
        const std::size_t n = in<std::uint16_t>(l, 8);
        std::vector<std::uint8_t> raw(n * 8);
        if (n && n <= most_parts && plausible(list) && memory_.read(list, raw)) {
            Other other{next.object, box->within(clip), {}};
            bool row = false;
            for (std::size_t i = 0; i < n && !row; ++i) {
                const auto part = in<std::uint64_t>(raw, i * 8);
                const auto kind = plausible(part) ? memory_.pointer(part) : std::nullopt;
                if (!kind || *kind < image_ || *kind - image_ >= image_size) continue;
                other.parts.push_back({static_cast<std::uint32_t>(*kind - image_), part});
                if (*kind != image_ + mark_kind || new_rows_.size() >= most_rows) continue;
                Row r{next.object, link, part, next.parent, next.screen, *box, clip, in<std::uint32_t>(o, name_at), 0, false};
                if ((row = fresh(r))) new_rows_.push_back(r);
            }
            if (!row) {
                ++new_count_.others;
                if (new_others_.size() < most_others && !other.seen.empty()) new_others_.push_back(std::move(other));
            }
        }
    }
    const std::size_t n = in<std::uint32_t>(o, children);
    const auto list = in<std::uint64_t>(o, child_list);
    if (!n || n > most_children || !plausible(list)) return;
    std::vector<std::uint8_t> raw(n * 8);
    if (!memory_.read(list, raw)) return;
    for (std::size_t i = n; i-- > 0;) next_.push_back({in<std::uint64_t>(raw, i * 8), next.object, next.screen, clip, *box});
}
bool MenuRows::fresh(Row& row) const {
    std::array<std::uint8_t, mark_bytes> m;
    if (!memory_.read(row.mark, m) || in<std::uint64_t>(m, 0) != image_ + mark_kind || in<std::uint64_t>(m, mark_link) != row.link) return false;
    row.chosen = m[mark_on] == 1;
    row.since = in<std::uint32_t>(m, mark_since);
    return true;
}
ClickAnswer MenuRows::say(const ClickAt& click, ClickWay way, const char* why, const Row* chosen, const Row* wanted) {
    said_ = {why, chosen ? std::optional(*chosen) : std::nullopt, wanted ? std::optional(*wanted) : std::nullopt};
    // An object can be used for another row later, so its name counts too.
    return {click.id, click.step, way, chosen ? static_cast<std::uint32_t>(chosen->mark >> 3) ^ chosen->name : 0};
}
ClickAnswer MenuRows::answer(const ClickAt& click) {
    if (click_.id != click.id) click_ = {click.id, looks_ + (looking_ ? 2 : 1), 0, 0};  // the first look that begins from now on
    // What was not found may have come up since the last look.
    const auto missing = [&](const char* why, const Row* chosen = nullptr) { return say(click, looks_ >= click_.looks ? ClickWay::None : ClickWay::Wait, why, chosen, nullptr); };
    std::vector<Row> now;
    for (auto row : rows_) {
        std::array<std::uint8_t, object_bytes> o;
        if (!fresh(row) || !memory_.read(row.object, o) || in<std::uint64_t>(o, self) != row.object || in<std::uint64_t>(o, parts) != row.link || in<std::uint64_t>(o, up) != row.parent) continue;
        const auto box = box_of(o);
        if (!box) continue;
        row.box = *box;
        row.name = in<std::uint32_t>(o, name_at);
        now.push_back(row);
    }
    if (now.empty()) return missing("no_rows");
    // A menu behind another one keeps its choice, so the latest counts.
    const Row* chosen = nullptr;
    for (const auto& r : now) if (r.chosen && (!chosen || static_cast<std::int32_t>(r.since - chosen->since) > 0)) chosen = &r;
    if (!chosen) return missing("nothing_chosen");

    const Row* wanted = nullptr;
    if (click_.object) {
        for (const auto& r : now) if (r.object == click_.object && r.name == click_.name && r.screen == chosen->screen) wanted = &r;
        if (!wanted) return say(click, ClickWay::None, "gone", chosen, nullptr);
    } else {
        const auto x = click.x * 2, y = click.y * 2;
        // Next to the chosen one before others, and a row before what is in it.
        const auto better = [&](const Row& a, const Row& b) {
            const bool near = a.parent == chosen->parent, other = b.parent == chosen->parent;
            return near != other ? near : area(a.box) > area(b.box);
        };
        for (const auto& r : now) if (r.screen == chosen->screen && r.box.within(r.window).has(x, y) && (!wanted || better(r, *wanted))) wanted = &r;
        if (!wanted) return missing("nothing_there", chosen);
        click_.object = wanted->object;
        click_.name = wanted->name;
    }
    if (wanted == chosen) return say(click, ClickWay::Here, "", chosen, wanted);
    const auto& a = chosen->box;
    const auto& b = wanted->box;
    // Up and down never change anything. Left and right do, in a row with a setting: only for places side by side in one list.
    if (!overlap(a.top, a.bottom, b.top, b.bottom)) {
        if (wanted->parent != chosen->parent && !overlap(a.left, a.right, b.left, b.right)) return say(click, ClickWay::None, "elsewhere", chosen, wanted);
        return say(click, b.top > a.top ? ClickWay::Down : ClickWay::Up, "", chosen, wanted);
    }
    if (wanted->parent == chosen->parent && !overlap(a.left, a.right, b.left, b.right)) return say(click, b.left > a.left ? ClickWay::Right : ClickWay::Left, "", chosen, wanted);
    return say(click, ClickWay::None, "elsewhere", chosen, wanted);
}
}  // namespace kbm::gfx
