// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Made-up movies and page tables. Nothing here comes from the game. The cases follow the tests
// of gta-vi-controller-icons-mod, native/src/prompts.rs.
#include "kbm/gfx/search_report.hpp"
#include "../src/json.hpp"
#include "test.hpp"
#include <algorithm>
#include <cstring>
#include <map>
#include <random>
using namespace kbm;
using namespace kbm::gfx;

namespace {
using Raw = std::vector<std::uint8_t>;
void u16(Raw& to, unsigned v) { to.push_back(std::uint8_t(v)); to.push_back(std::uint8_t(v >> 8)); }
void u32(Raw& to, std::size_t v) { for (int i = 0; i < 4; ++i) to.push_back(std::uint8_t(v >> (8 * i))); }
void append(Raw& to, const Raw& more) { to.insert(to.end(), more.begin(), more.end()); }
Raw tag(unsigned code, const Raw& body) {
    Raw out;
    if (body.size() < 0x3f) u16(out, code << 6 | unsigned(body.size()));
    else { u16(out, code << 6 | 0x3f); u32(out, body.size()); }
    append(out, body);
    return out;
}
Raw placed(unsigned depth, unsigned shape, unsigned flags = 6) {
    Raw b{std::uint8_t(flags)};
    u16(b, depth); u16(b, shape);
    return tag(26, b);
}
struct Options {
    unsigned icons = 38;
    bool shared_shape = false, animated = false, buttons = false, place_3 = false, end = true;
    int without = -1;
};
Raw movie(Options o = {}) {
    Raw body, table;
    std::vector<unsigned> numbers;
    for (unsigned n = 4; n <= 39; ++n) numbers.push_back(n);
    numbers.push_back(58); numbers.push_back(59);
    std::reverse(numbers.begin(), numbers.end());  // the face buttons stay when only some are asked for
    std::stable_partition(numbers.begin(), numbers.end(), [](unsigned n) { return n >= 30 && n <= 33; });
    numbers.resize(o.icons);
    std::erase(numbers, unsigned(o.without));
    u16(table, unsigned(numbers.size()));
    unsigned id = 1;
    for (const auto n : numbers) {
        const unsigned back = id++, front = id++, sprite = id++;
        for (const auto s : {back, front}) { Raw shape; u16(shape, s); shape.push_back(0xab); append(body, tag(32, shape)); }
        Raw own;
        u16(own, sprite); u16(own, 1);
        append(own, placed(2, front)); append(own, placed(1, back));  // not in the order of their depths
        if (o.shared_shape && n == 30) append(own, placed(3, 1 + 3));  // the next icon's shape
        append(own, tag(1, {}));
        if (o.animated && n == 31) append(own, placed(9, back));
        append(own, tag(0, {}));
        append(body, tag(39, own));
        u16(table, sprite);
        for (const char c : "icon_" + std::to_string(n)) table.push_back(std::uint8_t(c));
        table.push_back(0);
    }
    if (o.buttons) append(body, tag(34, {1, 0}));
    if (o.place_3) append(body, tag(70, {0, 0, 1, 0}));
    append(body, tag(76, table));
    append(body, tag(1, {}));
    if (o.end) append(body, tag(0, {}));
    Raw out{'G', 'F', 'X', 11};
    u32(out, 8 + 1 + 4 + body.size());
    append(out, {0, 0, 30, 1, 0});  // an empty rectangle, the rate, one frame
    append(out, body);
    return out;
}
const Icon* icon(const MovieReport& r, unsigned number) {
    const auto it = std::find_if(r.icons.begin(), r.icons.end(), [&](const Icon& i) { return i.number == number; });
    return it == r.icons.end() ? nullptr : &*it;
}

// Physical memory with page tables in it.
struct Machine {
    std::map<std::uint64_t, Raw> frames;
    std::uint64_t next = 0x100000;
    std::vector<std::uint64_t> read_at;
    std::uint64_t broken = 0;
    std::uint64_t frame() { next += 0x1000; frames[next] = Raw(4096); return next; }
    std::uint64_t root = frame();
    std::uint64_t entry(std::uint64_t table, std::size_t i) { std::uint64_t e; std::memcpy(&e, frames[table].data() + i * 8, 8); return e; }
    void set(std::uint64_t table, std::size_t i, std::uint64_t e) { std::memcpy(frames[table].data() + i * 8, &e, 8); }
    std::uint64_t page(std::uint64_t address, std::uint64_t flags = 7 | std::uint64_t{1} << 63) {
        auto table = root;
        for (int shift = 39; shift > 12; shift -= 9) {
            const auto i = address >> shift & 511;
            if (!(entry(table, i) & 1)) { const auto more = frame(); set(table, i, more | 7); }
            table = entry(table, i) & 0x000ffffffffff000;
        }
        const auto at = frame();
        set(table, address >> 12 & 511, at | flags);
        return at;
    }
    void put(std::uint64_t address, const Raw& bytes) {  // pages must exist
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            auto table = root;
            for (int shift = 39; shift > 12; shift -= 9) table = entry(table, (address + i) >> shift & 511) & 0x000ffffffffff000;
            frames[entry(table, (address + i) >> 12 & 511) & 0x000ffffffffff000][(address + i) & 4095] = bytes[i];
        }
    }
    ReadPhysical reader() {
        return [this](std::uint64_t at, std::span<std::uint8_t> into) {
            for (std::size_t done = 0; done < into.size();) {
                const auto base = (at + done) & ~std::uint64_t{4095};
                const auto it = frames.find(base);
                if (it == frames.end() || base == broken) return false;
                read_at.push_back(base);
                const auto inside = std::size_t(at + done - base), n = std::min<std::size_t>(into.size() - done, 4096 - inside);
                std::memcpy(into.data() + done, it->second.data() + inside, n);
                done += n;
            }
            return true;
        };
    }
};
std::vector<Json> searched(Machine& m, const std::function<bool()>& go_on = [] { return true; }) {
    std::vector<Json> out;
    search_and_report(m.root, m.reader(), go_on, [&](const std::string& line) {
        CHECK(line.ends_with("\n") && line.find('\n') == line.size() - 1);
        const auto j = parse_json(line);
        CHECK(j);
        out.push_back(*j);
    });
    CHECK(out.size() >= 2 && out.front().find("type")->text == "memory" && out.back().find("type")->text == "end");
    return out;
}
double count(const std::vector<Json>& all, const char* what) { return all.back().find(what)->number; }
}  // namespace

TEST(icons_are_recognised_with_their_shapes_from_back_to_front) {
    const auto r = inspect(movie());
    CHECK(r.verdict == Verdict::Icons && r.version == 11 && r.icons.size() == 38 && r.sprites == 38 && r.shapes == 76);
    CHECK(std::all_of(r.icons.begin(), r.icons.end(), [](const Icon& i) { return i.replaceable && i.shapes.size() == 2 && i.shapes[0] + 1 == i.shapes[1]; }));
    CHECK(inspect(movie({.icons = 20})).verdict == Verdict::Icons);
}
TEST(what_is_not_the_icon_movie_is_not_taken_for_it) {
    CHECK(inspect(movie({.icons = 19})).verdict == Verdict::OtherMovie);
    CHECK(inspect(movie({.without = 33})).verdict == Verdict::OtherMovie);
    CHECK(inspect(movie({.buttons = true})).verdict == Verdict::Unreadable);
    CHECK(inspect(movie({.place_3 = true})).verdict == Verdict::Unreadable);
    CHECK(inspect(movie({.end = false})).verdict == Verdict::NotAMovie);
    CHECK(inspect({}).verdict == Verdict::NotAMovie);
}
TEST(an_icon_that_shares_a_shape_or_moves_keeps_its_picture) {
    const auto shared = inspect(movie({.shared_shape = true}));
    CHECK(shared.verdict == Verdict::Icons && icon(shared, 30) && !icon(shared, 30)->replaceable);
    CHECK(std::count_if(shared.icons.begin(), shared.icons.end(), [](const Icon& i) { return !i.replaceable; }) == 2);  // both that use it
    const auto moving = inspect(movie({.animated = true}));
    CHECK(moving.verdict == Verdict::Icons && !icon(moving, 31) && moving.icons.size() == 37);
}
TEST(damaged_movies_never_read_outside_their_bytes) {
    const auto good = movie();
    for (std::size_t n = 0; n < good.size(); n += 7) {  // cut short, with a header that agrees
        Raw cut(good.begin(), good.begin() + std::ptrdiff_t(n));
        cut.shrink_to_fit();
        inspect(cut);
        if (n < 16) continue;
        for (int i = 0; i < 4; ++i) cut[std::size_t(4 + i)] = std::uint8_t(n >> (8 * i));
        CHECK(inspect(cut).verdict == Verdict::NotAMovie);
    }
    std::mt19937 random(1);
    for (int round = 0; round < 20000; ++round) {
        auto bad = good;
        for (int i = 0; i < 1 + round % 4; ++i) bad[8 + random() % (bad.size() - 8)] = std::uint8_t(random());
        const auto r = inspect(bad);
        CHECK(r.icons.size() <= 38);
    }
}
TEST(the_search_finds_a_movie_wherever_it_lies) {
    const auto it = movie();
    constexpr std::uint64_t base = 0x7f0000000000 & ~std::uint64_t{0xfffff};
    for (const std::uint64_t offset : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{0xffd}, std::uint64_t{0xfff}, std::uint64_t{0x1003}}) {
        Machine m;
        for (std::uint64_t p = 0; p < it.size() + 0x3000; p += 0x1000) {
            m.page(base + p);
            m.frame();  // the next page is elsewhere in physical memory
        }
        m.put(base + offset, it);
        const auto out = searched(m);
        CHECK(count(out, "icon_movies") == 1 && count(out, "movies") == 1 && count(out, "failed") == 0);
        CHECK(out[1].find("address")->number == double(base + offset) && out[1].find("icon_list")->items.size() == 38);
    }
}
TEST(the_search_finds_a_movie_across_two_pieces) {
    const auto it = movie();
    constexpr auto size = MovieSearch::piece + 0x10000;
    for (int before = 0; before <= 9; ++before) {
        Raw memory(size);
        std::copy(it.begin(), it.end(), memory.begin() + std::ptrdiff_t(MovieSearch::piece) - before);
        MovieSearch s({{0x1000000, 0, size}}, [&](std::uint64_t at, std::span<std::uint8_t> into) {
            if (at + into.size() > memory.size()) return false;
            std::copy_n(memory.begin() + std::ptrdiff_t(at), into.size(), into.begin());
            return true;
        });
        int n = 0;
        const auto found = [&](const Found& f) { ++n; CHECK(f.address == 0x1000000 + MovieSearch::piece - std::uint64_t(before)); };
        while (s.step(found)) {}
        CHECK(n == 1 && s.done() == size && s.failed() == 0);
    }
}
TEST(only_ordinary_memory_of_the_game_is_read) {
    constexpr std::uint64_t nx = std::uint64_t{1} << 63, base = 0x200000000;
    Machine m;
    const auto data = m.page(base, 7 | nx), read_only = m.page(base + 0x1000, 5 | nx), code = m.page(base + 0x2000, 5), uncached = m.page(base + 0x3000, 7 | 16 | nx),
               through = m.page(base + 0x4000, 7 | 8 | nx), other = m.page(base + 0x5000, 7 | 0x80 | nx), kernel = m.page(base + 0x6000, 3 | nx),
               upper = m.page(0xffff800000000000);
    const auto r = user_regions(m.root, m.reader());
    CHECK(r.complete && r.data.size() == 1 && r.data[0].address == base && r.data[0].physical == data && r.data[0].size == 4096);
    CHECK(r.read_only.size() == 1 && r.read_only[0].physical == read_only && r.code == 4096 && r.device == 3 * 4096);
    m.read_at.clear();
    searched(m);
    for (const auto not_read : {code, uncached, through, other, kernel, upper}) CHECK(std::find(m.read_at.begin(), m.read_at.end(), not_read) == m.read_at.end());
    CHECK(std::find(m.read_at.begin(), m.read_at.end(), data) != m.read_at.end());
}
TEST(a_search_that_could_not_see_everything_says_so) {
    Machine m;
    m.page(0x200000000);
    m.broken = m.page(0x200001000);
    CHECK(count(searched(m), "failed") > 0);
    int asked = 0;
    const auto cut = searched(m, [&] { return ++asked < 1; });
    CHECK(!cut.back().find("complete")->boolean);
    Machine torn;
    torn.page(0x200000000);
    torn.broken = torn.entry(torn.root, 0) & 0x000ffffffffff000;
    CHECK(!user_regions(torn.root, torn.reader()).complete);
}

TEST(names_are_found_across_pieces_and_grouped) {
    constexpr auto size = MovieSearch::piece + 0x4000;
    for (const int shift : {0, 1, 5, 9, 30, 63}) {
        Raw memory(size);
        auto at = std::ptrdiff_t(MovieSearch::piece) - shift;
        const auto put = [&](const std::string& t) { std::copy(t.begin(), t.end(), memory.begin() + at); at += std::ptrdiff_t(t.size()) + 1; };
        for (int n = 4; n <= 39; ++n) put("ui.PadIcon_" + std::to_string(n));
        for (int n = 1; n <= 29; ++n) put("bone_" + std::to_string(n));      // no face buttons
        for (int n = 30; n <= 33; ++n) put("few_" + std::to_string(n));      // too few
        for (int n = 4; n <= 59; ++n) put("long_" + std::to_string(n) + "x");  // the number is not the end
        put("platform:/data/ui/button_icons.gfx"); put("hud.GFX"); put("hud.gfx"); put("Scaleform GFx 4.6");
        NameSearch names;
        MovieSearch s({{0x1000000, 0, size}}, [&](std::uint64_t a, std::span<std::uint8_t> into) {
            if (a + into.size() > memory.size()) return false;
            std::copy_n(memory.begin() + std::ptrdiff_t(a), into.size(), into.begin());
            return true;
        }, &names);
        while (s.step([](const Found&) { CHECK(false); })) {}
        const auto series = names.series();
        CHECK(series.size() == 1 && series[0].prefix == "ui.PadIcon" && series[0].numbers == ((std::uint64_t{1} << 40) - 16));
        CHECK(series[0].address == 0x1000000 + MovieSearch::piece - std::uint64_t(shift));
        const auto files = names.files();
        CHECK(files.size() == 2 && files[0].text == "platform:/data/ui/button_icons" && files[1].text == "hud" && files[1].times == 2);
        CHECK(names.library().size() == 1 && names.library()[0].text == "Scaleform GFx 4.6" && !names.full());
    }
}
TEST(a_stretch_that_only_looks_like_a_movie_is_none) {
    Raw empty{'G', 'F', 'X', 70};
    u32(empty, 21);
    append(empty, {0, 0, 30, 1, 0});
    append(empty, tag(1, {})); append(empty, tag(1, {})); append(empty, tag(1, {})); append(empty, tag(0, {}));
    CHECK(inspect(empty).verdict == Verdict::NotAMovie);
}
