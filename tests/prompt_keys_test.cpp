// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The keys in the prompts, against a pretend game in this process: the stored pointer, the code put into
// unused room and the function of src/gfx/menu_agent.cpp are really run. Nothing is from the game.
#include "kbm/gfx/prompt_keys.hpp"
#include "kbm/layouts.hpp"
#include "../src/json.hpp"
#include "same_check.hpp"
#include "test.hpp"
#include <algorithm>
#include <atomic>
#include <barrier>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <semaphore>
#include <sys/mman.h>
#include <thread>
#include <utility>
namespace { thread_local kbm::gfx::AgentBox* current_box = nullptr; }
#define KBM_AGENT_BOX current_box
#include "../src/gfx/menu_agent.cpp"
using namespace kbm;
using namespace kbm::gfx;

namespace {
using u64 = std::uint64_t;
constexpr u64 image_size = 0x0E7C8000, slot_at = 0x0A2CAFF0, stock = 0x01753B30, state_at = 0x0AD94BA0, list_at = 0x0E76F4D0;
constexpr u64 code_begin = 0x08F69300, code_end = 0x08F6C000, data_begin = 0x0E7C5700, data_end = 0x0E7C6000;
// Another part of the mod is already present when prompts start on the console.
constexpr u64 occupied_begin = 0x08F6B400, occupied_end = 0x08F6B6E3;
constexpr std::uint8_t occupied_byte = 0xa5;
constexpr u64 room_before = occupied_begin - code_begin - 2 * 16;  // 16 zero bytes on each side
static_assert(occupied_end - occupied_begin == 739 && room_before == 8416);
constexpr u64 update_at = 0x01C8D430, advance_call = 0x01C8D449, capture_call = 0x01C8D474, advance_at = 0x004FE6F0, capture_at = 0x01192F00;

struct Item {
    std::string kind;
    bool visible = true;
    std::vector<Item*> children;
    std::vector<std::string> drawn;
    Item* graphics = nullptr;
    double x = 0, y = 0, scale_x = 1, scale_y = 1, alpha = 1;
    double* property(std::string_view name) {
        if (name == "x") return &x;
        if (name == "y") return &y;
        if (name == "scaleX") return &scale_x;
        if (name == "scaleY") return &scale_y;
        if (name == "alpha") return &alpha;
        return nullptr;
    }
};
struct Movie {
    alignas(8) std::uint8_t raw[0x3000]{};
    std::string name;
    Item* root = nullptr;
    bool shown = true;
    int updates = 0, pictures_taken = 0, root_lookups = 0;
    u64& at(std::size_t offset) { return *reinterpret_cast<u64*>(raw + offset); }
    u64 object() { return reinterpret_cast<u64>(raw + 0x1400); }
    u64 movie() { return reinterpret_cast<u64>(raw + 0x2000); }
    void size(float width, float height) {
        const float dimensions[]{width, height};
        std::memcpy(raw + 0x1400 + 0xA0, dimensions, sizeof dimensions);
    }
};
struct Game;
Game* game = nullptr;

constexpr u64 large_room = 4 << 20, medium_room = 7 << 18, small_room = 1 << 20, page = 4096;
enum class Fault { None, First, Middle, Last, NotEmpty, NotGiven, Unaligned };

// Keep every allocation alive until the end of the test. A later successful request
// must not reuse a rejected block and conceal a write to it.
struct Block {
    std::uint8_t* bytes;
    u64 size;
    Fault fault;
    mutable u64 checked = 0;
    u64 address() const { return reinterpret_cast<u64>(bytes); }
    bool contains(u64 at, std::size_t n) const {
        return at >= address() && n <= size && at - address() <= size - n;
    }
    u64 unreadable() const {
        if (fault == Fault::First) return 0;
        if (fault == Fault::Middle) return size / 2;
        if (fault == Fault::Last) return size - page;
        return size;
    }
};

struct Game : ChangeableMemory {
    std::uint8_t* image;
    std::deque<Item> items;
    std::vector<std::unique_ptr<Movie>> movies, closed;
    std::vector<u64> entries;
    alignas(8) std::uint8_t list[0x28]{};
    std::map<u64, MenuValue> held;  // the values the movies keep, in a ring through all of them
    enum class Lets { Go, Not, Unseen } lets = Lets::Go;  // what happens when something is written over one that is held
    std::set<u64> lost;             // written over without letting go: the ring still runs through them
    std::function<std::optional<PromptPictures>()> pictures;
    std::function<void(bool)> map;
    std::function<void(bool, bool)> phone;
    std::function<void(bool)> scope;
    std::function<void(bool)> triggers;
    std::function<void(bool, bool)> shop;
    std::function<void(bool)> list_open;
    std::function<std::optional<PointerAt>()> pointer;
    std::function<void(bool)> pointer_drawn;
    std::function<void(Item*, std::string_view, bool)> property_access;
    std::function<bool(Item*, std::string_view, u64)> hold_property;
    std::function<void(Item*, Item*)> adding;
    int let_go = 0, calls_a_frame = 1;
    std::deque<std::string> texts;
    std::deque<const char*> text_pointers;
    std::map<u64, Fault> faults;
    std::vector<u64> requests;
    GameFunctions functions;
    int refuse_type = -1, direct_error = 0, map_error = 0;
    bool malloc_empty = false;
    std::vector<std::string> ways;
    std::vector<Block> blocks;
    u64 most_memory = large_room, duration = 60000;
    bool direct_text = false, no_contains = false, printable_pointer = false;
    Item* unknown_visibility = nullptr;
    bool hold_contains = false;
    int held_answers = 0;
    int bad_children = 0;
    u64 retired_movie = 0;
    int closed_lookups = 0, closed_calls = 0;
    int broken_values = 0, calls = 0, original_calls = 0, calls_while_not_playing = 0;
    bool no_memory = false, runs = true, reader = true, create_fails = false, dies = false, create_says_no = false, no_shape = false;
    bool add_fails = false, record_points = false;
    int failed_creates = 0, failed_adds = 0;
    using Points = std::vector<std::pair<double, double>>;
    std::map<const Item*, Points> points;
    u64 time = 1000;
    // The console polls on the same thread, even while reading a long list of menus.
    std::function<void()> between;
    std::function<void(bool, u64)> on_access;
    mutable u64 last_poll = 0;
    mutable bool polling = false;
    void now_and_then() const {
        if (!between || polling || time - last_poll < 2) return;
        polling = true;
        last_poll = time;
        between();
        polling = false;
    }
    std::function<void()> each_frame = [] {};
    std::function<void()> after_frame = [] {};
    // What the game does with a menu between opening it and handing over its picture, and what is in the picture.
    std::function<void(Movie&)> orders = [](Movie&) {}, picture_taken = [](Movie&) {};
    inline static thread_local Movie* updating = nullptr;
    bool skip_updates = false;
    u64 word_before = 0;
    std::function<void(bool)> fill_edge;
    std::vector<Json> lines;
    Config config = default_config();

    void jump(u64 rva, void* to) {  // movabs rax; jmp rax
        std::uint8_t code[12]{0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
        std::memcpy(code + 2, &to, 8);
        std::memcpy(image + rva, code, 12);
    }
    u64& word(u64 rva) { return *reinterpret_cast<u64*>(image + rva); }
    u64 base() const { return reinterpret_cast<u64>(image); }
    void play(bool yes) { word(state_at) = yes ? 0x30003 : 0x10001; }
    Item* item(std::string kind, std::vector<Item*> children = {}) { items.push_back({std::move(kind), true, std::move(children), {}, nullptr}); return &items.back(); }
    Movie& movie(std::string name, Item* root) {
        movies.push_back(std::make_unique<Movie>());
        auto& m = *movies.back();
        m.name = std::move(name);
        m.root = root;
        m.size(1920, 1080);
        const auto raw = reinterpret_cast<u64>(m.raw);
        m.at(0x1348) = m.object();
        m.at(0x14C0) = raw + 0x1800;
        m.at(0x1818) = m.movie();
        m.at(0x1848) = raw + 0x1900;
        m.at(0x1968) = raw + 0x1A00;
        std::memcpy(m.raw + 0x1A00, m.name.c_str(), m.name.size() + 1);
        relist();
        return m;
    }
    void relist() {
        entries.clear();
        for (const auto& m : movies) entries.push_back(reinterpret_cast<u64>(m->raw));
        const auto n = static_cast<std::uint32_t>(entries.size());
        const auto at = reinterpret_cast<u64>(entries.data());
        std::memcpy(list + 0x1C, &n, 4);
        std::memcpy(list + 0x20, &at, 8);
    }
    void empty_movie(std::size_t i) {  // the movie empties what it holds, wherever that is
        for (auto& [at, v] : held) if (v.owner == movies[i]->movie()) reinterpret_cast<MenuValue*>(at)->type = 0;
        std::erase_if(held, [&](const auto& h) { return h.second.owner == movies[i]->movie(); });
        head(movies[i]->movie())[0] = 0;
    }
    void close(std::size_t i) {
        empty_movie(i);
        movies[i]->shown = false;
        closed.push_back(std::move(movies[i]));
        movies.erase(movies.begin() + std::ptrdiff_t(i));
        relist();
    }
    void acquire(Movie& m) {
        const auto r = reinterpret_cast<u64 (*)(u64, u64, u64, u64)>(word(slot_at))(m.object(), 2, 3, 4);
        CHECK(r == 1234);
    }
    // Two menus can advance on different threads. Each still takes exactly one picture per update.
    void update(Movie& m) {
        const int before = m.updates;
        updating = &m;
        CHECK(reinterpret_cast<float (*)(u64, u64, float)>(image + update_at)(m.object(), m.at(0x14C0), 0.25f) == 0.5f);
        updating = nullptr;
        CHECK(m.updates == before + 1 && m.updates == m.pictures_taken);
    }
    void frame() {
        ++calls;
        if (!runs) return;
        each_frame();
        for (int i = 0; i < calls_a_frame; ++i) for (const auto& m : movies) if (m->shown) {
            acquire(*m);
            if (!skip_updates) update(*m);
        }
        after_frame();  // what was shown, before the outside part sees the new icons
        // What the movie holds must stay as it is. Damage stays, so many values are looked at in turns, and all at the end.
        if (held.size() <= 512) { check_held(held.size()); return; }
        check_held(512);
    }
    u64 next_check = 0;
    void check_held(std::size_t count) {
        for (auto h = held.lower_bound(next_check); count--; ++h) {
            if (h == held.end()) h = held.begin();
            if (std::memcmp(reinterpret_cast<const void*>(h->first), &h->second, sizeof(MenuValue)) != 0) ++broken_values;
            next_check = h->first + 1;
        }
    }
    u64* head(u64 movie) { return reinterpret_cast<u64*>(movie + 0x100); }
    void link(u64 at, int which, u64 to) {
        if (const auto h = held.find(at); h != held.end()) h->second.link[which] = to;
        reinterpret_cast<u64*>(at)[which] = to;
    }
    void give(u64 movie, u64 out, std::uint32_t type, u64 value) {
        auto& v = *reinterpret_cast<MenuValue*>(out);
        if (lost.contains(out)) ++broken_values;
        if (const auto h = held.find(out); h != held.end()) {
            CHECK(!(type & MenuValue::managed) && v.type == h->second.type);
            v.type = type;
            v.value = value;
            if (lets == Lets::Go) {
                link(v.link[0], 1, v.link[1]);
                link(v.link[1], 0, v.link[0]);
                held.erase(h);
                ++let_go;
            } else { h->second = v; lost.insert(out); }
            return;
        }
        if (v.type) ++broken_values;
        v.type = type;
        v.value = value;
        if (type & MenuValue::managed) {
            auto* const h = head(movie);
            if (!h[0]) h[0] = h[1] = reinterpret_cast<u64>(h);
            v.owner = movie;
            v.link[0] = reinterpret_cast<u64>(h);
            v.link[1] = h[1];
            held[out] = v;
            if (lets == Lets::Unseen) v.link[0] = v.link[1] = held[out].link[0] = held[out].link[1] = 77;
            else { link(h[1], 0, out); h[1] = out; }
        }
    }
    void give_text(u64 movie, u64 out, const std::string& s) {
        auto& text = texts.emplace_back(s);
        std::size_t offset = 0;
        if (printable_pointer && s == "[object Main_Button_33]") {
            // On little-endian hosts the address itself starts with 'A', NUL.
            // Keep the actual string in bounds regardless of allocator or ASLR.
            text.resize(65536 + s.size(), '\0');
            offset = (0x41 - reinterpret_cast<u64>(text.data())) & 0xffff;
            std::memcpy(text.data() + offset, s.c_str(), s.size() + 1);
        }
        text_pointers.push_back(text.c_str() + offset);
        if (direct_text) give(movie, out, MenuValue::text, reinterpret_cast<u64>(text_pointers.back()));
        else give(movie, out, MenuValue::text | MenuValue::managed, reinterpret_cast<u64>(&text_pointers.back()));
    }
    Movie* by_movie(u64 at) { for (const auto& m : movies) if (m->movie() == at) return m.get(); return nullptr; }

    bool allowed(u64 at, std::size_t n) const {
        const auto in = [&](const void* begin, std::size_t size) { const auto b = reinterpret_cast<u64>(begin); return at >= b && at + n <= b + size; };
        if (in(image, image_size) || in(list, sizeof list) || in(entries.data(), entries.capacity() * 8)) return true;
        for (const auto& m : movies) if (in(m->raw, sizeof m->raw)) return true;
        for (const auto& t : texts) if (in(t.c_str(), t.size() + 1)) return true;
        for (const auto& p : text_pointers) if (in(&p, 8)) return true;
        return false;
    }
    bool read(u64 at, std::span<std::uint8_t> into) const override {
        if (on_access) on_access(false, at);
        now_and_then();
        for (const auto& block : blocks) if (block.contains(at, into.size())) {
            if (block.checked < block.size) {
                CHECK(at == block.address() + block.checked && into.size() <= page && (at + into.size() - 1) / page == at / page);
                if (block.checked == block.unreadable()) return false;
                block.checked += into.size();
            }
            std::memcpy(into.data(), reinterpret_cast<const void*>(at), into.size());
            return true;
        }
        if (!allowed(at, into.size())) return false;
        std::memcpy(into.data(), reinterpret_cast<const void*>(at), into.size());
        return true;
    }
    std::set<u64> other_code;  // of other mods
    bool code(u64 at) const override { return (at >= base() && at < base() + code_end) || other_code.contains(at); }
    bool write(u64 at, std::span<const std::uint8_t> from) override {
        if (on_access) on_access(true, at);
        now_and_then();
        CHECK(runs);
        for (const auto& block : blocks) if (block.contains(at, from.size())) {
            CHECK((block.fault == Fault::None || block.fault == Fault::NotEmpty) && block.checked == block.size);
            std::memcpy(reinterpret_cast<void*>(at), from.data(), from.size());
            return true;
        }
        CHECK(allowed(at, from.size()));
        const auto rva = at - base();
        CHECK(rva + from.size() <= occupied_begin || rva >= occupied_end);
        CHECK(((rva == slot_at || rva == (advance_call & ~u64{7})) && from.size() == 8) || (rva >= code_begin && rva < code_end) || (rva >= data_begin && rva < data_end) ||
              std::ranges::any_of(agent_places, [&](const AgentPlace& p) { return p.has(rva) && rva + from.size() <= p.end; }));
        std::memcpy(reinterpret_cast<void*>(at), from.data(), from.size());
        return true;
    }
    Game();
    ~Game() override {
        munmap(image, image_size);
        for (const auto& block : blocks) {
            const auto extra = block.fault == Fault::Unaligned ? 1u : 0u;
            munmap(block.bytes - extra, block.size + extra);
        }
        game = nullptr;
    }
    std::vector<std::uint8_t> agent() const;
    std::size_t agent_size = 0;  // at least: the one for the PS5 is far larger than the one here
    void run(std::function<void(unsigned)> wait = {}) {
        if (!wait) wait = [this](unsigned ms) {
            if (pointer) {
                for (unsigned i = 0; i < ms; ++i) { ++time; now_and_then(); }
            } else time += ms;
            frame();
        };
        const auto code = agent();
        PromptKeys keys(*this, base(), functions, code, button_pictures(config, candidate_layout(), Context::Gameplay),
                    {.now = [this] { return time; },
                     .wait = [&](unsigned ms) { wait(ms); now_and_then(); },
                     .go_on = [this] { return runs && reader; },
                     .game_runs = [this] { return runs; },
                     .write = [this](const std::string& l) { const auto j = parse_json(l); CHECK(j); if (j) lines.push_back(*j); },
                     .pictures = pictures, .map = map, .phone = phone, .scope = scope, .triggers = triggers, .shop = shop, .list = list_open, .pointer = pointer, .pointer_drawn = pointer_drawn});
        if (pointer) between = [&] { keys.follow_pointer(); };
        keys.run(duration);
        between = {};
    }
    std::vector<const Json*> of(const char* type) const {
        std::vector<const Json*> out;
        for (const auto& l : lines) if (l.find("type")->text == type) out.push_back(&l);
        return out;
    }
    bool as_before() {
        const auto zero = [](const std::uint8_t* b, const std::uint8_t* e) { return std::all_of(b, e, [](auto x) { return !x; }); };
        return word(slot_at) == base() + stock && word(advance_call & ~u64{7}) == word_before &&
               zero(image + code_begin, image + occupied_begin) && zero(image + occupied_end, image + code_end) &&
               std::all_of(image + occupied_begin, image + occupied_end, [](auto b) { return b == occupied_byte; }) &&
               zero(image + data_begin, image + data_end) && startup_code_is_there(0) && startup_code_is_there(1);
    }
    std::vector<std::uint8_t> startup_code[2];  // what the game has in agent_places
    bool startup_code_is_there(int n) const { return std::ranges::equal(startup_code[n], std::span(image + agent_places[n].begin, startup_code[n].size())); }
    // Another mod has them. Then only the unused end of the code is left.
    void take_startup_code(int n) {
        image[agent_places[n].begin + 100] ^= 1;
        startup_code[n].assign(image + agent_places[n].begin, image + agent_places[n].end);
    }
    void take_startup_code() { take_startup_code(0); take_startup_code(1); }
};

float advance_function(u64 inner, std::uint32_t steps, std::uint32_t now, float time) {
    CHECK(game->updating && inner == game->updating->at(0x14C0) && steps == 2 && now == 0 && time == 0.25f);
    ++game->updating->updates;
    game->orders(*game->updating);
    return 0.5f;
}
void capture_function() { ++game->updating->pictures_taken; game->picture_taken(*game->updating); }
u64 stock_function(u64, u64 b, u64 c, u64 d) { ++game->original_calls; CHECK(b == 2 && c == 3 && d == 4); return 1234; }
void playing_only() { if (game->word(state_at) != 0x30003) ++game->calls_while_not_playing; }
bool on_retired_movie(u64 movie) {
    if (!game->retired_movie || game->retired_movie != movie) return false;
    ++game->closed_calls;
    return true;
}
bool find_object(u64 movie, u64 out, const char* name, u64, u64, u64) {
    playing_only();
    auto* m = game->by_movie(movie);
    // The movie can retire during orders. Only a failed root lookup is valid in that final update.
    if (!m && movie == game->retired_movie && game->updating && game->updating->movie() == movie && !std::strcmp(name, "root")) {
        ++game->closed_lookups;
        return false;
    }
    CHECK(m && !std::strcmp(name, "root"));
    ++m->root_lookups;
    if (!m->root) return false;
    game->give(movie, out, 0x4a, reinterpret_cast<u64>(m->root));
    return true;
}
bool create_object(u64 movie, u64 out, const char* name, u64, u64, u64) {
    playing_only();
    if (on_retired_movie(movie)) return false;
    CHECK(std::string(name).starts_with("flash.display."));
    if (game->create_fails || (game->no_shape && !std::strcmp(name, "flash.display.Shape"))) {
        ++game->failed_creates;
        return true;  // says yes, but gives nothing
    }
    game->give(movie, out, 0x4a, reinterpret_cast<u64>(game->item(name + 14)));
    return !game->create_says_no;
}
void check_menu_query(std::string_view name) {
    CHECK(name != "getBounds" && name != "width" && name != "height" && name != "stage" && name != "localToGlobal");
}
bool get_member(u64 movie, Item* on, const char* name, u64 out, u64, u64) {
    playing_only();
    check_menu_query(name);
    if (on_retired_movie(movie)) return false;
    const std::string n = name;
    if (const auto* value = on->property(n)) {
        if (game->property_access) game->property_access(on, n, false);
        if (game->hold_property && game->hold_property(on, n, out)) {
            game->give(movie, out, 0x4a, reinterpret_cast<u64>(on));
            ++game->held_answers;
            return true;
        }
        game->give(movie, out, MenuValue::number, std::bit_cast<u64>(*value));
        return true;
    }
    if (n == "visible") {
        if (on == game->unknown_visibility) return false;
        game->give(movie, out, MenuValue::boolean, on->visible);
        return true;
    }
    if (n == "numChildren") { if (on->kind == "Shape" || on->kind == "TextField") ++game->bad_children; game->give(movie, out, MenuValue::integer, on->children.size()); return true; }
    if (n == "graphics") { if (!on->graphics) on->graphics = game->item("Graphics"); game->give(movie, out, 0x48, reinterpret_cast<u64>(on->graphics)); return true; }
    return false;
}
bool set_member(u64 movie, Item* on, const char* name, const MenuValue* v, u64, u64) {
    playing_only();
    check_menu_query(name);
    if (on_retired_movie(movie)) return false;
    if (game->property_access) game->property_access(on, name, true);
    if (auto* value = on->property(name)) {
        CHECK(v->type == MenuValue::number);
        *value = std::bit_cast<double>(v->value);
        return true;
    }
    CHECK(!std::strcmp(name, "visible") && v->type == MenuValue::boolean);
    on->visible = v->value;
    return true;
}
bool inside(const Item* on, const Item* what) { return on == what || std::any_of(on->children.begin(), on->children.end(), [&](const Item* c) { return inside(c, what); }); }
bool call_method(u64 movie, Item* on, u64 out, const char* name, const MenuValue* args, u64 count, u64) {
    playing_only();
    check_menu_query(name);
    if (on_retired_movie(movie)) return false;
    const std::string n = name;
    if (n == "toString") { game->give_text(movie, out, "[object " + on->kind + "]"); return true; }
    if (n == "getChildAt") {
        const auto i = static_cast<std::size_t>(std::bit_cast<double>(args->value));
        if (count != 1 || i >= on->children.size()) return false;
        game->give(movie, out, 0x4a, reinterpret_cast<u64>(on->children[i]));
        return true;
    }
    if (n == "contains") {
        CHECK(count == 1 && (args->type & MenuValue::managed));
        if (game->hold_contains) {
            game->give(movie, out, 0x4a, reinterpret_cast<u64>(on));
            ++game->held_answers;
        } else if (!game->no_contains) game->give(movie, out, MenuValue::boolean, inside(on, reinterpret_cast<Item*>(args->value)));
        return true;
    }
    if (n == "addChild") {
        if (game->dies) { game->runs = false; return false; }
        if (game->add_fails) { ++game->failed_adds; return false; }
        if (game->adding) game->adding(on, reinterpret_cast<Item*>(args->value));
        std::erase(on->children, reinterpret_cast<Item*>(args->value));  // to the front if it is there already
        on->children.push_back(reinterpret_cast<Item*>(args->value));
        return true;
    }
    if (game->fill_edge && (n == "beginFill" || n == "endFill")) game->fill_edge(n == "beginFill");
    if (game->record_points) {
        if (n == "clear") game->points[on].clear();
        if (n == "moveTo" || n == "lineTo") {
            CHECK(count == 2);
            game->points[on].emplace_back(std::bit_cast<double>(args[0].value), std::bit_cast<double>(args[1].value));
        }
    }
    if (n == "clear") { on->drawn.clear(); return true; }
    on->drawn.push_back(n);
    return true;
}
void* map_memory(u64, u64 size, int protection, int, int, u64) {
    CHECK(protection == 3);  // no code in it
    game->requests.push_back(size);
    const auto fault = game->faults[size];
    if (game->no_memory || size > game->most_memory || fault == Fault::NotGiven) return MAP_FAILED;
    const auto extra = fault == Fault::Unaligned ? 1u : 0u;
    auto* storage = static_cast<std::uint8_t*>(mmap(nullptr, size + extra, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    CHECK(storage != MAP_FAILED);
    auto* bytes = storage + extra;
    // The movie touches the first byte of every page itself. Test a nonzero byte at the very end.
    if (fault == Fault::NotEmpty) bytes[size - 1] = 0x5a;
    game->blocks.push_back({bytes, size, fault});
    return bytes;
}
Block& new_block(u64 size, u64 offset, std::uint8_t old) {
    auto* const storage = static_cast<std::uint8_t*>(mmap(nullptr, size + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    CHECK(storage != MAP_FAILED);
    std::memset(storage, old, size + page);
    game->blocks.push_back({storage + offset, size, Fault::NotEmpty});
    return game->blocks.back();
}
int last_error = 12;
int* error_place() { return &last_error; }
int direct_memory(u64 size, u64 align, int type, u64* out) {
    game->ways.push_back("direct " + std::to_string(type));
    CHECK(size % align == 0 && *out == 0);
    if (game->direct_error || type == game->refuse_type) return game->direct_error ? game->direct_error : -2147352556;
    *out = 0x70000;
    return 0;
}
int map_direct(u64* address, u64 size, int protection, int flags, u64 start, u64 align) {
    game->ways.push_back("map");
    CHECK(protection == 3 && flags == 0 && start == 0x70000 && align == 0x10000 && *address == 0);
    if (game->map_error) return game->map_error;
    *address = new_block(size, 0, 0).address();
    return 0;
}
u64 plain_malloc(u64 size) {
    game->ways.push_back("malloc");
    return game->malloc_empty ? 0 : new_block(size, 0x130, 0xa5).address();  // in the middle of a page, with old data in it
}
int flexible_left(u64* out) { *out = 123456; return 0; }
int direct_left(u64 start, u64 end, u64 align, u64* at, u64* size) { CHECK(start == 0 && end > align); *at = 1; *size = 654321; return 0; }
u64 enter(u64 object, u64 b, u64 c, u64 d, AgentBox* box) {
    current_box = box;
    CHECK(box->magic == AgentBox::expected_magic);
    return kbm_menu_agent(object, b, c, d);
}
float enter_advance(u64 inner, std::uint32_t steps, std::uint32_t capture, u64 object, AgentBox* box, float time) {
    current_box = box;
    CHECK(box->magic == AgentBox::expected_magic);
    return kbm_menu_advance(inner, steps, capture, object, time);
}
std::vector<std::uint8_t> Game::agent() const {
    if (const char* file = std::getenv("KBM_AGENT_BIN")) {  // the code built for the PS5
        std::ifstream f(file, std::ios::binary);
        std::vector<std::uint8_t> real{std::istreambuf_iterator<char>(f), {}};
        CHECK(!real.empty());
        return real;
    }
    std::vector<std::uint8_t> code{0x49, 0xb8, 0x21, 0x58, 0x4f, 0x42, 0x5f, 0x4d, 0x42, 0x4b, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};  // movabs r8, box; movabs rax, enter; jmp rax
    const auto to = reinterpret_cast<u64>(&enter);
    std::memcpy(code.data() + 12, &to, 8);
    code.resize(AgentBox::second_entry, 0xcc);
    // mov rcx, rbx; mov r8, the box from above; movabs rax, enter_advance; jmp rax
    for (const int b : {0x48, 0x89, 0xd9, 0x4c, 0x8b, 0x05, 0xd8, 0xff, 0xff, 0xff, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0}) code.push_back(static_cast<std::uint8_t>(b));
    const auto second = reinterpret_cast<u64>(&enter_advance);
    std::memcpy(code.data() + AgentBox::second_entry + 12, &second, 8);
    if (code.size() < agent_size) code.resize(agent_size, 0xcc);
    return code;
}
Game::Game() {
    game = this;
    image = static_cast<std::uint8_t*>(mmap(nullptr, image_size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    CHECK(image != MAP_FAILED);
    std::fill(image + occupied_begin, image + occupied_end, occupied_byte);
    entries.reserve(64);
    const auto f = [](auto* p) { return reinterpret_cast<void*>(p); };
    jump(stock, f(&stock_function));
    jump(0x08DDF110, f(&find_object));
    jump(0x01D4F9B0, f(&create_object));
    jump(0x01D49810, f(&get_member));
    jump(0x01D4C170, f(&set_member));
    jump(0x01D516D0, f(&call_method));
    jump(0x5000, f(&map_memory));
    jump(0x5100, f(&error_place));
    jump(0x5200, f(&direct_memory));
    jump(0x5300, f(&map_direct));
    jump(0x5400, f(&plain_malloc));
    jump(0x5500, f(&flexible_left));
    jump(0x5600, f(&direct_left));
    // The update of a menu: its object in rbx, and the two calls where the game has them.
    const auto put = [&](u64 rva, std::initializer_list<int> bytes) { for (const int b : bytes) image[rva++] = static_cast<std::uint8_t>(b); };
    const auto call = [&](u64 rva, u64 to) { const auto far = static_cast<std::int32_t>(to - rva - 5); image[rva] = 0xe8; std::memcpy(image + rva + 1, &far, 4); };
    put(update_at, {0x53, 0x48, 0x89, 0xfb, 0x48, 0x89, 0xf7, 0xbe, 2, 0, 0, 0, 0x31, 0xd2, 0xeb, 0x09});  // push rbx; mov rbx, rdi; mov rdi, rsi; mov esi, 2; xor edx, edx; jmp
    call(advance_call, advance_at);
    put(advance_call + 5, {0x48, 0x83, 0xec, 0x10, 0xf3, 0x0f, 0x11, 0x04, 0x24, 0xeb, 0x1b});  // sub rsp, 16; movss [rsp], xmm0; jmp
    call(capture_call, capture_at);
    put(capture_call + 5, {0xf3, 0x0f, 0x10, 0x04, 0x24, 0x48, 0x83, 0xc4, 0x10, 0x5b, 0xc3});  // movss xmm0, [rsp]; add rsp, 16; pop rbx; ret
    jump(advance_at, f(&advance_function));
    jump(capture_at, f(&capture_function));
    word_before = word(advance_call & ~u64{7});
    for (int n = 0; n < 2; ++n) {
        const auto& p = agent_places[n];
        fill_with_check(image + p.begin, p.end - p.begin, p.check);
        startup_code[n].assign(image + p.begin, image + p.end);
    }
    functions.mmap = base() + 0x5000;
    word(slot_at) = base() + stock;
    word(list_at) = reinterpret_cast<u64>(list);
    play(true);
}
const char* const hud = "MovieView (memory:$1,314637,0:str:1)";
}  // namespace


namespace {
// What the player sees on an icon: "key", "game", "both" or "nothing".
std::string seen_on(const Item* icon) {
    bool key = false, own = false;
    for (const auto* c : icon->children) if (c->visible) (c->graphics && !c->graphics->drawn.empty() ? key : own) = true;
    return key ? own ? "both" : "key" : own ? "game" : "nothing";
}
Item* picture(Game& g, int n) { return g.item("Main_Button_" + std::to_string(n), {g.item("Shape"), g.item("Shape")}); }
std::vector<std::pair<int, std::string>> drawn(const Game& g) {
    std::vector<std::pair<int, std::string>> out;
    for (const auto* i : g.of("icon")) if (const auto* ok = i->find("ok"); ok && ok->boolean) out.emplace_back(int(i->find("button")->number), i->find("key")->text);
    return out;
}
bool clean(Game& g) { g.check_held(g.held.size()); return g.as_before() && g.broken_values == 0 && g.calls_while_not_playing == 0 && g.bad_children == 0; }
}  // namespace

TEST(prompts_show_the_keys_of_the_player_and_all_is_put_back) {
    Game g;
    auto* triangle = picture(g, 33); auto* cross = picture(g, 30); auto* all = picture(g, 9); auto* secret = picture(g, 32);
    auto* hidden = g.item("Prompt", {secret});
    hidden->visible = false;
    std::vector<Item*> many;
    for (int i = 0; i < 120; ++i) many.push_back(g.item("Row", {g.item("TextField"), g.item("Shape")}));
    many.push_back(g.item("Prompt", {triangle, cross, all}));
    many.push_back(hidden);
    auto* other = picture(g, 33);
    g.movie("MovieView (memory:$2,12107,0:str:2)", g.item("Other", {other}));
    g.movie(hud, g.item("Main", {g.item("Layer", many)}));
    bool both = false, seen = false, never = true;
    g.each_frame = [&] {
        both = both || seen_on(triangle) == "both" || seen_on(cross) == "nothing";
        seen = seen || (seen_on(triangle) == "key" && seen_on(cross) == "key" && seen_on(all) == "key" && seen_on(other) == "key");
        never = never && seen_on(secret) == "game";
    };
    g.run();
    CHECK(seen && !both && never);
    auto pictures = drawn(g);
    std::ranges::sort(pictures);
    CHECK((pictures == std::vector<std::pair<int, std::string>>{{9, "Up+Down+Left+Right"}, {30, "Space"}, {33, "E"}, {33, "E"}}));
    CHECK(seen_on(triangle) == "game" && seen_on(cross) == "game" && triangle->children.size() == 3);
    CHECK(seen_on(other) == "game" && seen_on(all) == "game");
    CHECK(g.of("hidden")[0]->find("hidden")->number == 4 && g.of("hidden")[0]->find("left")->number == 0);
    CHECK(g.lines.back().find("back")->boolean && !g.lines.back().find("stuck")->boolean && clean(g));
    CHECK(g.time >= 60000 && g.time < 80000);
}
TEST(an_icon_made_in_an_update_never_shows_the_picture_of_the_game) {
    Game g;
    auto* place = g.item("Place");
    g.movie(hud, g.item("Main", {g.item("Layer", {place})}));
    int made = 0, wrong = 0, right = 0;
    g.orders = [&](Movie&) { if (g.time > 10000) { place->children = {picture(g, 30 + made % 4)}; ++made; } };  // another one each time
    g.picture_taken = [&](Movie&) {
        if (g.time < 11000 || g.time > 40000) return;  // later it takes its keys down
        ++(seen_on(place->children.at(0)) == "key" ? right : wrong);
    };
    g.duration = 40000;
    u64 next = 0;
    g.run([&](unsigned ms) { g.time += ms; if (g.time >= next) { next = g.time + 33; g.frame(); } });
    CHECK(g.of("installed")[0]->find("before_the_picture")->text == "on");
    CHECK(right > 800 && wrong == 0);
    CHECK(clean(g));
}
TEST(without_the_place_before_the_picture_all_goes_on_as_before) {
    for (const int which : {0, 1, 2}) {
        Game g;
        if (which == 0) g.image[advance_call] = 0x90;       // not a call
        if (which == 1) g.image[advance_call + 1] ^= 0x40;  // to somewhere else: another mod
        if (which == 2) g.image[capture_call + 1] ^= 0x40;
        g.word_before = g.word(advance_call & ~u64{7});
        g.skip_updates = true;
        auto* triangle = picture(g, 33);
        g.movie(hud, g.item("Main", {triangle}));
        g.duration = 5000;
        g.run();
        CHECK(g.of("installed")[0]->find("before_the_picture")->text == "other_code");
        CHECK(drawn(g).size() == 1 && clean(g) && g.lines.back().find("back")->boolean);
    }
}
TEST(changed_keys_are_shown) {
    Game g;
    const auto own = parse_config("version = 2\n[bindings.gameplay]\ninteract = T\n");
    CHECK(own.ok());
    if (own.ok()) g.config = own.config;
    g.movie(hud, g.item("Main", {picture(g, 33)}));
    g.run();
    CHECK((drawn(g) == std::vector<std::pair<int, std::string>>{{33, "T"}}));
    CHECK(clean(g));
    for (const auto& p : button_pictures(default_config(), candidate_layout(), Context::Gameplay)) CHECK(p.shape.size() > 20 && !p.key.empty());
    CHECK(button_pictures(default_config(), candidate_layout(), Context::Gameplay).size() >= 18);
}
TEST(new_prompts_are_drawn_quickly) {
    Game g;
    auto* root = g.item("Main", {g.item("Sprite", {g.item("Sprite")})});
    auto* place = root->children[0]->children[0];
    g.movie(hud, root);
    u64 since = 0, longest = 0;
    int count = 0;
    g.each_frame = [&] {  // the game makes a new object each time
        if (g.time < 10000) return;
        if (place->children.empty()) { place->children = {picture(g, 30 + count++ % 4)}; since = g.time; }
        else if (since && seen_on(place->children[0]) == "key") { longest = std::max(longest, g.time - since); since = 0; }
        else if (!since && count < 40) { if (count % 2) place->children.clear(); else { place->children = {picture(g, 30 + count++ % 4)}; since = g.time; } }
    };
    g.run();
    CHECK(count == 40 && drawn(g).size() == 40 && longest > 0 && longest < 100 && clean(g));
    const auto hidden = g.of("hidden");
    CHECK(hidden.size() == 1 && hidden[0]->find("gone")->number == 0 && hidden[0]->find("hidden")->number >= 1);
    CHECK(hidden[0]->find("left")->number == 0);
    for (const auto& icon : g.items) if (icon.kind.starts_with("Main_Button_")) {
        CHECK(seen_on(&icon) == "game" && icon.children[0]->visible && icon.children[1]->visible);
    }
}
TEST(a_hidden_prompt_is_drawn_when_it_shows_and_a_menu_that_is_away_waits) {
    Game g;
    auto* triangle = picture(g, 33); auto* cross = picture(g, 30); auto* circle = picture(g, 31);
    auto* prompt = g.item("Prompt", {triangle});
    prompt->visible = false;
    g.movie(hud, g.item("Main", {prompt}));
    auto& away = g.movie("MovieView (memory:$2,314637,0:str:2)", g.item("Main", {cross, circle}));
    away.shown = false;
    g.each_frame = [&] {
        if (g.time < 30000) CHECK(seen_on(triangle) == "game" && seen_on(cross) == "game");
        prompt->visible = g.time > 30000;
        away.shown = g.time > 40000;
    };
    g.run();
    CHECK(drawn(g).size() == 3 && seen_on(triangle) == "game" && seen_on(circle) == "game" && clean(g));
}
TEST(nothing_is_called_while_not_playing) {
    Game g;
    g.movie(hud, g.item("Main", {picture(g, 33)}));
    g.each_frame = [&] { g.play(g.time / 700 % 3 != 0); };  // changes all the time
    g.run();
    CHECK(drawn(g).size() == 1 && clean(g) && g.original_calls > 100);
    Game never;
    never.play(false);
    never.run();
    CHECK(never.lines.back().find("why")->text == "not_playing" && never.as_before() && never.requests.empty());
}
TEST(a_menu_that_closes_takes_its_values_with_it_and_a_new_one_is_found) {
    Game g;
    auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {triangle}));
    int closed = 0;
    g.each_frame = [&] {
        if (g.time < 10000 + u64(closed) * 300 || closed >= 130) return;  // more often than there are places
        ++closed;
        g.close(0);
        g.movie(hud, g.item("Main", {picture(g, 30)}));
    };
    g.run();
    CHECK(closed == 130 && seen_on(g.movies.back()->root->children[0]) == "game" && clean(g));
    CHECK(drawn(g).size() > 100 && drawn(g).back().first == 30 && g.of("hidden")[0]->find("hidden")->number == 1);
}
TEST(it_is_put_back_when_the_pc_or_the_game_goes) {
    Game g;
    auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {triangle}));
    g.each_frame = [&] { if (g.time > 20000) g.reader = false; };
    g.run();
    CHECK(g.time < 30000 && seen_on(triangle) == "game" && drawn(g).size() == 1 && clean(g));
    Game ends;
    ends.movie(hud, ends.item("Main"));
    ends.each_frame = [&] { if (ends.time > 20000) ends.runs = false; };
    ends.run();  // CHECK in write(): nothing is written after that
    CHECK(ends.time < 40000 && ends.lines.back().find("gone")->boolean);
}
TEST(the_log_says_where_the_game_ended) {
    Game g;
    g.dies = true;
    g.movie(hud, g.item("Main", {picture(g, 33)}));
    g.run();
    // Since the drawing is done in the game, no line can come before it. The last one is from the watching.
    CHECK(g.of("letting_go").size() == 1 && g.of("icon").empty());
    CHECK(g.lines.back().find("gone")->boolean && !g.lines.back().find("back")->boolean);
}
TEST(it_refuses_when_something_is_not_as_expected) {
    const auto why = [](Game& g) { g.run(); return g.lines.back().find("why")->text; };
    { Game g; g.word(slot_at) = g.base() + 0x1000; CHECK(why(g) == "in_use" && g.word(slot_at) == g.base() + 0x1000); }
    { Game g; std::memset(g.image + data_begin, 1, data_end - data_begin); CHECK(why(g) == "no_room" && g.word(slot_at) == g.base() + stock); }
    {
        Game g;
        g.take_startup_code();
        for (u64 at = code_begin; at < code_end; at += 16) if (at < occupied_begin || at >= occupied_end) g.image[at] = 1;
        CHECK(why(g) == "no_room" && g.startup_code_is_there(0) && g.startup_code_is_there(1));
    }
    { Game g; g.no_memory = true; g.movie(hud, g.item("Main")); g.run(); CHECK(!g.of("memory")[0]->find("ok")->boolean && g.as_before()); }
}
// Another mod in the same place: it calls whoever was there before it, as OpenLeonidaMenu does.
namespace {
u64 behind_other = 0;
int other_calls = 0;
bool other_passes_on = true;
u64 other_mod(u64 a, u64 b, u64 c, u64 d) {
    ++other_calls;
    if (!other_passes_on) return 1234;
    return reinterpret_cast<u64 (*)(u64, u64, u64, u64)>(behind_other)(a, b, c, d);
}
struct SharedGame : Game {
    const u64 other = reinterpret_cast<u64>(&other_mod);
    Item* icon = picture(*this, 33);
    int with_key = 0;
    SharedGame() {
        other_calls = 0;
        other_passes_on = true;
        other_code.insert(other);
        duration = 8000;
        movie(hud, item("Main", {icon}));
        picture_taken = [this](Movie&) { with_key += seen_on(icon) == "key"; };
    }
    void other_comes() { behind_other = word(slot_at); word(slot_at) = other; }
    void other_leaves() { word(slot_at) = behind_other; }
    std::string again() {  // the next start of our program
        lines.clear();
        with_key = 0;
        reader = true;
        run();
        for (int i = 0; i < 4; ++i) frame();
        const auto refused = of("refused");
        if (!refused.empty()) return refused.front()->find("why")->text;
        const auto end = of("end");
        return end.size() != 1 || !end[0]->find("back")->boolean || !with_key || seen_on(icon) != "game" ? "wrong" : end[0]->find("asleep") ? "asleep" : "back";
    }
    bool ours_is_gone() {
        const auto now = std::exchange(word(slot_at), base() + stock);
        const bool gone = clean(*this);
        word(slot_at) = now;
        return gone;
    }
    void at(u64 when, std::function<void()> what) { each_frame = [this, when, what, done = false]() mutable { if (!done && time >= when) { done = true; what(); } }; }
};
}  // namespace
TEST(another_mod_that_was_there_first_is_called_and_put_back) {
    SharedGame g;
    g.other_comes();
    CHECK(g.again() == "back" && g.word(slot_at) == g.other && g.ours_is_gone());
    CHECK(other_calls > 100 && g.of("installed")[0]->find("after_another_mod")->boolean);
    const int before = other_calls;
    g.frame();
    CHECK(other_calls > before);
    CHECK(g.again() == "back" && g.word(slot_at) == g.other && g.ours_is_gone());  // as often as one likes
}
TEST(another_mod_that_comes_while_we_wait_for_the_player_is_kept_too) {
    SharedGame g;
    g.play(false);
    g.at(g.time + 3000, [&] { g.other_comes(); g.play(true); });
    CHECK(g.again() == "back" && g.word(slot_at) == g.other && g.ours_is_gone());
}
TEST(when_another_mod_came_after_us_our_code_sleeps_and_wakes_up_again) {
    for (const int then : {0, 1, 2}) for (const bool at_the_end : {false, true}) {
        SharedGame g;
        if (at_the_end) g.take_startup_code();
        g.at(g.time + 3000, [&] { g.other_comes(); });
        CHECK(g.again() == "asleep" && g.word(slot_at) == g.other && !g.ours_is_gone());
        CHECK(g.calls_while_not_playing == 0 && g.broken_values == 0);
        g.each_frame = [] {};
        CHECK(g.again() == "asleep" && g.word(slot_at) == g.other);
        if (then == 0) continue;
        if (then == 1) g.other_leaves();          // puts ours back
        else g.word(slot_at) = g.base() + stock;  // or the game's own function
        CHECK(g.again() == "back" && g.word(slot_at) == g.base() + stock);
        if (at_the_end) { CHECK(clean(g)); continue; }
        // What the game had there is not known any more. So ours stays, called by nobody, and is used again each time.
        CHECK(!g.startup_code_is_there(0) && g.startup_code_is_there(1));
        const std::vector<std::uint8_t> ours(g.image + agent_places[0].begin, g.image + agent_places[0].end);
        CHECK(g.again() == "back" && g.word(slot_at) == g.base() + stock && g.startup_code_is_there(1));
        CHECK(std::ranges::equal(ours, std::span(g.image + agent_places[0].begin, ours.size())));
    }
}
TEST(what_a_program_ended_by_force_left_behind_is_used_and_then_taken_back) {
    for (const bool at_the_end : {false, true}) {
        SharedGame g;
        if (at_the_end) g.take_startup_code();
        g.at(g.time + 3000, [&] { g.other_comes(); });
        CHECK(g.again() == "asleep");
        g.each_frame = [] {};
        // As if nothing had been taken back: both ways lead to our code.
        g.other_leaves();
        const auto ours = g.word(slot_at) + AgentBox::second_entry;
        const auto far = static_cast<std::int32_t>(static_cast<std::int64_t>(ours) - static_cast<std::int64_t>(g.base() + advance_call + 5));
        std::memcpy(g.image + advance_call + 1, &far, 4);
        CHECK(g.word(advance_call & ~u64{7}) != g.word_before);
        CHECK(g.again() == "back" && g.of("installed")[0]->find("before_the_picture")->text == "on");
        CHECK(g.word(slot_at) == g.base() + stock && g.word(advance_call & ~u64{7}) == g.word_before && (!at_the_end || clean(g)));
    }
}
TEST(code_that_stayed_is_used_again_behind_a_mod_that_came_later) {
    SharedGame g;
    g.at(g.time + 3000, [&] { g.other_comes(); });
    CHECK(g.again() == "asleep");
    g.each_frame = [] {};
    g.other_leaves();
    CHECK(g.again() == "back" && g.word(slot_at) == g.base() + stock);
    g.other_comes();  // it calls the game's function, not ours
    CHECK(g.again() == "back" && g.word(slot_at) == g.other);
    CHECK(g.again() == "back" && g.word(slot_at) == g.other && g.startup_code_is_there(1));
}
TEST(a_new_start_that_comes_while_the_old_one_ends_keeps_its_code) {
    SharedGame g;
    u64 ours = 0;
    std::vector<std::uint8_t> code;
    g.each_frame = [&] {
        if (g.word(slot_at) != g.base() + stock) ours = g.word(slot_at);
        else if (ours && code.empty()) {  // it was taken out just now, and its bytes come next
            code.assign(g.image + agent_places[0].begin, g.image + agent_places[0].end);
            g.word(slot_at) = ours;
        }
    };
    (void)g.again();
    CHECK(!code.empty() && g.word(slot_at) == ours && g.word(data_begin) == AgentBox::expected_magic);
    CHECK(std::ranges::equal(code, std::span(g.image + agent_places[0].begin, code.size())));
}
TEST(a_mod_that_ends_and_throws_us_out_does_not_end_the_keys) {
    SharedGame g;
    g.other_comes();
    g.at(g.time + 3000, [&] { g.word(slot_at) = g.base() + stock; });
    CHECK(g.again() == "back" && clean(g) && g.of("in_again").size() == 1);
}
TEST(no_ring_when_the_other_mod_does_not_call_our_sleeping_code) {
    SharedGame g;
    g.at(g.time + 3000, [&] { g.other_comes(); });
    CHECK(g.again() == "asleep");
    g.each_frame = [] {};
    other_passes_on = false;
    CHECK(g.again() == "in_use" && g.word(slot_at) == g.other);
}
TEST(our_code_that_was_cut_off_in_its_work_is_not_used_again) {
    SharedGame g;
    g.at(g.time + 3000, [&] { g.other_comes(); });
    CHECK(g.again() == "asleep");
    g.each_frame = [] {};
    reinterpret_cast<AgentBox*>(g.image + data_begin)->text_form = 1;
    CHECK(g.again() == "in_use" && g.word(slot_at) == g.other);
}
TEST(less_memory_other_text_and_no_contains_work_too) {
    for (int way = 0; way < 3; ++way) {
        Game g;
        if (way == 0) g.most_memory = 1 << 20;
        if (way == 1) g.direct_text = true;
        if (way == 2) g.no_contains = true;
        auto* root = g.item("Main", {g.item("package::Main_Button_33", {g.item("Shape")})});
        g.movie(hud, root);
        g.each_frame = [&] { if (g.time > 20000 && root->children.size() == 1) root->children.push_back(picture(g, 30)); };
        g.run();
        CHECK(drawn(g).size() == 2 && clean(g));
    }
}
TEST(when_the_room_runs_out_the_game_is_still_put_back) {
    Game g;
    g.most_memory = 1 << 20;
    g.lets = Game::Lets::Unseen;  // no place can be used again
    g.duration = 400000;
    auto* root = g.item("Main");
    g.movie(hud, root);
    int n = 0;
    g.each_frame = [&] { if (g.time > 10000 && ++n % 2) { root->children.clear(); for (int i = 0; i < 20; ++i) root->children.push_back(g.item("Shape")); root->children.push_back(picture(g, 33)); } if (n > 5000) g.reader = false; };
    g.run();
    CHECK(clean(g) && !drawn(g).empty());
    CHECK(g.of("time").back()->find("full")->boolean);
}
TEST(prompts_install_draw_and_restore_with_739_bytes_already_in_use) {
    Game g;
    g.duration = 1500;
    const std::vector<std::uint8_t> before(g.image + occupied_begin, g.image + occupied_end);
    CHECK(before.size() == 739 && std::ranges::all_of(before, [](auto b) { return b != 0; }));
    auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {triangle}));
    bool seen = false;
    g.picture_taken = [&](Movie&) { seen |= seen_on(triangle) == "key"; };
    g.run();  // KBM_AGENT_BIN supplies the actual PS5 file in place of the short host stub
    CHECK(std::equal(before.begin(), before.end(), g.image + occupied_begin) && clean(g));
    if (const auto refused = g.of("refused"); !refused.empty())
        fail_check(__FILE__, __LINE__, std::to_string(g.agent().size()) + " byte agent refused: " + refused.front()->find("why")->text);
    CHECK(g.of("installed").size() == 1 && seen && seen_on(triangle) == "game");
    CHECK((drawn(g) == std::vector<std::pair<int, std::string>>{{33, "E"}}));
}
TEST(room_used_by_others_is_left_alone) {
    Game g;
    g.take_startup_code();
    g.movie(hud, g.item("Main", {picture(g, 33)}));
    // Keep room for the selected binary, including both guards and the 16-byte placement alignment.
    const auto size = g.agent().size();
    if (size > room_before) return;  // then the unused end is no way out any more
    const auto prefix = std::min<u64>(300, (room_before - size) / 16 * 16);
    std::memset(g.image + code_begin, 7, prefix);
    std::memset(g.image + data_begin, 9, 70);
    g.run();
    CHECK(drawn(g).size() == 1 && g.word(slot_at) == g.base() + stock);
    CHECK(std::all_of(g.image + code_begin, g.image + code_begin + prefix, [](auto b) { return b == 7; }) &&
          std::all_of(g.image + data_begin, g.image + data_begin + 70, [](auto b) { return b == 9; }) && g.image[code_begin + 900] == 0);
}
// Leonida Enhanced Edition 3.3.0 on 01.002.001: what its COMPATIBILITY.md says it has of the unused end, with all of it on. The
// longest piece it leaves is about 3,600 bytes in front of our camera code. And OpenLeonidaMenu, which was there before us.
TEST(leonida_enhanced_and_a_mod_menu_leave_the_keys_alone) {
    constexpr u64 leonida[][2]{{0x8F692E0, 0x8F69400}, {0x8F6A220, 0x8F6A26C}, {0x8F6A270, 0x8F6A39E}, {0x8F6A400, 0x8F6A5FA}, {0x8F6AB60, 0x8F6ABBA}, {0x8F6BE00, 0x8F6BEF0}, {0x8F6BF00, 0x8F6BF5A},
                               {0x8F6BFA8, 0x8F6BFF8}, {0xE7C5500, 0xE7C5518}, {0xE7C5600, 0xE7C56D0}, {0xE7C6000, 0xE7C6B00}};
    for (const int taken : {0, 1, 2}) {  // and if someone has our places too
        SharedGame g;
        g.agent_size = 8413;
        for (const auto& [from, to] : leonida) std::memset(g.image + from, 0x5A, to - from);
        for (int n = 0; n < taken; ++n) g.take_startup_code(n);
        g.other_comes();
        const std::vector<std::uint8_t> end(g.image + 0x8F692DC, g.image + code_end), data(g.image + 0xE7C5000, g.image + 0xE7C8000);
        if (taken == 2) {  // as it was up to 1.0.1
            CHECK(g.again() == "no_room" && g.word(slot_at) == g.other && std::ranges::equal(end, std::span(g.image + 0x8F692DC, end.size())));
            continue;
        }
        CHECK(g.again() == "back" && g.word(slot_at) == g.other && other_calls > 100);
        CHECK(g.of("installed").size() == 1 && g.of("installed")[0]->find("after_another_mod")->boolean);
        CHECK(std::ranges::equal(end, std::span(g.image + 0x8F692DC, end.size())) && std::ranges::equal(data, std::span(g.image + 0xE7C5000, data.size())));
        CHECK(g.startup_code_is_there(0) && g.startup_code_is_there(1) && g.word(advance_call & ~u64{7}) == g.word_before);
        CHECK(g.broken_values == 0 && g.calls_while_not_playing == 0);
        CHECK(g.again() == "back");  // and after F10 again
    }
}
TEST(what_was_made_counts_and_not_what_the_game_says) {
    Game g;
    g.create_says_no = true;
    auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {triangle}));
    g.run();
    CHECK(clean(g));
    CHECK(drawn(g).size() == 1);
    Game fails;
    fails.create_fails = true;
    auto* cross = picture(fails, 30);
    bool lost = false;
    fails.each_frame = [&] { lost = lost || seen_on(cross) != "game"; };
    fails.movie(hud, fails.item("Main", {cross}));
    fails.run();
    CHECK(drawn(fails).empty() && !lost && cross->children.size() == 2 && clean(fails));  // the game's picture never went away
}

TEST(managed_button_text_is_read_even_when_its_pointer_looks_like_text) {
    Game g;
    g.printable_pointer = true;
    auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {triangle}));
    g.run();
    CHECK(clean(g));
    CHECK(g.of("text").size() == 1 && g.of("text")[0]->find("form")->number == 2);
    CHECK((drawn(g) == std::vector<std::pair<int, std::string>>{{33, "E"}}));
    CHECK(seen_on(triangle) == "game");
}

TEST(prompts_replaced_every_frame_settle_on_the_last_button) {
    Game g;
    g.duration = 4000;
    auto* row = g.item("Prompt", {picture(g, 33)});
    g.movie(hud, g.item("Main", {row}));
    int replaced = 0;
    u64 settled = 0, shown = 0;
    g.each_frame = [&] {
        const auto visible = seen_on(row->children.front());
        CHECK(visible == "game" || visible == "key");
        if (g.time < 2000) return;
        // Change objects without a gap or a change to the number of children.
        if (replaced < 40) {
            ++replaced;
            row->children.front() = picture(g, replaced == 40 ? 30 : 31 + replaced % 3);
            settled = g.time;
        } else if (!shown && visible == "key") shown = g.time;
    };
    g.run();
    CHECK(replaced == 40 && shown > settled && shown - settled < 100);
    const auto icons = drawn(g);
    CHECK(!icons.empty() && icons.back() == std::pair{30, std::string{"Space"}});
    CHECK(seen_on(row->children.front()) == "game" && clean(g));
    const auto hidden = g.of("hidden");
    CHECK(hidden.size() == 1 && hidden[0]->find("hidden")->number >= 1);
    CHECK(hidden[0]->find("left")->number == 0 && hidden[0]->find("gone")->number == 0);
}

TEST(waiting_menus_are_drawn_when_two_watched_menus_close) {
    Game g;
    g.duration = 5000;
    constexpr auto limit = AgentBox::most_menus;
    std::vector<Item*> icons;
    for (unsigned i = 0; i < limit + 2; ++i) {
        icons.push_back(picture(g, i < limit ? 33 : 30));
        g.movie("MovieView (memory:$" + std::to_string(i + 1) + ",314637,0:str:1)", g.item("Main", {icons.back()}));
    }
    bool closed = false, caught_up = false;
    g.each_frame = [&] {
        if (!closed && g.time >= 3000) {
            for (unsigned i = 0; i < limit; ++i) CHECK(seen_on(icons[i]) == "key");
            CHECK(seen_on(icons[limit]) == "game" && seen_on(icons.back()) == "game");
            g.close(0);
            g.close(0);
            closed = true;
        }
        if (closed && seen_on(icons[limit]) == "key" && seen_on(icons.back()) == "key") caught_up = true;
    };
    g.run();
    CHECK(caught_up && drawn(g).size() == icons.size() && clean(g));
    for (const auto& m : g.movies) CHECK(seen_on(m->root->children.front()) == "game");
    const auto hidden = g.of("hidden");
    CHECK(hidden.size() == 1 && hidden[0]->find("hidden")->number == limit && hidden[0]->find("gone")->number == 0);  // what closed is forgotten
}

TEST(a_twenty_minute_session_keeps_a_steady_prompt_and_accepts_a_late_change) {
    Game g;
    g.duration = 20 * 60 * 1000;
    auto* root = g.item("Main", {picture(g, 33)});
    g.movie(hud, root);
    bool changed = false, shown = false;
    g.each_frame = [&] {
        if (!changed && g.time >= g.duration - 1000) {
            CHECK(seen_on(root->children.front()) == "key");
            root->children.front() = picture(g, 30);
            changed = true;
        }
        if (changed && seen_on(root->children.front()) == "key") shown = true;
    };
    const auto start = g.time;
    g.run();
    CHECK(shown && g.time - start >= g.duration && clean(g));
    CHECK((drawn(g) == std::vector<std::pair<int, std::string>>{{33, "E"}, {30, "Space"}}));
    const auto reports = g.of("time");
    CHECK(reports.size() > 590 && reports.back()->find("left")->number <= 2000);
    for (const auto* report : reports) {
        CHECK(report->find("watching")->boolean && !report->find("full")->boolean);
        if (report->find("left")->number > 4000 && report->find("drawn")->number == 1) {
            CHECK(report->find("nodes")->number == reports[1]->find("nodes")->number);
            CHECK(report->find("slots")->number == reports[1]->find("slots")->number);
        }
    }
    CHECK(seen_on(root->children.front()) == "game" && g.lines.back().find("back")->boolean);
}

TEST(restoring_prompts_keeps_each_original_picture_as_visible_as_it_was) {
    Game g;
    g.duration = 3000;
    auto* some = picture(g, 33);
    auto* none = picture(g, 30);
    some->children[0]->visible = false;
    for (auto* child : none->children) child->visible = false;
    g.movie(hud, g.item("Main", {some, none}));
    bool shown = false;
    g.each_frame = [&] {
        CHECK(!some->children[0]->visible && !none->children[0]->visible && !none->children[1]->visible);
        CHECK(seen_on(some) != "both" && seen_on(some) != "nothing");
        if (seen_on(some) == "key" && seen_on(none) == "key") shown = true;
    };
    g.run();
    CHECK(shown && drawn(g).size() == 2 && clean(g));
    CHECK(!some->children[0]->visible && some->children[1]->visible && seen_on(some) == "game");
    CHECK(seen_on(none) == "nothing");
}

TEST(a_prompt_that_returns_with_the_same_object_gets_only_one_key) {
    Game g;
    g.duration = 4000;
    auto* icon = picture(g, 33);
    auto* root = g.item("Main", {icon});
    g.movie(hud, root);
    bool removed = false, returned = false;
    g.each_frame = [&] {
        if (!removed && g.time >= 2000) {
            CHECK(seen_on(icon) == "key");
            root->children.clear();
            removed = true;
        } else if (removed && !returned && g.time >= 2500) {
            root->children.push_back(icon);
            returned = true;
        }
        CHECK(icon->children.size() <= 3);
        if (returned && g.time < 4500) CHECK(seen_on(icon) == "key");
    };
    g.run();
    CHECK(returned && drawn(g).size() == 1 && clean(g));
    CHECK(icon->children.size() == 3 && icon->children[0]->visible && icon->children[1]->visible);
    CHECK(!icon->children[2]->visible && seen_on(icon) == "game");
}

namespace {
void stop_with_menu_away(bool returns) {
    Game g;
    auto* icon = picture(g, 33);
    auto& menu = g.movie(hud, g.item("Main", {icon}));
    u64 stopped = 0;
    g.each_frame = [&] {
        if (!stopped && g.time >= 2000) {
            CHECK(seen_on(icon) == "key");
            stopped = g.time;
            menu.shown = false;
            g.reader = false;
        }
        if (stopped && returns && g.time >= stopped + 3000) menu.shown = true;
    };
    g.run();
    CHECK(stopped && g.time - stopped >= 3000 && g.time - stopped < 15000);
    CHECK(clean(g) && drawn(g).size() == 1 && g.lines.back().find("back")->boolean);
    const auto hidden = g.of("hidden");
    CHECK(hidden.size() == 1 && hidden[0]->find("gone")->number == 0);
    CHECK(hidden[0]->find("left")->number == (returns ? 0 : 1));
    CHECK(hidden[0]->find("hidden")->number == (returns ? 1 : 0));
    CHECK(seen_on(icon) == (returns ? "game" : "key"));
}
}  // namespace

TEST(a_menu_that_returns_three_seconds_after_stop_is_restored) { stop_with_menu_away(true); }
TEST(a_menu_that_never_returns_is_reported_without_waiting_forever) { stop_with_menu_away(false); }

TEST(an_original_picture_with_no_visibility_answer_is_restored) {
    Game g;
    g.duration = 3000;
    auto* icon = picture(g, 33);
    g.unknown_visibility = icon->children[0];
    icon->children[1]->visible = false;
    g.movie(hud, g.item("Main", {icon}));
    bool shown = false;
    g.each_frame = [&] { shown = shown || seen_on(icon) == "key"; };
    g.run();
    CHECK(shown && drawn(g).size() == 1 && clean(g));
    CHECK(icon->children[0]->visible && !icon->children[1]->visible && seen_on(icon) == "game");
}

TEST(when_the_movie_retains_every_scratch_answer_watching_stops_and_pictures_return) {
    Game g;
    g.duration = 6000;
    auto* icon = picture(g, 33);
    g.movie(hud, g.item("Main", {icon}));
    g.each_frame = [&] {
        if (seen_on(icon) == "key") g.hold_contains = true;
    };
    g.run();
    CHECK(g.held_answers == 64 && clean(g));
    const auto reports = g.of("time");
    CHECK(reports.size() >= 2 && reports.front()->find("watching")->boolean);
    CHECK(!reports.back()->find("watching")->boolean && !reports.back()->find("full")->boolean);
    CHECK(seen_on(icon) == "game" && icon->children[0]->visible && icon->children[1]->visible);
    CHECK(g.lines.back().find("back")->boolean && !g.lines.back().find("stuck")->boolean);
}

namespace {
void check_room(const Json& line, u64 size, const char* why, u64 checked, u64 address) {
    CHECK(line.find("size") && line.find("size")->number == static_cast<double>(size));
    CHECK(line.find("why") && line.find("why")->text == why);
    CHECK(line.find("checked") && line.find("checked")->number == static_cast<double>(checked));
    CHECK(line.find("at") && line.find("at")->number == static_cast<double>(address));
}

void check_end(Game& g, u64 size) {
    const auto memory = g.of("memory");
    CHECK(memory.size() == 1 && memory[0]->find("ok")->boolean == (size != 0));
    CHECK(memory[0]->find("size")->number == static_cast<double>(size));
    CHECK(g.lines.back().find("type")->text == "end" && g.lines.back().find("back")->boolean);
    CHECK(!g.lines.back().find("stuck")->boolean && !g.lines.back().find("gone")->boolean && clean(g));
    // The host write check above catches even writes of zero. Also check the
    // final contents, including writes the pretend movie could have made itself.
    for (const auto& block : g.blocks) if (block.fault != Fault::None && block.fault != Fault::NotEmpty) {
        CHECK(std::all_of(block.bytes, block.bytes + block.size - 1, [](auto b) { return b == 0; }));
        CHECK(block.bytes[block.size - 1] == 0);
    }
}

void fallback(u64 rejected) {
    const auto smaller = rejected == large_room ? medium_room : small_room;
    struct Case { Fault fault; const char* why; u64 checked; };
    for (const auto& c : {Case{Fault::First, "unreadable", 0}, Case{Fault::Middle, "unreadable", rejected / 2},
                          Case{Fault::Last, "unreadable", rejected - page},
                          Case{Fault::NotGiven, "not_given", 0}, Case{Fault::Unaligned, "not_aligned", 0}}) {
        Game g;
        g.duration = 1000;
        g.most_memory = rejected;
        g.faults[rejected] = c.fault;
        auto* icon = picture(g, 33);
        g.movie(hud, g.item("Main", {icon}));
        bool seen = false;
        g.each_frame = [&] { seen = seen || seen_on(icon) == "key"; };
        g.run();
        const auto rooms = g.of("room");
        CHECK(rooms.size() == g.requests.size());
        if (rejected == medium_room) {
            CHECK(g.requests == std::vector<u64>{large_room, medium_room, small_room});
            check_room(*rooms[0], large_room, "not_given", 0, 0);
        } else CHECK(g.requests == std::vector<u64>{large_room, medium_room});
        CHECK(g.blocks.size() == (c.fault == Fault::NotGiven ? 1u : 2u));
        check_room(*rooms[rooms.size() - 2], rejected, c.why, c.checked, c.fault == Fault::NotGiven ? 0 : g.blocks.front().address());
        check_room(*rooms.back(), smaller, "", smaller, g.blocks.back().address());
        CHECK(seen && drawn(g) == std::vector<std::pair<int, std::string>>{{33, "E"}});
        CHECK(seen_on(icon) == "game" && icon->children[0]->visible && icon->children[1]->visible);
        check_end(g, smaller);
    }
}
}  // namespace

TEST(prompt_room_falls_back_from_4_mib_to_1_75_mib) { fallback(large_room); }
TEST(prompt_room_falls_back_from_1_75_mib_to_1_mib) { fallback(medium_room); }

TEST(three_unusable_blocks_leave_the_original_prompt_alone) {
    Game g;
    g.faults = {{large_room, Fault::Middle}, {medium_room, Fault::NotGiven}, {small_room, Fault::Unaligned}, {512 << 10, Fault::NotGiven}, {256 << 10, Fault::NotGiven}};
    auto* icon = picture(g, 33);
    g.movie(hud, g.item("Main", {icon}));
    g.each_frame = [&] { CHECK(seen_on(icon) == "game"); };
    g.run();
    CHECK(g.requests == std::vector<u64>{large_room, medium_room, small_room, 512 << 10, 256 << 10});
    const auto rooms = g.of("room");
    CHECK(rooms.size() == 5 && g.blocks.size() == 2);
    check_room(*rooms[0], large_room, "unreadable", large_room / 2, g.blocks[0].address());
    check_room(*rooms[1], medium_room, "not_given", 0, 0);
    check_room(*rooms[2], small_room, "not_aligned", 0, g.blocks[1].address());
    CHECK(g.of("icon").empty() && g.held.empty() && icon->children.size() == 2);
    check_end(g, 0);
}

TEST(a_missing_memory_answer_times_out_without_another_request) {
    Game g;
    auto* icon = picture(g, 33);
    g.movie(hud, g.item("Main", {icon})).shown = false;
    const auto start = g.time;
    g.run();
    const auto rooms = g.of("room");
    CHECK(rooms.empty() && g.of("no_answer").size() == 1 && g.requests.empty());
    CHECK(g.time - start >= 15000 && g.time - start < 20000);
    CHECK(g.of("icon").empty() && seen_on(icon) == "game");
    check_end(g, 0);
}

namespace {
void prompt_capacity(u64 size, std::size_t minimum) {
    Game g;
    g.most_memory = size;
    g.lets = Game::Lets::Unseen;  // how far one block goes if no place can be used again
    g.duration = 20 * 60 * 1000;
    auto* root = g.item("Main", {picture(g, 33)});
    g.movie(hud, root);
    const auto start = g.time;
    u64 next = start + 1000;
    std::size_t visible = 0;
    g.each_frame = [&] {
        // One new two-picture Triangle every 600 ms, never reusing an old
        // object. Skip idle time between updates to keep a 20-minute test short.
        if (g.time < start + 1000 || g.time >= start + g.duration) return;
        if (g.time >= next) {
            if (seen_on(root->children.front()) == "key") ++visible;
            root->children.front() = picture(g, 33);
            next += 600;
        }
        g.time += 96;  // 100 ms including the normal 4 ms wait
    };
    g.run();
    const auto icons = g.of("icon"), hidden = g.of("hidden"), times = g.of("time");
    const auto count = drawn(g).size();
    std::printf("block %llu bytes, %zu visible, %zu drawn, %zu attempts\n", static_cast<unsigned long long>(size), visible, count, icons.size());
    CHECK(g.time - start >= g.duration && icons.size() >= count && icons.size() <= 2000);
    CHECK(count - visible <= 1 && count >= minimum && count <= 2000);  // the last one is never replaced, so not counted as seen
    for (std::size_t i = 0; i < icons.size(); ++i) {
        CHECK(icons[i]->find("ok")->boolean == (i < count));
        if (i >= count) CHECK(icons[i]->find("why") && icons[i]->find("why")->text == "room");
    }
    CHECK(!times.empty() && times.back()->find("drawn")->number <= static_cast<double>(count));
    CHECK(times.back()->find("drawn")->number + 4 >= static_cast<double>(count));  // told every 2 s, a prompt every 600 ms
    CHECK(hidden.size() == 1 && hidden[0]->find("hidden")->number == static_cast<double>(count));
    CHECK(hidden[0]->find("left")->number == 0 && hidden[0]->find("gone")->number == 0);
    for (const auto& icon : g.items) if (icon.kind == "Main_Button_33") {
        CHECK(icon.children[0]->visible && icon.children[1]->visible && seen_on(&icon) == "game");
    }
    check_end(g, size);
}
}  // namespace

TEST(prompt_capacity_with_1_mib) { prompt_capacity(small_room, 500); }
TEST(prompt_capacity_with_1_75_mib) { prompt_capacity(medium_room, 1000); }

TEST(a_picture_the_game_turns_on_again_does_not_stay_behind_the_key) {
    Game g;
    auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {triangle}));
    int frame = 0, both = 0, most = 0;
    g.each_frame = [&] {
        if (g.time < 5000 || g.time > 50000) return;
        if (++frame % 10 == 0) triangle->children[0]->visible = true;
        both = seen_on(triangle) == "both" ? both + 1 : 0;
        most = std::max(most, both);
    };
    g.run();
    CHECK(frame > 1000 && most <= 2);
    CHECK(g.of("time").back()->find("hidden_again")->number > 100);
    CHECK(seen_on(triangle) == "game" && clean(g));
}
TEST(pictures_the_game_replaces_are_hidden_too_and_come_back) {
    Game g;
    auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {triangle}));
    int changes = 0;
    u64 both_since = 0, longest = 0;
    g.each_frame = [&] {
        if (g.time > 5000 && g.time < 50000 && g.time / 1000 > u64(changes) + 5) {  // another frame of its animation
            ++changes;
            triangle->children[0] = g.item("Shape");
            if (changes % 9 == 0) triangle->children.push_back(g.item("Sprite"));  // in front of our key
        }
        if (seen_on(triangle) != "both") both_since = 0;
        else if (!both_since) both_since = g.time;
        else longest = std::max(longest, g.time - both_since);
    };
    g.run();
    CHECK(changes > 30 && longest < 300);
    CHECK(seen_on(triangle) == "game" && clean(g));
    std::size_t shown = 0;
    for (const auto* c : triangle->children) shown += c->visible;
    CHECK(shown == triangle->children.size() - 1);  // all but our key
}
TEST(keys_follow_what_the_player_does) {
    Game g;
    auto* r2 = picture(g, 37); auto* triangle = picture(g, 33);
    g.movie(hud, g.item("Main", {r2, triangle}));
    struct Step { u64 from; std::optional<Context> context; std::optional<Layer> layer; const char *r2, *triangle; };
    const Step steps[]{{0, Context::Gameplay, {}, "LMB", "E"}, {10000, Context::Vehicle, {}, "W", "F"}, {20000, {}, {}, "", ""},
                       {30000, Context::Gameplay, Layer::WeaponWheel, "LMB", "F"}, {40000, Context::Vehicle, {}, "W", "F"}, {50000, Context::Gameplay, {}, "LMB", "E"}};
    std::size_t now = 0;
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (now + 1 >= std::size(steps) || g.time < steps[now + 1].from) return {};
        ++now;
        if (!steps[now].context) return std::vector<ButtonPicture>{};
        return button_pictures(g.config, candidate_layout(), *steps[now].context, steps[now].layer);
    };
    int wrong = 0;
    const auto points = [&](const Item* icon, const char* key) {  // how many calls draw that key
        const auto* drawn = icon->children.size() == 3 && icon->children[2]->visible ? icon->children[2]->graphics : nullptr;
        std::size_t want = 0;
        if (*key) for (const auto shape = key_shape(key_glyph(*parse_key(key))); const auto n : {0}) {
            (void)n;
            for (std::size_t i = 0; i + 2 <= shape.size();) { want += 2; const auto lines = shape[i + 1]; i += 2; for (int l = 0; l < lines; ++l) { want += std::size_t(shape[i]) + 1; i += std::size_t(shape[i]) * 2 + 1; } }
        }
        return (drawn ? drawn->drawn.size() : 0) == want && seen_on(icon) == (*key ? "key" : "game");
    };
    g.each_frame = [&] { if (g.time > 3000 && g.time < 59000 && g.time > steps[now].from + 1000 && (!points(r2, steps[now].r2) || !points(triangle, steps[now].triangle))) ++wrong; };
    g.run();
    CHECK(now + 1 == std::size(steps) && wrong == 0);
    CHECK(r2->children.size() == 3 && seen_on(r2) == "game" && seen_on(triangle) == "game" && clean(g));
}
namespace {
// New prompts all the time for 20 minutes on the smallest room of the console runs.
void long_session(Game& g, int& prompts) {
    g.most_memory = small_room;
    g.duration = 20 * 60000;
    auto* place = g.item("Sprite");
    g.movie(hud, g.item("Main", {place}));
    g.each_frame = [&g, &prompts, place] {
        if (g.time < 5000 || g.time / 400 <= u64(prompts) + 12) return;
        place->children = {g.item("InputIconHint", {picture(g, 30 + ++prompts % 4)})};
    };
    g.run();
}
}  // namespace
TEST(places_are_used_again_so_a_long_session_does_not_run_out) {
    Game g;
    int prompts = 0;
    long_session(g, prompts);
    const auto& last = *g.of("time").back();
    CHECK(g.of("letting_go")[0]->find("ok")->boolean && prompts > 2900);
    CHECK(last.find("drawn")->number >= prompts * 0.995 && !last.find("full")->boolean && last.find("nodes")->number < 1000 && last.find("slots")->number < 1000);
    CHECK(last.find("still_held")->number == 0 && g.let_go > 10000 && g.held.size() < 1500);
    CHECK(clean(g) && g.of("hidden")[0]->find("left")->number == 0);
}
namespace {
void never_twice(Game::Lets lets) {
    {
        Game g;
        g.lets = lets;
        int prompts = 0;
        long_session(g, prompts);
        CHECK(!g.of("letting_go")[0]->find("ok")->boolean && g.of("time").back()->find("reused")->number == 0);
        CHECK(g.lost.size() == (lets == Game::Lets::Not ? 1u : 0u) && g.of("time").back()->find("drawn")->number > 200);
        CHECK(clean(g) && g.of("hidden")[0]->find("left")->number == 0);
    }
}
}  // namespace
TEST(without_proof_that_a_menu_lets_go_no_place_is_used_twice) { never_twice(Game::Lets::Not); }
TEST(without_proof_when_it_cannot_be_seen_no_place_is_used_twice) { never_twice(Game::Lets::Unseen); }

TEST(memory_comes_from_the_first_place_that_gives_any) {
    struct Case { const char* way; int refuse_type, direct_error, map_error; bool malloc_empty; u64 small; std::vector<std::string> ways; };
    for (const auto& c : {Case{"direct", -1, 0, 0, false, 0, {"direct 11", "map"}}, Case{"direct", 11, 0, 0, false, 0, {"direct 11", "direct 0", "map"}},
                          Case{"malloc", -1, 35, 0, false, 0, {"direct 11", "direct 0", "malloc"}}, Case{"malloc", -1, 0, 12, false, 0, {"direct 11", "map", "direct 0", "map", "malloc"}},
                          Case{"mmap", -1, 35, 0, true, 512 << 10, {"direct 11", "direct 0", "malloc"}}, Case{"mmap", -1, 35, 0, true, 256 << 10, {"direct 11", "direct 0", "malloc"}},
                          Case{"", -1, 35, 0, true, 0, {"direct 11", "direct 0", "malloc"}}}) {
        Game g;
        g.duration = 20000;
        g.most_memory = c.small;
        g.refuse_type = c.refuse_type;
        g.direct_error = c.direct_error;
        g.map_error = c.map_error;
        g.malloc_empty = c.malloc_empty;
        g.functions = {.mmap = g.base() + 0x5000, .error = g.base() + 0x5100, .direct = g.base() + 0x5200, .map_direct = g.base() + 0x5300,
                       .malloc = g.base() + 0x5400, .flexible_left = g.base() + 0x5500, .direct_left = g.base() + 0x5600};
        auto* icon = picture(g, 33);
        g.movie(hud, g.item("Main", {icon}));
        bool seen = false;
        g.each_frame = [&] { seen = seen || seen_on(icon) == "key"; };
        g.run();
        CHECK(g.ways == c.ways && seen == (*c.way != 0));
        const auto& last = *g.of("room").back();
        CHECK((last.find("why")->text.empty() && last.find("way")->text == c.way) || !*c.way);
        CHECK(g.of("room")[0]->find("error")->number == 12 && g.of("budget")[0]->find("flexible")->number == 123456 && g.of("budget")[0]->find("direct")->number == 654321);
        CHECK(seen_on(icon) == "game" && clean(g));
    }
}

// What the player would have seen: the picture after each frame, with new prompts all the time and the
// situation changing every two seconds.
namespace {
struct Seen { int shown = 0, late = 0, mixed = 0; };
Seen watch_prompts(Game& g, int one_every, int many_every, int many) {
    g.calls_a_frame = 3;  // the console, by its log: at least 3 at 60 frames a second
    auto* layer = g.item("Layer");
    g.movie(hud, g.item("Main", {layer}));
    std::vector<ButtonPicture> on_foot = button_pictures(g.config, candidate_layout(), Context::Gameplay), driving = button_pictures(g.config, candidate_layout(), Context::Vehicle);
    bool in_car = false;
    u64 changed = 0;
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (g.time < changed + 2000) return {};
        changed = g.time;
        in_car = !in_car;
        return in_car ? driving : on_foot;
    };
    constexpr int numbers[]{30, 31, 32, 33, 34, 36, 37};
    const u64 began = g.time;
    int frame = 0, begun = -1, shown = 0, late = 0, mixed = 0, most = 0, without = 0;
    g.each_frame = [&] {
        ++frame;
        // First what the last frame showed.
        // The end: now the pictures of the game come back. The last look at a frame is the one before.
        if (g.time >= began + g.duration) return;
        if (begun >= 0) for (const auto* prompt : layer->children) {
            ++shown;
            const auto seen = seen_on(prompt->children[0]);
            const auto wanted = std::stoi(prompt->children[0]->kind.substr(12));
            const auto& now = in_car ? driving : on_foot;
            const bool has_key = std::any_of(now.begin(), now.end(), [&](const auto& p) { return int(p.number) == wanted; });
            without += !has_key;
            late += has_key && (seen == "game" || seen == "nothing");
            mixed += seen == "both";
        }
        most = std::max(most, int(layer->children.size()));
        if (g.of("memory").empty() || g.of("time").size() < 2) return;
        if (begun < 0) begun = frame;
        if (frame % one_every == 0) layer->children.push_back(g.item("Prompt", {picture(g, numbers[frame / one_every % 7])}));
        if (frame % many_every == 0) for (int i = 0; i < many; ++i) layer->children.push_back(g.item("Prompt", {picture(g, numbers[i % 7])}));
        if (int(layer->children.size()) > many + 6) layer->children.erase(layer->children.begin(), layer->children.begin() + 5);
    };
    g.run();
    std::printf("seen %d, without a key %d, the picture of the game %d, both %d, most at once %d\n", shown, without, late, mixed, most);
    return {shown, late, mixed};
}
}  // namespace
TEST(the_picture_of_the_game_is_never_seen_in_front_of_a_key) {
    Game g;
    g.most_memory = small_room;
    const auto seen = watch_prompts(g, 25, 2500, 20);  // more than in 35 minutes on the console: 20 within a second
    CHECK(seen.shown > 1000 && seen.late == 0 && seen.mixed == 0 && clean(g));
}
TEST(sixty_new_prompts_a_second_for_a_minute_are_not_late_either) {
    Game g;
    const auto seen = watch_prompts(g, 7, 50, 6);
    CHECK(seen.shown > 1000 && seen.late == 0 && seen.mixed == 0 && clean(g));
}

namespace {
// seen_on() calls even two copies of a key "key". Count them separately here.
bool one_key(const Item* icon) {
    return seen_on(icon) == "key" && std::count_if(icon->children.begin(), icon->children.end(),
        [](const Item* c) { return c->visible; }) == 1;
}
bool original(const Item* icon) {
    return seen_on(icon) == "game" && icon->children[0]->visible && icon->children[1]->visible &&
           std::none_of(icon->children.begin() + 2, icon->children.end(), [](const Item* c) { return c->visible; });
}

void return_icon(u64 delay, bool during_cleanup = false, int passes = 3) {
    Game g;
    g.duration = 6000;
    g.calls_a_frame = passes;
    auto* icon = picture(g, 33);
    auto* root = g.item("Main", {icon});
    g.movie(hud, root);
    u64 removed = 0, back = 0;
    int seen = 0, both = 0, blank = 0, wrong = 0;
    bool was_key = false, before_return = false;
    g.each_frame = [&] {
        if (!removed && g.time >= 2000) {
            was_key = one_key(icon);
            root->children.clear();
            removed = g.time;
        } else if (removed && !back && g.time >= removed + delay) {
            // With this one icon absent, the only request to the movie is to put it away.
            std::uint64_t asked;
            std::memcpy(&asked, g.image + data_begin + offsetof(AgentBox, take_off), sizeof asked);
            if (during_cleanup && !asked) return;
            before_return = (delay <= 3000 || during_cleanup) ? one_key(icon) : original(icon);
            root->children.push_back(icon);
            back = g.time;
        }
    };
    g.after_frame = [&] {
        if (!back || !g.reader) return;
        both += seen_on(icon) == "both" && (icon->children[0]->visible || icon->children[1]->visible);
        blank += seen_on(icon) == "nothing";
        wrong += !one_key(icon);
        if (++seen == 32) g.reader = false;
    };
    g.run();
    CHECK(clean(g));
    std::printf("away %llu ms, cleanup %d, calls/frame %d, frames %d, both %d, blank %d, wrong %d\n",
                static_cast<unsigned long long>(back ? back - removed : 0), during_cleanup, passes, seen, both, blank, wrong);
    CHECK(removed && was_key && before_return && back > removed && seen == 32);
    if (!original(icon)) for (const auto* c : icon->children)
        std::printf("after cleanup %s visible %d, drawn %zu\n", c->kind.c_str(), c->visible, c->graphics ? c->graphics->drawn.size() : 0u);
    CHECK(both == 0 && blank == 0 && wrong == 0);
    CHECK(original(icon));
}
}  // namespace

TEST(instant_prompt_moves_to_another_parent_in_the_same_frame) {
    Game g;
    g.duration = 2000;
    g.calls_a_frame = 3;
    auto* icon = picture(g, 33);
    auto* first = g.item("Prompt", {icon});
    auto* second = g.item("Prompt");
    g.movie(hud, g.item("Main", {first, second}));
    int moves = 0, wrong = 0;
    g.after_frame = [&] {
        if (!g.reader || (!moves && !one_key(icon))) return;
        wrong += !one_key(icon);
        if (moves == 32) g.reader = false;
        else {
            std::swap(first->children, second->children);
            ++moves;
        }
    };
    g.run();
    CHECK(clean(g));
    CHECK(moves == 32 && !wrong && original(icon));
}

TEST(instant_prompt_returns_on_the_next_frame) { return_icon(4); }
TEST(instant_prompt_returns_just_before_three_seconds) { return_icon(2996); }
TEST(instant_prompt_returns_after_it_was_put_away) { return_icon(3200); }
// The watcher looks on alternate calls. Exercise both orders relative to the queued cleanup.
TEST(instant_prompt_returns_while_it_is_being_put_away) { return_icon(3000, true); }
TEST(instant_prompt_returns_on_a_look_while_being_put_away) { return_icon(3000, true, 4); }

TEST(instant_prompt_replacing_its_originals_never_shows_both) {
    Game g;
    g.duration = 3000;
    g.calls_a_frame = 3;
    auto* icon = picture(g, 33);
    g.movie(hud, g.item("Main", {icon}));
    const auto old = icon->children;
    auto* replacement = g.item("Shape");
    auto* hidden = g.item("Shape");
    hidden->visible = false;
    int frames = 0, mixed = 0, wrong = 0, exposed = 0;
    bool changed = false;
    g.each_frame = [&] {
        if (!changed && g.time >= 2000 && one_key(icon)) {
            icon->children[0] = replacement;
            icon->children[1] = hidden;  // same child count, key still in front
            changed = true;
        }
    };
    g.after_frame = [&] {
        if (!changed || !g.reader) return;
        mixed += seen_on(icon) == "both";
        wrong += !one_key(icon);
        exposed += hidden->visible;
        if (++frames == 32) g.reader = false;
    };
    g.run();
    CHECK(clean(g));
    std::printf("replacement frames %d, both %d, wrong %d\n", frames, mixed, wrong);
    CHECK(frames == 32 && !g.of("changed").empty());
    CHECK(old[0]->visible && old[1]->visible && replacement->visible && !hidden->visible && !exposed);
    CHECK(seen_on(icon) == "game");
    CHECK(mixed == 0 && wrong == 0);
}

namespace {
void failed_picture(bool add, bool persistent) {
    Game g;
    g.duration = 4000;
    g.calls_a_frame = 3;
    auto* icon = picture(g, 33);
    icon->children[1]->visible = false;
    g.movie(hud, g.item("Main", {icon}));
    auto& fail = add ? g.add_fails : g.create_fails;
    const auto& failures = add ? g.failed_adds : g.failed_creates;
    fail = true;
    int blank = 0, mixed = 0, shown = 0, exposed = 0;
    g.after_frame = [&] {
        if (!persistent && failures) fail = false;  // allow a retry from outside
        blank += seen_on(icon) == "nothing";
        mixed += seen_on(icon) == "both";
        shown += one_key(icon);
        exposed += icon->children[1]->visible;
    };
    g.run();
    CHECK(clean(g));
    std::printf("failed %d, frames with a key %d, blank %d, both %d\n", failures, shown, blank, mixed);
    CHECK(persistent ? failures > 1 && !shown && drawn(g).empty() : failures >= 1 && failures <= 2 * g.calls_a_frame && shown && drawn(g).size() == 1);  // tried again in the same frame
    CHECK(exposed == 0 && icon->children[0]->visible && !icon->children[1]->visible && seen_on(icon) == "game");
    CHECK(blank == 0 && mixed == 0);
}
}  // namespace

TEST(instant_prompt_create_fails_once) { failed_picture(false, false); }
TEST(instant_prompt_create_keeps_failing) { failed_picture(false, true); }
TEST(instant_prompt_add_child_fails_once) { failed_picture(true, false); }
TEST(instant_prompt_add_child_keeps_failing) { failed_picture(true, true); }

namespace {
// Include the line back to the first point. Different keys can have the same number of drawing calls.
Game::Points outline(std::span<const std::int32_t> shape) {
    Game::Points out;
    for (std::size_t i = 0; i < shape.size();) {
        const auto lines = shape[i + 1];
        i += 2;
        for (int line = 0; line < lines; ++line) {
            const auto count = static_cast<std::size_t>(shape[i++]);
            for (std::size_t k = 0; k <= count; ++k) {
                const auto at = i + 2 * (k == count ? 0 : k);
                out.emplace_back(shape[at] / 16.0, shape[at + 1] / 16.0);
            }
            i += 2 * count;
        }
    }
    return out;
}
}  // namespace

TEST(instant_prompt_twelve_icons_follow_every_held_button_change) {
    Game g;
    g.duration = 2000;
    g.calls_a_frame = 3;
    g.record_points = true;
    auto* root = g.item("Main");
    for (int i = 0; i < 12; ++i) root->children.push_back(picture(g, i % 2 ? 33 : 37));
    g.movie(hud, root);
    using Pictures = std::vector<ButtonPicture>;
    const Pictures modes[]{
        button_pictures(g.config, candidate_layout(), Context::Gameplay),
        button_pictures(g.config, candidate_layout(), Context::Gameplay, Layer::WeaponWheel),
        button_pictures(g.config, candidate_layout(), Context::Vehicle),
        {}  // neither button has a key
    };
    std::map<std::string, Game::Points> shapes;
    for (const auto& mode : modes) for (const auto& p : mode) shapes[p.key] = outline(p.shape);
    // Hold, release, hold, switch to a vehicle, lose all bindings, and return.
    constexpr int changes[]{0, 1, 0, 1, 2, 3, 1, 3, 0, 2, 1, 0};
    std::size_t step = 0;
    int checked = 0, wrong = 0, none = 0;
    g.pictures = [&]() -> std::optional<Pictures> {
        if (step == std::size(changes)) return {};
        return modes[changes[step++]];
    };
    g.after_frame = [&] {
        if (!step || !g.reader) return;
        const auto& want = modes[changes[step - 1]];
        for (std::size_t i = 0; i < root->children.size(); ++i) {
            const auto* icon = root->children[i];
            const auto key = std::find_if(want.begin(), want.end(), [&](const auto& p) { return p.number == (i % 2 ? 33u : 37u); });
            ++checked;
            if (key == want.end()) {
                ++none;
                wrong += !original(icon);
            } else {
                const auto* graphics = icon->children.back()->graphics;
                wrong += !one_key(icon) || !graphics || g.points[graphics] != shapes.at(key->key);
            }
        }
        if (step == std::size(changes)) g.reader = false;
    };
    g.run();
    CHECK(clean(g));
    CHECK(checked == 12 * int(std::size(changes)) && none == 24 && wrong == 0);
    CHECK(std::all_of(root->children.begin(), root->children.end(), original));
}

TEST(instant_prompt_zero_six_and_seven_original_pictures_restore_exactly) {
    Game g;
    g.duration = 3000;
    g.calls_a_frame = 3;
    auto* root = g.item("Main");
    std::vector<std::pair<Item*, bool>> originals;
    for (const auto count : {0, 6, 7}) {
        auto* icon = g.item("Main_Button_33");
        for (int i = 0; i < count; ++i) {
            auto* child = g.item("Shape");
            child->visible = i % 3 == 1;
            originals.emplace_back(child, child->visible);
            icon->children.push_back(child);
        }
        root->children.push_back(icon);
    }
    g.movie(hud, root);
    bool active = false;
    int frames = 0, wrong = 0, exposed = 0, all = 0;
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> { active = true; return {}; };
    g.after_frame = [&] {
        if (!active || !g.reader) return;
        for (const auto& [child, shown] : originals) exposed += !shown && child->visible;
        // The seven-child icon is drawn by the outside part. Its own pictures can stay until then.
        wrong += !one_key(root->children[0]) || !one_key(root->children[1]);
        auto* seven = root->children[2];
        if (one_key(seven)) ++all;
        else wrong += all || seen_on(seven) != "game";
        if (++frames == 32) g.reader = false;
    };
    g.run();
    CHECK(clean(g));
    CHECK(frames == 32 && !exposed && !wrong && all > 0);
    for (const auto& [child, shown] : originals) CHECK(child->visible == shown);
    CHECK(seen_on(root->children[0]) == "nothing");
    CHECK(seen_on(root->children[1]) == "game" && seen_on(root->children[2]) == "game");
}

namespace {
// Retire the movie after drawing, before the outside part has seen its new icons.
// A second movie has a fresh key in that very frame. It must still be restored.
void remake_after_draw(bool same_movie, bool stop) {
    Game g;
    g.calls_a_frame = 3;
    g.duration = 3000;
    auto* icon = picture(g, 33);
    auto* other = picture(g, 30);
    g.movie(hud, g.item("Main", {icon}));
    g.movie(hud, g.item("Main", {other}));
    int remade = 0, wrong = 0;
    bool last_drawn = false;
    g.after_frame = [&] {
        if (!g.reader || !one_key(icon)) return;
        wrong += !one_key(other);
        if (remade == 8) {
            last_drawn = true;
            g.reader = false;
            return;
        }
        icon = picture(g, 33);
        auto* next = g.item("Main", {icon});
        if (same_movie) {
            g.empty_movie(0);
            g.movies[0]->root = next;
        } else {
            g.close(remade ? 1 : 0);
            g.movie(hud, next);
        }
        ++remade;
        if (stop) g.reader = false;
    };
    g.run();
    CHECK(clean(g));
    CHECK(!wrong && remade == (stop ? 1 : 8) && last_drawn == !stop);
    CHECK(original(other) && original(icon));
    const auto hidden = g.of("hidden");
    CHECK(hidden.size() == 1 && hidden[0]->find("left")->number == 0);
    CHECK(hidden[0]->find("hidden")->number == (stop ? 1 : 2));
}
}  // namespace

TEST(instant_prompt_movie_closes_after_drawing) { remake_after_draw(false, false); }
TEST(instant_prompt_movie_rebuilt_in_place_after_drawing) { remake_after_draw(true, false); }
TEST(instant_prompt_movie_closes_on_the_last_frame) { remake_after_draw(false, true); }
TEST(instant_prompt_movie_rebuilt_in_place_on_the_last_frame) { remake_after_draw(true, true); }

namespace {
// Called from pictures(), so only the simulated game advances, at 60 frames per second.
void stall_reader(Game& g, Item* root, std::vector<Item*>& icons, int seconds, int every, std::size_t visible) {
    const auto start = g.time;
    for (int frame = 0; frame < 60 * seconds; ++frame) {
        if (frame % every == 0) {
            icons.push_back(picture(g, 30 + frame / every % 4));
            root->children.push_back(icons.back());
            if (root->children.size() > visible) root->children.erase(root->children.begin());
        }
        g.time = start + u64(frame + 1) * 1000 / 60;
        g.frame();
    }
}
}  // namespace

TEST(instant_prompt_new_icons_while_the_outside_part_is_stalled) {
    Game g;
    g.duration = 20000;
    g.calls_a_frame = 3;
    g.most_memory = small_room;
    auto* root = g.item("Main");
    g.movie(hud, root);
    std::vector<Item*> icons;
    int seconds = 0, seen = 0, wrong = 0;
    bool stalled = false;
    g.after_frame = [&] {
        if (!stalled) return;
        ++seen;
        wrong += !one_key(icons.back());
    };
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (g.time < 2000 || seconds == 5) return {};
        stalled = true;
        stall_reader(g, root, icons, ++seconds, 12, 1);  // up to 25 new prompts, within the ready supply
        stalled = false;
        return {};
    };
    g.run();
    CHECK(clean(g));
    CHECK(seconds == 5 && seen == 900 && icons.size() == 75 && !wrong);
    CHECK(drawn(g).size() == icons.size());
    CHECK(std::all_of(icons.begin(), icons.end(), original));
}

TEST(instant_prompt_stalled_reader_catches_up_after_the_ready_supply_runs_out) {
    Game g;
    g.duration = 9000;
    g.calls_a_frame = 3;
    g.most_memory = small_room;
    auto* root = g.item("Main");
    g.movie(hud, root);
    std::vector<Item*> icons;
    bool stalled = false, resumed = false;
    int bad = 0, with_key = 0, with_originals = 0;
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (stalled || g.time < 2000) return {};
        stalled = true;
        stall_reader(g, root, icons, 5, 3, 12);  // 20 per second for 5 seconds
        resumed = true;
        return {};
    };
    int caught_up = 0;
    g.after_frame = [&] {
        if (!stalled || !g.reader) return;
        for (const auto* icon : root->children) {
            if (one_key(icon)) ++with_key;
            else if (original(icon)) ++with_originals;
            else ++bad;
        }
        if (resumed && std::all_of(root->children.begin(), root->children.end(), one_key) && ++caught_up == 12)
            g.reader = false;
    };
    g.run();
    CHECK(clean(g));
    CHECK(icons.size() == 100 && with_originals && with_key && !bad && caught_up == 12);
    CHECK(std::all_of(icons.begin(), icons.end(), original));
}

namespace {
// Changes the icon at 1.5 s and 2.5 s, with keys, none and keys again. Each frame has to show one key or the game's picture.
void rebuilt(const std::function<void(Game&, Item*)>& change, bool while_original, const char* at_last) {
    Game g;
    g.duration = 4000;
    g.calls_a_frame = 3;
    auto* icon = picture(g, 33);
    g.movie(hud, g.item("Main", {icon}));
    const auto keys = button_pictures(g.config, candidate_layout(), Context::Gameplay);
    int step = 0, wrong = 0;
    bool changed = false;
    std::string last;
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (step == 0 && g.time >= 1000 && while_original) { step = 1; return std::vector<ButtonPicture>{}; }
        if (step == 1 && g.time >= 2000) { step = 2; return keys; }
        return {};
    };
    g.each_frame = [&] { if (!changed && g.time >= 1500) { change(g, icon); changed = true; } };
    g.after_frame = [&] {
        if (g.time < 500 || g.time >= 3900) return;
        const auto seen = seen_on(icon);
        wrong += seen == "both" || seen == "nothing";
        last = seen;
    };
    g.run();
    CHECK(changed && wrong == 0 && last == at_last);
    CHECK(seen_on(icon) == "game" && clean(g));
}
}  // namespace
TEST(icon_rebuilt_while_the_game_shows_its_own_picture_gets_its_key_again) {
    rebuilt([](Game& g, Item* icon) { icon->children = {g.item("Shape"), g.item("Shape")}; }, true, "key");
}
TEST(icon_rebuilt_with_a_key_on_it_keeps_the_key) {
    rebuilt([](Game& g, Item* icon) { icon->children = {g.item("Shape"), g.item("Shape"), g.item("Shape")}; }, false, "key");
}
TEST(icon_rebuilt_that_does_not_take_the_key_again_goes_back_to_the_game) {
    rebuilt([](Game& g, Item* icon) { icon->children = {g.item("Shape"), g.item("Shape")}; g.add_fails = true; g.no_contains = true; }, true, "game");
}
TEST(icon_that_grows_beyond_what_can_be_hidden_goes_back_to_the_game) {
    rebuilt([](Game& g, Item* icon) { for (int i = 0; i < 15; ++i) icon->children.push_back(g.item("Shape")); }, false, "game");
}

TEST(instant_prompt_movie_closes_with_a_take_off_pending) {
    Game g;
    g.duration = 10000;
    g.calls_a_frame = 3;
    auto* old = picture(g, 33);
    auto* root = g.item("Main", {old});
    g.movie(hud, root);
    auto* next = picture(g, 30);
    const auto pending = [&] {
        std::array<u64, AgentBox::most_off> requests{};
        std::memcpy(requests.data(), g.image + data_begin + offsetof(AgentBox, take_off), sizeof requests);
        return std::any_of(requests.begin(), requests.end(), [](u64 at) { return at != 0; });
    };
    bool removed = false, closed = false, pending_at_draw = false;
    int frames = 0, wrong = 0;
    g.each_frame = [&] {
        if (!removed && one_key(old)) {
            root->children.clear();
            removed = true;
        } else if (removed && !closed && pending()) {
            // Close after the request was published but before the movie sees it.
            g.close(0);
            g.movie(hud, g.item("Main", {next}));
            closed = true;
        }
    };
    g.after_frame = [&] {
        if (!closed || !g.reader || (!frames && !one_key(next))) return;
        pending_at_draw |= pending();
        wrong += !one_key(next);
        if (++frames == 1000) g.reader = false;  // beyond the three-second retention window
    };
    g.run();
    CHECK(clean(g));
    CHECK(removed && closed && frames == 1000 && !wrong && !pending_at_draw);
    CHECK(original(next) && g.of("hidden").size() == 1 && g.of("hidden")[0]->find("left")->number == 0);
}

namespace {
// The simulated address space is in this process. Protect its raw copies, but let the reader
// work inside a pass, between beginFill and endFill, while the game draws the actual outlines.
struct ParallelGame : Game {
    mutable std::mutex memory;
    bool filling = false;
    mutable int reads_during_fill = 0;
    bool read(u64 at, std::span<std::uint8_t> into) const override {
        const std::lock_guard lock(memory);
        reads_during_fill += filling;
        return Game::read(at, into);
    }
    bool write(u64 at, std::span<const std::uint8_t> from) override {
        const std::lock_guard lock(memory);
        return Game::write(at, from);
    }
};
}  // namespace

TEST(instant_prompt_game_frames_and_reader_run_in_parallel) {
    using namespace std::chrono;
    ParallelGame g;
    g.duration = 30000;
    g.calls_a_frame = 3;
    g.most_memory = small_room;
    auto* steady = picture(g, 33);
    auto* root = g.item("Main", {steady});
    g.movie(hud, root);
    std::vector<Item*> icons{steady};
    const auto foot = button_pictures(g.config, candidate_layout(), Context::Gameplay);
    const auto drive = button_pictures(g.config, candidate_layout(), Context::Vehicle);
    u64 change_at = 0;
    int changes = 0;
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (g.time < change_at) return {};
        change_at = g.time + 91;
        ++changes;
        if (changes % 4 == 0) return std::vector<ButtonPicture>{};
        return changes % 2 ? foot : drive;
    };

    // Keep one button in view and cycle the others. Some return quickly, others after cleanup.
    int frames = 0, returns = 0, both = 0, blank = 0, wrong = 0, transitions = 0;
    bool was_key = false;
    std::deque<Item*> away;
    g.each_frame = [&] {
        if (++frames % 3) return;
        auto& visible = root->children;
        if (visible.size() == 12) {
            away.push_back(visible[1]);
            visible.erase(visible.begin() + 1);
        }
        if (away.size() >= 2 && frames % 9 == 0) {
            visible.push_back(away[away.size() - 2]);
            away.erase(away.end() - 2);
            ++returns;
        } else if (away.size() > 64 && frames % 12 != 0) {
            visible.push_back(away.front());
            away.pop_front();
            ++returns;
        } else {
            if (away.size() > 64) away.pop_front();
            icons.push_back(picture(g, frames % 2 ? 33 : 37));
            visible.push_back(icons.back());
        }
    };
    g.after_frame = [&] {
        for (const auto* icon : root->children) {
            const auto view = seen_on(icon);
            both += view == "both";
            blank += view == "nothing";
            wrong += !one_key(icon) && !original(icon);
        }
        const bool key = one_key(steady);
        transitions += key != was_key;
        was_key = key;
    };

    std::exception_ptr error;
    const auto start = steady_clock::now();
    {
        std::jthread game_frames([&](std::stop_token stop) {
            try {
                std::unique_lock lock(g.memory, std::defer_lock);
                bool first_fill = true;
                g.fill_edge = [&](bool begin) {
                    if (begin) {
                        g.filling = true;
                        lock.unlock();
                        if (std::exchange(first_fill, false)) std::this_thread::sleep_for(500us);
                    } else {
                        lock.lock();
                        g.filling = false;
                    }
                };
                for (auto next = start; !stop.stop_requested(); next += 16667us) {
                    std::this_thread::sleep_until(next);
                    first_fill = true;
                    lock.lock();
                    g.frame();
                    lock.unlock();
                }
            } catch (...) { error = std::current_exception(); }
        });
        g.run([&](unsigned ms) {
            std::this_thread::sleep_for(milliseconds(ms));
            g.time = 1000 + static_cast<u64>(duration_cast<milliseconds>(steady_clock::now() - start).count());
        });
    }  // stop and join before inspecting the final pictures
    if (error) std::rethrow_exception(error);
    std::printf("frames %d, icons %zu, returns %d, changes %d, transitions %d, reads during fills %d, both %d, blank %d, wrong %d\n",
                frames, icons.size(), returns, changes, transitions, g.reads_during_fill, both, blank, wrong);
    CHECK(clean(g));
    CHECK(frames > 900 && returns > 100 && changes > 100 && transitions > 50 && g.reads_during_fill > 0);
    CHECK(!both && !blank && !wrong);
    CHECK(std::all_of(icons.begin(), icons.end(), original));
    CHECK(g.of("hidden").size() == 1 && g.of("hidden")[0]->find("left")->number == 0);
}

namespace {
// Use the real prompt reader. Count even a single wrong sample, since a change is sent immediately.
struct MapScreen : Game {
    Item* menu = item("Main");
    u64 start = 0;
    bool on_map = false;
    std::vector<u64> opened, closed_at;
    explicit MapScreen(u64 ms) {
        duration = ms;
        calls_a_frame = 3;
        movie(hud, menu);
        map = [&](bool open) {
            if (!start) start = time;
            if (open != on_map) (open ? opened : closed_at).push_back(time - start);
            on_map = open;
        };
    }
    void show(std::initializer_list<int> buttons) {
        menu->children.clear();
        for (auto number : buttons) menu->children.push_back(picture(*this, number));
    }
    u64 elapsed() const { return start ? time - start : 0; }
};
}  // namespace

TEST(scheme_icons_both_sticks_and_r2_choose_plain_and_the_alarm_alone_chooses_pair) {
    using K = KeyTable;
    constexpr u64 sticks = u64{1} << 17 | u64{1} << 26, square = u64{1} << 32, r2 = u64{1} << 37;
    constexpr u64 l3 = u64{1} << 16, r3 = u64{1} << 25;
    constexpr u64 others = sticks | 0xf0 | (u64{0xea} << 32);
    constexpr u64 alarm = u64{1} << 10 | u64{1} << 30 | u64{1} << 31;
    constexpr u64 all = others | square | l3 | r3 | alarm;
    // Every subset of the icons that enter the choice, including the empty line.
    for (u64 icons = all;; icons = (icons - 1) & all) {
        for (const auto before : {K::Now, K::Map, K::Pair, K::Plain}) {
            auto want = K::Now;
            if ((icons & (sticks | r2)) == (sticks | r2)) want = K::Plain;
            else if (!(icons & others)) {
                const bool leaving_page = before == K::Map || before == K::Plain;
                if ((icons & square) && ((icons & l3) || (leaving_page && (icons & r3)))) want = K::Map;
                if (!(icons & square) && (icons & l3) && (icons & r3)) want = K::Pair;
            }
            CHECK(K::of(icons, before) == (icons == alarm ? K::Pair : want));
            CHECK(K::of(icons | (u64{1} << 63), before) == want);
            CHECK(K::of(icons, K::Fixed | before) == (K::Fixed | before));
        }
        if (!icons) break;
    }
}

TEST(mapkeys_l3_and_square_start_together_r3_can_keep_the_map_and_shutdown_closes_it) {
    MapScreen g(1800);
    g.show({25, 32});  // R3 and Square alone cannot start it
    auto* l3 = picture(g, 16);
    auto* other = g.item("Main", {l3});
    g.movie(hud, other);
    g.each_frame = [&] {
        if (g.elapsed() >= 500 && !other->children.empty()) {
            other->children.clear();
            g.menu->children.push_back(picture(g, 16));
        }
        if (g.elapsed() >= 1000 && g.menu->children.size() == 3) g.menu->children.pop_back();
    };
    g.run();
    CHECK(clean(g));
    CHECK(g.opened.size() == 1 && g.opened[0] >= 500 + 200 - 4 && g.opened[0] < 1000);
    CHECK(g.closed_at.size() == 1 && g.closed_at[0] >= g.duration && !g.on_map);
}

TEST(mapkeys_a_short_rebuild_does_not_close_the_map_but_removing_the_prompts_does) {
    MapScreen g(1800);
    g.show({16, 32});
    u64 removed = 0, gone = 0;
    g.each_frame = [&] {
        if (g.elapsed() >= 500 && !removed) {
            g.menu->children.clear();
            removed = g.elapsed();
        } else if (removed && !gone && g.elapsed() >= removed + 140 && g.menu->children.empty()) {
            g.show({16, 32});
        } else if (g.elapsed() >= 1200 && !gone) {
            g.menu->children.clear();
            gone = g.elapsed();
        }
    };
    g.run();
    CHECK(clean(g));
    CHECK(g.opened.size() == 1 && g.opened[0] < removed);
    CHECK(gone && g.closed_at.size() == 1 && g.closed_at[0] >= gone + 140 && g.closed_at[0] < gone + 250);
}

TEST(mapkeys_hiding_the_line_closes_the_map_and_a_hidden_triangle_does_not_block_it) {
    MapScreen g(2200);
    auto* prompts = g.item("Prompt", {picture(g, 16), picture(g, 32)});
    auto* triangle = picture(g, 33);
    g.menu->children = {prompts, triangle};
    g.each_frame = [&] {
        triangle->visible = g.elapsed() < 500;
        prompts->visible = g.elapsed() < 1100 || g.elapsed() >= 1700;
    };
    g.run();
    CHECK(clean(g));
    CHECK(g.opened.size() == 2 && g.opened[0] >= 500 && g.opened[0] < 1100 && g.opened[1] >= 1700);
    CHECK(g.closed_at.size() == 2 && g.closed_at[0] >= 1100 && g.closed_at[0] < 1700 && !g.on_map);
}

TEST(mapkeys_controller_page_never_opens_the_map) {
    MapScreen g(1200);
    g.show({4, 5, 6, 7, 16, 17, 25, 26, 30, 31, 32, 33, 35, 37, 38, 39});
    g.run();
    CHECK(clean(g) && g.start && g.opened.empty());
}

namespace {
void rebuild_controller_page(u64 interval) {
    MapScreen g(1800);
    const auto buttons = {16, 32, 25, 33, 4, 5, 6, 7, 17, 26, 30, 31, 35, 37, 38, 39};
    g.show(buttons);
    auto next = buttons.begin();
    g.each_frame = [&] {
        if (next == buttons.end() || g.elapsed() < 600 + interval * std::size_t(next - buttons.begin())) return;
        if (next == buttons.begin()) g.menu->children.clear();
        g.menu->children.push_back(picture(g, *next++));
    };
    g.run();
    CHECK(clean(g) && next == buttons.end());
    if (!g.opened.empty()) fail_check(__FILE__, __LINE__, "controller page reported as map at " +
        std::to_string(g.opened.front()) + " ms until " + (g.closed_at.empty() ? "shutdown" : std::to_string(g.closed_at.front()) + " ms"));
}
}  // namespace

TEST(mapkeys_controller_page_rebuilt_every_16_ms_never_opens_the_map) {
    rebuild_controller_page(16);
}

TEST(mapkeys_controller_page_rebuilt_every_30_ms_never_opens_the_map) {
    rebuild_controller_page(30);
}

TEST(mapkeys_a_pause_between_looks_is_not_time_spent_seeing_map_prompts) {
    MapScreen g(1600);
    g.show({16});
    bool paused = false;
    g.run([&](unsigned ms) {
        g.time += ms;
        if (!paused && g.elapsed() >= 500) {
            g.time += 240;
            paused = true;
            g.menu->children.push_back(picture(g, 32));
        }
        if (paused && g.elapsed() >= 780 && g.menu->children.size() == 2)
            g.menu->children.push_back(picture(g, 33));
        g.frame();
    });
    CHECK(clean(g) && paused);
    CHECK(g.opened.empty());
}

namespace {
// The first picture is the one handed over by the very update that creates the entire page.
void page_in_one_update(int groups) {
    Game g;
    g.duration = 2000;
    auto* root = g.item("Main");
    g.movie(hud, root);
    std::vector<Item*> icons;
    g.orders = [&](Movie&) {
        if (g.time < 1500 || !icons.empty()) return;
        // Count each layer among its 100 objects. No parent has more than 200 children.
        for (int i = 0; i < groups; ++i) {
            auto* layer = g.item("Layer");
            for (int n = 0; n < 99; ++n) layer->children.push_back(g.item("Shape"));
            root->children.push_back(layer);
        }
        // The extra look needed for a large page must reach the icons at the very end.
        for (int i = 0; i < 28; ++i) {
            icons.push_back(picture(g, 30 + i % 4));
            root->children.back()->children.push_back(icons.back());
        }
    };
    int frames = 0, first = 0, late = 0, mixed = 0, blank = 0;
    g.picture_taken = [&](Movie&) {
        if (icons.empty() || !g.reader) return;
        for (const auto* icon : icons) {
            const auto view = seen_on(icon);
            first += frames == 0 && one_key(icon);
            late += !one_key(icon);
            mixed += view == "both";
            blank += view == "nothing";
        }
        if (++frames == 8) g.reader = false;
    };
    g.run();
    std::printf("%d other objects, first picture %d/28 keys, %d pictures, %d late, %d both, %d blank\n",
                groups * 100, first, frames, late, mixed, blank);
    CHECK(clean(g) && frames == 8 && first == 28 && !late && !mixed && !blank);
}
}  // namespace

TEST(in_time_28_icons_and_300_other_objects_in_one_update) { page_in_one_update(3); }
TEST(in_time_28_icons_and_600_other_objects_in_one_update) { page_in_one_update(6); }

TEST(in_time_replaced_icons_have_the_key_last_sent_in_every_picture) {
    Game g;
    g.duration = 3000;
    g.calls_a_frame = 2;  // two pictures between deliveries of new keys
    g.record_points = true;
    auto* root = g.item("Main");
    g.movie(hud, root);
    const auto foot = button_pictures(g.config, candidate_layout(), Context::Gameplay);
    const auto car = button_pictures(g.config, candidate_layout(), Context::Vehicle);
    const auto e = outline(key_shape(key_glyph(Key::E)));
    const auto f = outline(key_shape(key_glyph(Key::F)));
    CHECK(e != f);
    int sent = 0, frames = 0, stale = 0, mixed = 0, blank = 0, other = 0;
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (g.time < 1500) return {};
        return ++sent % 2 ? car : foot;
    };
    g.orders = [&](Movie&) {
        if (!sent || !g.reader) return;
        // One stays, one changes on the first picture after delivery, one on the next.
        if (root->children.empty()) root->children = {picture(g, 33), picture(g, 33), picture(g, 33)};
        else root->children[frames % 2 ? 2 : 1] = picture(g, 33);
    };
    g.picture_taken = [&](Movie&) {
        if (!sent || !g.reader) return;
        for (const auto* icon : root->children) {
            const auto view = seen_on(icon);
            if (view == "both") ++mixed;
            else if (view == "nothing") ++blank;
            else if (!one_key(icon)) ++other;
            else {
                const auto* key = *std::find_if(icon->children.begin(), icon->children.end(), [](const Item* c) { return c->visible; });
                stale += g.points.at(key->graphics) != (sent % 2 ? f : e);
            }
        }
        if (++frames == 120) g.reader = false;
    };
    g.run();
    std::printf("%d key changes, %d pictures, %d wrong outlines, %d both, %d blank, %d other\n",
                sent, frames, stale, mixed, blank, other);
    CHECK(clean(g) && sent == 60 && frames == 120 && !stale && !mixed && !blank && !other);
}

TEST(in_time_an_icon_hidden_when_created_has_a_key_in_its_first_visible_picture) {
    Game g;
    g.duration = 2000;
    auto* root = g.item("Main");
    g.movie(hud, root);
    Item* icon = nullptr;
    int hidden = 0, visible = 0, wrong = 0;
    g.orders = [&](Movie&) {
        if (g.time < 1500 || !g.reader) return;
        if (!icon) {
            icon = picture(g, 33);
            icon->visible = false;
            root->children.push_back(icon);
        } else if (hidden == 3) icon->visible = true;
    };
    g.picture_taken = [&](Movie&) {
        if (!icon || !g.reader) return;
        if (!icon->visible) { ++hidden; return; }
        wrong += !one_key(icon);
        if (++visible == 8) g.reader = false;
    };
    g.run();
    std::printf("%d hidden, %d visible, %d without exactly one key\n", hidden, visible, wrong);
    CHECK(clean(g) && hidden == 3 && visible == 8 && !wrong);
}

TEST(in_time_original_pictures_arriving_one_update_late_stay_behind_the_key) {
    Game g;
    g.duration = 2000;
    auto* root = g.item("Main");
    g.movie(hud, root);
    Item* icon = nullptr;
    int frames = 0, wrong = 0, mixed = 0, restored = 0;
    g.orders = [&](Movie&) {
        if (g.time < 1500 || !g.reader) return;
        if (!icon) {
            icon = g.item("Main_Button_33");
            root->children.push_back(icon);
        } else if (frames == 1) {
            icon->children.push_back(g.item("Shape"));
            icon->children.push_back(g.item("Shape"));
        }
    };
    g.picture_taken = [&](Movie&) {
        if (!icon) return;
        if (!g.reader) { restored += original(icon); return; }
        wrong += !one_key(icon);
        mixed += seen_on(icon) == "both";
        if (++frames == 8) g.reader = false;
    };
    g.run();
    std::printf("%d pictures, %d wrong, %d both, %d restored\n", frames, wrong, mixed, restored);
    CHECK(clean(g) && frames == 8 && !wrong && !mixed && restored);
}

TEST(in_time_two_menus_advance_together_and_count_a_busy_drawing) {
    Game g;
    g.duration = 2400;  // the second time report includes too_busy
    auto& a = g.movie(hud, g.item("Main"));
    auto& b = g.movie(hud, g.item("Main"));
    auto* triangle = picture(g, 33);
    auto* cross = picture(g, 30);
    constexpr int rounds = 3000;
    int round = 0;
    bool running = false, timed_out = false;
    std::atomic<int> captured = 0, originals = 0, wrong = 0;
    // At the barrier both threads are out of the previous look. The game can check its whole ring.
    std::barrier together(2, [&]() noexcept {
        if (++round % 64 == 0) g.check_held(g.held.size());
    });
    g.orders = [&](Movie& m) {
        if (!running) return;
        if (m.root->children.empty()) m.root->children.push_back(&m == &a ? triangle : cross);
        together.arrive_and_wait();
    };
    g.fill_edge = [&](bool begin) {
        if (!running || !begin || round != 1 || captured.load()) return;
        // Hold the first drawing until the other update has taken its picture without waiting forever.
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        while (!captured.load() && std::chrono::steady_clock::now() < until) std::this_thread::yield();
        timed_out = !captured.load();
    };
    g.picture_taken = [&](Movie& m) {
        if (!running) return;
        const auto* icon = m.root->children.front();
        if (original(icon)) ++originals;
        else if (!one_key(icon)) ++wrong;
        ++captured;
    };
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (g.time < 1500 || round) return {};
        running = true;
        {
            std::jthread second([&] { for (int i = 0; i < rounds; ++i) g.update(b); });
            for (int i = 0; i < rounds; ++i) g.update(a);
        }
        running = false;
        g.check_held(g.held.size());
        return {};
    };
    g.run();
    CHECK(g.of("time").size() >= 2);
    const auto busy = g.of("time").back()->find("too_busy")->number;
    std::printf("%d rounds, %d pictures, %.0f busy, %d originals, %d wrong, %d broken values\n",
                round, captured.load(), busy, originals.load(), wrong.load(), g.broken_values);
    CHECK(clean(g) && !timed_out && round == rounds && captured == 2 * rounds);
    CHECK(originals >= 1 && originals <= busy && originals < rounds && !wrong);
}

TEST(in_time_shutdown_waits_for_the_update_already_in_progress) {
    using namespace std::chrono_literals;
    Game g;
    g.duration = 2000;
    auto* active = picture(g, 33);
    auto* late = picture(g, 30);
    g.movie(hud, g.item("Main", {active}));
    auto& other = g.movie(hud, g.item("Main"));
    std::binary_semaphore entered(0), finish(0);
    std::jthread pending;
    int keys = 0, restored = 0, wrong = 0, returned = 0;
    bool waited = false, timed_out = false;
    g.orders = [&](Movie& m) {
        if (&m != &other || g.reader) return;
        m.root->children.push_back(late);
        entered.release();
        timed_out = !finish.try_acquire_for(1s);
    };
    g.picture_taken = [&](Movie& m) {
        if (&m == &other) {
            if (!g.reader && original(late)) ++returned;
        } else if (g.reader) {
            keys += one_key(active);
        } else if (original(active)) ++restored;
        else ++wrong;
    };
    g.run([&](unsigned ms) {
        g.time += ms;
        // The grace period has elapsed and the reader is waiting for the update inside orders.
        if (pending.joinable() && ms == 100 && g.word(slot_at) == g.base() + stock) {
            waited = g.word(advance_call & ~u64{7}) == g.word_before &&
                     g.word(data_begin) == AgentBox::expected_magic && !g.as_before();
            finish.release();
            pending.join();
        }
        g.frame();
        if (g.reader && keys && g.time >= 1500) {
            other.shown = false;  // the other thread now owns this menu
            g.reader = false;
            pending = std::jthread([&] { g.update(other); });
            CHECK(entered.try_acquire_for(1s));
        }
    });
    if (pending.joinable()) { finish.release(); pending.join(); }
    CHECK(clean(g) && g.lines.back().find("back")->boolean);
    for (int i = 0; i < 8; ++i) g.frame();  // still taking pictures after removal
    std::printf("waited %d, %d updates returned, %d keys, %d restored, %d wrong\n",
                waited, returned, keys, restored, wrong);
    CHECK(waited && !timed_out && returned == 1 && restored > 8 && !wrong && clean(g));
}

TEST(in_time_shutdown_leaves_the_code_if_someone_else_changed_the_call) {
    Game g;
    g.duration = 2000;
    auto* icon = picture(g, 33);
    g.movie(hud, g.item("Main", {icon}));
    std::vector<std::uint8_t> installed;
    u64 other = 0;
    g.picture_taken = [&](Movie&) {
        if (g.reader && g.time >= 1500 && one_key(icon)) g.reader = false;
        else if (!g.reader && original(icon) && !other) {
            // The last picture is back to normal. Change the destination before uninstall.
            installed.assign(g.image + agent_places[0].begin, g.image + agent_places[0].end);
            g.skip_updates = true;  // never execute the substitute
            g.image[advance_call + 1] ^= 0x40;
            other = g.word(advance_call & ~u64{7});
        }
    };
    g.run();
    g.check_held(g.held.size());
    CHECK(other && other != g.word_before && g.word(advance_call & ~u64{7}) == other);
    CHECK(!g.lines.back().find("back")->boolean && g.word(slot_at) == g.base() + stock);
    CHECK(g.word(data_begin) == AgentBox::expected_magic && !g.broken_values);
    CHECK(std::equal(installed.begin(), installed.end(), g.image + agent_places[0].begin) && !g.startup_code_is_there(0));
}

namespace {
void close_in_orders(bool detached) {
    Game g;
    g.duration = 2000;
    auto* icon = picture(g, 33);
    auto* staying = picture(g, 30);
    auto& first = g.movie(hud, g.item("Main", {icon}));
    g.movie(hud, g.item("Main", {staying}));
    bool closing = false, ready = false;
    int closed = 0, remaining = 0, wrong = 0;
    g.orders = [&](Movie& m) {
        if (&m != &first || !closing) return;
        g.retired_movie = m.movie();
        g.close(0);
        if (detached) m.at(0x14C0) = 0;
    };
    g.picture_taken = [&](Movie& m) {
        if (&m == &first) {
            if (m.shown) ready = one_key(icon);
            else {
                ++closed;
                wrong += !one_key(icon);
            }
        } else if (closing && g.reader) {
            wrong += !one_key(staying);
            if (++remaining == 32) g.reader = false;
        }
    };
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (!closing && ready && g.time >= 1500) {
            closing = true;
            // Do this update outside frame's iteration over movies. close() erases the movie there.
            g.update(first);
            g.check_held(g.held.size());
        }
        return {};
    };
    g.run();
    std::printf("detached %d, %d last picture, %d surviving pictures, %d wrong, %d late root lookups, %d closed calls, %d broken values\n",
                detached, closed, remaining, wrong, g.closed_lookups, g.closed_calls, g.broken_values);
    CHECK(clean(g) && closed == 1 && remaining == 32 && !wrong);
    CHECK(g.closed_lookups <= (detached ? 0 : 1) && !g.closed_calls);
}
}  // namespace

TEST(in_time_a_menu_detaches_during_its_own_update) { close_in_orders(true); }
TEST(in_time_a_menu_closes_during_its_own_update) { close_in_orders(false); }

TEST(in_time_an_unfinished_look_does_not_make_a_rootless_menu_repeat_its_look) {
    Game g;
    g.duration = 1400;
    g.skip_updates = true;  // leave the entry hook responsible until the explicit updates below
    auto& a = g.movie(hud, g.item("Main"));
    auto& b = g.movie(hud, nullptr);
    int before = 0, pictures = 0, lookups = 0, repeated = 0, keys = 0;
    bool testing = false;
    g.picture_taken = [&](Movie& m) {
        if (!testing) return;
        if (&m == &b) {
            ++pictures;
            lookups += m.root_lookups - before;
            repeated += m.root_lookups - before != 1;
        } else {
            for (const auto* icon : m.root->children) keys += one_key(icon);
        }
    };
    g.pictures = [&]() -> std::optional<std::vector<ButtonPicture>> {
        if (g.time < 1500 || pictures) return {};
        testing = true;
        for (int i = 0; i < 28; ++i) a.root->children.push_back(picture(g, 33));
        g.acquire(a);  // the single look on entry can only dress 20
        std::uint32_t more = 0;
        std::memcpy(&more, g.image + data_begin + offsetof(AgentBox, more), sizeof more);
        CHECK(more);
        for (int i = 0; i < 32; ++i) {
            before = b.root_lookups;
            g.update(b);
        }
        g.update(a);
        testing = false;
        return {};
    };
    g.run();
    std::printf("%d rootless pictures, %d root lookups, %d with the wrong count, %d keys on the first menu\n",
                pictures, lookups, repeated, keys);
    CHECK(clean(g) && pictures == 32 && !repeated && keys == 28);
}

namespace {
PromptPictures pause_pictures(const Config& config) {
    const auto layout = candidate_layout();
    PromptPictures menu(button_pictures(config, layout, Context::Menu));
    menu.map = button_pictures(button_keys(config, layout, Context::Map));
    return menu;
}
// Look at the drawing in the captured picture, before the next read or update can repair it.
bool shows_key(const Game& g, const Item* icon, Key key) {
    if (!one_key(icon)) return false;
    const auto points = g.points.find(icon->children.back()->graphics);
    return points != g.points.end() && points->second == outline(key_shape(key_glyph(key)));
}
}  // namespace

TEST(alarm_only_the_complete_line_uses_the_second_dpad_picture_in_every_order_of_arrival) {
    std::array<int, 3> order{10, 30, 31};
    do {
        Game g;
        g.duration = 1800;
        g.record_points = true;
        auto* line = g.item("Main");
        auto* pad = picture(g, 10);
        g.movie(hud, line);
        bool sent = false;
        int frames = 0, wrong = 0;
        g.pictures = [&]() -> std::optional<PromptPictures> {
            if (g.time < 1500 || sent) return {};
            sent = true;
            // Distinct shapes for the two tables make the first frame of a change observable.
            PromptPictures out;
            out.now.push_back({10, "L", key_shape(key_glyph(Key::L))});
            out.pair.push_back({10, "U", key_shape(key_glyph(Key::U))});
            return out;
        };
        g.orders = [&](Movie&) {
            if (!sent || !g.reader || frames % 4) return;
            if (frames < 12) {
                const int next = order[static_cast<std::size_t>(frames / 4)];
                line->children.push_back(next == 10 ? pad : picture(g, next));
            } else if (frames == 12) line->children.push_back(picture(g, 32));
            else if (frames == 16) line->children.pop_back();
        };
        g.picture_taken = [&](Movie&) {
            if (!sent || !g.reader) return;
            if (std::find(line->children.begin(), line->children.end(), pad) != line->children.end()) {
                const bool alarm = line->children.size() == 3;
                wrong += !shows_key(g, pad, alarm ? Key::U : Key::L);
            }
            if (++frames == 20) g.reader = false;
        };
        g.run();
        CHECK(clean(g) && frames == 20 && wrong == 0);
    } while (std::next_permutation(order.begin(), order.end()));
}

TEST(focus_pair_changes_both_clicks_together_and_leaves_single_clicks_and_map_alone) {
    Game g;
    g.duration = 1600;
    g.record_points = true;
    auto* l = picture(g, 16);
    auto* r = picture(g, 25);
    auto* square = picture(g, 32);
    auto* line = g.item("Main", {l, r});
    g.movie(hud, line);
    const auto clicks = [](Key left, Key right) {
        std::array<std::optional<Binding>, pad_output_count> keys{};
        keys[index(PadOutput::L3)] = Binding(left);
        keys[index(PadOutput::R3)] = Binding(right);
        return button_pictures(keys);
    };
    bool sent = false;
    int frames = 0, wrong = 0;
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (g.time < 1500 || (sent && frames != 32)) return {};
        PromptPictures out(clicks(Key::J, Key::K));
        out.map = clicks(Key::L, Key::M);
        if (!sent) out.pair = clicks(Key::P, Key::P);
        sent = true;
        return out;
    };
    g.orders = [&](Movie&) {
        if (!sent || !g.reader) return;
        l->visible = frames / 8 != 2;
        r->visible = frames / 8 != 1;
        if (frames == 24) line->children.push_back(square);
        if (frames == 32) line->children.pop_back();
    };
    g.picture_taken = [&](Movie&) {
        if (!sent || !g.reader) return;
        const auto phase = frames / 8;
        if (l->visible) wrong += !shows_key(g, l, phase == 0 ? Key::P : phase == 3 ? Key::L : Key::J);
        if (r->visible) wrong += !shows_key(g, r, phase == 0 ? Key::P : phase == 3 ? Key::M : Key::K);
        if (++frames == 40) g.reader = false;
    };
    g.run();
    CHECK(clean(g) && frames == 40 && !wrong);
}

TEST(picture_page_keeps_the_games_buttons_without_changing_the_footer) {
    Game g;
    g.duration = 1800;
    g.record_points = true;
    auto* button = picture(g, 30);
    auto* footer = picture(g, 30);
    auto* page = g.item("Page", {picture(g, 34), picture(g, 36), button});
    g.movie(hud, page);
    g.movie("MovieView (memory:$2,314637,0:str:2)", g.item("Footer", {footer}));
    int phase = -1, frames = 0, wrong = 0;
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (g.time < 1500 || phase == frames / 8) return {};
        phase = frames / 8;
        auto out = pause_pictures(g.config);
        out.page_plain = phase == 1;
        return out;
    };
    g.after_frame = [&] {
        if (phase < 0 || !g.reader) return;
        wrong += !shows_key(g, footer, Key::MouseLeft);
        wrong += phase == 1 ? seen_on(button) != "game" : !shows_key(g, button, Key::MouseLeft);
        if (++frames == 24) g.reader = false;
    };
    g.run();
    CHECK(clean(g) && frames == 24 && !wrong && original(button) && original(footer));
}

namespace {
// The page "Control Scheme" as in the owner's log: L1 and R1 above the pages come first, then the controller, with both again.
struct SchemeScreen : Game {
    Item *left = picture(*this, 34), *right = picture(*this, 36), *controller = nullptr, *root = item("Main");
    std::vector<Item*> buttons;
    int since = -1, wrong_tabs = 0, wrong_controller = 0, seen = 0;  // since: pictures since the keys were sent
    bool plain = false;
    SchemeScreen() {
        duration = 2600;
        record_points = true;
        for (const int n : {39, 34, 35, 4, 5, 7, 16, 17, 38, 36, 37, 33, 32, 31, 30, 25, 26, 6}) buttons.push_back(picture(*this, n));
        controller = item("Sprite", buttons);
        movie(hud, root);
        Game::pictures = [this]() -> std::optional<PromptPictures> {
            if (time < 1500 || since >= 0) return {};
            since = 0;
            auto out = pause_pictures(config);
            for (const auto& [n, key] : {std::pair{34u, Key::Tab}, {36u, Key::Q}, {37u, Key::MouseLeft}}) out.page.push_back({n, std::string(key_name(key)), key_shape(key_glyph(key))});
            out.page_plain = plain;
            return out;
        };
        picture_taken = [this](Movie&) {
            if (since < 0 || !reader) return;
            const auto in = [&](const Item* what) { return std::find(root->children.begin(), root->children.end(), what) != root->children.end(); };
            if (in(left)) wrong_tabs += !shows_key(*this, left, Key::Q);
            if (in(right)) wrong_tabs += !shows_key(*this, right, Key::E);
            if (in(controller)) {
                ++seen;
                if (!plain) wrong_controller += !shows_key(*this, buttons[1], Key::Tab) || !shows_key(*this, buttons[9], Key::Q);
                else wrong_controller += seen_on(buttons[1]) != "game" || seen_on(buttons[9]) != "game";
            }
        };
    }
    void add(std::initializer_list<Item*> what) { for (auto* it : what) root->children.push_back(it); }
    void remove(Item* what) { std::erase(root->children, what); }
    std::uint32_t* flags_of(const Item* icon) {  // of the node for it
        const auto nodes = word(data_begin + offsetof(AgentBox, nodes));
        std::uint32_t used = 0;
        std::memcpy(&used, image + data_begin + offsetof(AgentBox, used), 4);
        for (std::uint32_t i = 1; i < used; ++i) {
            auto* n = reinterpret_cast<WatchNode*>(nodes + i * sizeof(WatchNode));
            if (n->self.value == reinterpret_cast<u64>(icon) && !(n->flags & WatchNode::Gone)) return &n->flags;
        }
        return nullptr;
    }
};
}  // namespace

TEST(scheme_page_tabs_keep_the_keys_of_the_menu_in_every_picture_while_the_controller_has_its_own) {
    SchemeScreen g;
    g.orders = [&](Movie&) {
        if (g.since < 0 || !g.reader) return;
        const auto n = g.since++;
        if (n == 0) g.add({g.left, g.right});
        if (n == 10 || n == 60 || n == 110) g.add({g.controller});  // another page, and back
        if (n == 40 || n == 90) g.remove(g.controller);
        if (n == 140) g.reader = false;
    };
    g.run();
    std::printf("%d pictures with the controller, wrong: tabs %d, controller %d\n", g.seen, g.wrong_tabs, g.wrong_controller);
    CHECK(clean(g) && g.seen >= 88 && !g.wrong_tabs && !g.wrong_controller);
    CHECK(original(g.left) && original(g.right) && std::ranges::all_of(g.buttons, original));
}

TEST(scheme_page_tabs_that_come_with_the_controller_are_right_after_a_moment) {
    SchemeScreen g;
    int late = 0;
    g.orders = [&](Movie&) {
        if (g.since < 0 || !g.reader) return;
        const auto n = g.since++;
        if (n == 0) g.add({g.left, g.right, g.controller});
        if (n == 8) late = std::exchange(g.wrong_tabs, 0);
        if (n == 60) g.reader = false;
    };
    g.run();
    std::printf("wrong tab icons in the first 8 pictures: %d\n", late);
    CHECK(clean(g) && !g.wrong_tabs && !g.wrong_controller && late < 16);
}

TEST(scheme_page_tabs_get_their_number_again_when_the_game_wrote_at_the_same_time_or_brings_them_back) {
    SchemeScreen g;
    int lost = 0;
    g.orders = [&](Movie&) {
        if (g.since < 0 || !g.reader) return;
        const auto n = g.since++;
        if (n == 0) g.add({g.left, g.right});
        if (n == 10) {
            auto* flags = g.flags_of(g.left);
            CHECK(flags && *flags >> WatchNode::number_shift == Recipe::tab_left);
            *flags = (*flags & 0xffff) | 34u << WatchNode::number_shift;
            ++lost;
        }
        if (n == 14) { CHECK(*g.flags_of(g.left) >> WatchNode::number_shift == Recipe::tab_left); g.remove(g.left); g.remove(g.right); }
        if (n == 18) g.add({g.left, g.right});
        if (n == 24) g.add({g.controller});
        if (n == 60) g.reader = false;
    };
    g.run();
    CHECK(clean(g) && lost == 1 && g.seen >= 30 && !g.wrong_tabs && !g.wrong_controller);
}

TEST(scheme_page_tabs_show_the_keys_of_the_menu_over_a_page_with_the_games_pictures) {
    SchemeScreen g;
    g.plain = true;
    g.orders = [&](Movie&) {
        if (g.since < 0 || !g.reader) return;
        const auto n = g.since++;
        if (n == 0) g.add({g.left, g.right});
        if (n == 10) g.add({g.controller});
        if (n == 50) g.reader = false;
    };
    g.run();
    CHECK(clean(g) && g.seen >= 38 && !g.wrong_tabs && !g.wrong_controller);
}

TEST(scheme_page_l1_and_r1_after_any_part_of_the_controller_are_never_taken_for_the_tabs) {
    SchemeScreen g;
    g.orders = [&](Movie&) {
        if (g.since < 0 || !g.reader) return;
        const auto n = g.since++;
        if (n == 0) g.add({g.controller});
        if (n == 30) {
            for (const auto at : {1u, 9u}) CHECK(*g.flags_of(g.buttons[at]) >> WatchNode::number_shift == (at == 1 ? 34u : 36u));
            g.reader = false;
        }
    };
    g.run();
    CHECK(clean(g) && g.seen >= 28 && !g.wrong_controller);
}

TEST(every_icon_existing_keys_wait_for_confirmation_and_new_menu_icons_start_with_menu_keys) {
    Game g;
    g.duration = 2000;
    g.record_points = true;
    auto* triangle = picture(g, 33);
    auto* cross = picture(g, 30);
    auto* root = g.item("Main", {triangle, cross});
    g.movie(hud, root);
    u64 playing = 0, options = 0, made = 0, confirmed = 0;
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (g.time < 1500) return {};
        if (!playing) {
            playing = g.time;
            return button_pictures(g.config, candidate_layout(), Context::Gameplay);
        }
        if (!options && g.time >= playing + 60) {
            options = g.time;
            auto next = pause_pictures(g.config);
            next.soon = true;
            return next;
        }
        if (made && !confirmed && g.time >= made + 60) {
            confirmed = g.time;
            return pause_pictures(g.config);
        }
        return {};
    };
    g.orders = [&](Movie&) {
        if (!options || made || g.time < options + 130) return;
        made = g.time;
        root->children.push_back(picture(g, 33));
        root->children.push_back(picture(g, 30));
    };
    int before = 0, waiting = 0, settling = 0, paused = 0, wrong = 0;
    g.picture_taken = [&](Movie&) {
        if (!playing || !g.reader) return;
        wrong += !shows_key(g, triangle, confirmed ? Key::Y : Key::E);
        wrong += !shows_key(g, cross, confirmed ? Key::MouseLeft : Key::Space);
        if (made) {
            wrong += !shows_key(g, root->children.at(2), Key::Y);
            wrong += !shows_key(g, root->children.at(3), Key::MouseLeft);
        }
        if (!options) ++before;
        else if (!made) ++waiting;
        else if (!confirmed) ++settling;
        else if (++paused == 15) g.reader = false;
    };
    g.run([&](unsigned ms) {
        g.time += ms;
        if (options && !made && g.time > options + 130) g.time = options + 130;  // make a picture between reader ticks
        g.frame();
    });
    CHECK(clean(g) && options == playing + 60 && made == options + 130 && confirmed == made + 60);
    std::printf("playing %d, opening %d, settling %d, paused %d, wrong %d\n", before, waiting, settling, paused, wrong);
    CHECK(before == 15 && waiting > 0 && settling == 16 && paused == 15 && !wrong);  // creation, then 15 more at 4 ms
    CHECK(std::ranges::all_of(root->children, original));
}

TEST(every_icon_closing_menu_keeps_esc_and_e_while_new_gameplay_icons_get_their_keys_at_once) {
    Game g;
    g.duration = 3500;
    g.record_points = true;
    auto* back = picture(g, 31);
    auto* next_tab = picture(g, 36);
    auto* staying = picture(g, 36);
    auto* root = g.item("Main", {back, next_tab, staying});
    g.movie(hud, root);
    u64 menu = 0, closing = 0, released = 0;
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (g.time < 1500) return {};
        if (!menu) {
            menu = g.time;
            return pause_pictures(g.config);
        }
        if (!closing && g.time >= menu + 80) closing = g.time;
        if (!closing || released || (g.time - closing) % 500 != 0) return {};
        PromptPictures play(button_pictures(g.config, candidate_layout(), Context::Gameplay));
        play.soon = g.time < closing + 1000;
        if (!play.soon) released = g.time;
        return play;
    };
    Item* crouch = nullptr;
    g.orders = [&](Movie&) {
        if (!closing || !g.reader) return;
        if (!crouch && g.time >= closing + 120) {
            crouch = picture(g, 31);  // same number as Back, made after the last menu frame
            root->children.push_back(crouch);
        }
        if (g.time == closing + 1004) root->children = {staying, crouch};
    };
    int faded = 0, both = 0, changes = 0, wrong = 0, after = 0;
    bool was_q = false;
    g.picture_taken = [&](Movie&) {
        if (!menu || !g.reader) return;
        if (root->children.front() == back) {
            wrong += !shows_key(g, back, Key::Escape);
            wrong += !shows_key(g, next_tab, Key::E);
            if (closing) ++faded;
            if (crouch) ++both;
        }
        if (crouch) wrong += !shows_key(g, crouch, Key::LCtrl);
        const bool q = shows_key(g, staying, Key::Q);
        changes += q != was_q;
        was_q = q;
        wrong += released ? !q : !shows_key(g, staying, Key::E);
        if (released && ++after == 16) g.reader = false;
    };
    g.run();
    CHECK(clean(g) && closing == menu + 80 && released == closing + 1000);
    CHECK(faded == 250 && both == 221 && changes == 1 && after == 16 && !wrong);
    CHECK(original(staying) && original(crouch));
}

TEST(shop_the_first_picture_and_every_one_after_it_follow_when_the_prompts_were_made) {
    for (auto page : {Context::Gameplay, Context::Vehicle, Context::Menu}) {
        Game g;
        g.duration = 3000;
        g.record_points = true;
        auto* root = g.item("Main");
        g.movie(hud, root);
        const bool inside = page == Context::Menu;
        const auto play = inside ? Context::Gameplay : page;
        const Key expected[] = {inside ? Key::Q : Key::Tab, inside ? Key::E : play == Context::Vehicle ? Key::MouseLeft : Key::Q,
                                inside ? Key::Escape : Key::LCtrl, inside ? Key::MouseLeft : Key::Space};
        u64 circle = 0;
        bool predicted = false, confirmed = false;
        g.pictures = [&]() -> std::optional<PromptPictures> {
            if (g.time < 1500) return {};
            if (!circle) {
                circle = g.time + 80;
                return pause_pictures(g.config);
            }
            if (g.time < circle + 256 || confirmed) return {};
            // Another button at +400 ms keeps the pause page. Otherwise the last menu frame is at +640 ms.
            if (g.time >= circle + (inside ? 400 : 1640)) confirmed = true;
            else if (predicted) return {};
            if (confirmed && inside) return pause_pictures(g.config);
            PromptPictures next(button_pictures(g.config, candidate_layout(), play));
            next.soon = !confirmed;
            predicted = true;
            return next;
        };
        const int numbers[] = {34, 36, 31, 30};
        g.orders = [&](Movie&) {
            if (!circle || !g.reader) return;
            while (root->children.size() < std::size(numbers)) {
                const auto i = root->children.size();
                if (g.time < circle + (inside ? 95 : 500 + i * 10)) break;
                root->children.push_back(picture(g, numbers[i]));
            }
        };
        u64 first = 0, last = 0;
        int wrong = 0, after = 0;
        g.picture_taken = [&](Movie&) {
            if (!g.reader || root->children.empty()) return;
            if (!first) first = g.time;
            if (!last && root->children.size() == std::size(numbers)) last = g.time;
            for (std::size_t i = 0; i < root->children.size(); ++i)
                wrong += !shows_key(g, root->children[i], expected[i]);
            if (confirmed && ++after == 20) g.reader = false;
        };
        g.run([&](unsigned ms) {
            const auto end = g.time + ms;
            // The game can make a new picture between two 4 ms reads.
            for (auto delay : {95u, 510u, 530u}) {
                if (circle && g.time < circle + delay && circle + delay < end) {
                    g.time = circle + delay;
                    g.frame();
                }
            }
            g.time = end;
            g.frame();
        });
        CHECK(clean(g) && predicted && confirmed && after == 20);
        CHECK(first == circle + (inside ? 95 : 500) && last == circle + (inside ? 95 : 530));
        CHECK(!wrong && std::ranges::all_of(root->children, original));
    }
}

namespace {
void check_shop_list(unsigned others, bool slow, bool stop_inside) {
    Game g;
    g.duration = 1800;
    if (slow) g.most_memory = 512 << 10;
    g.movie(hud, g.item("Already open", {picture(g, 10)}));
    for (unsigned i = 0; i < others; ++i)
        g.movie("MovieView (memory:$" + std::to_string(i + 2) + ",824569,0:str:2)", g.item("Other"));
    std::vector<bool> states;
    bool added = false;
    g.shop = [&](bool open, bool) {
        CHECK(!open || added);
        if (states.empty() || open != states.back()) states.push_back(open);
    };
    g.each_frame = [&] {
        if (!added && g.time >= 1500) {
            added = true;
            g.movie("MovieView (memory:$30,314637,0:str:30)", g.item("Shop", {picture(g, 11)}));
        }
        if (!stop_inside && g.time >= 2000 && g.movies.size() == others + 2) g.close(others + 1);
    };
    g.run();
    CHECK(clean(g) && added);
    CHECK(std::ranges::count(states, true) == 1);
    CHECK(states == std::vector<bool>{false, true, false});
}
}  // namespace
TEST(shop_on_foot_needs_a_page_with_both_tabs_that_is_not_the_usual_display) {
    struct Case { std::vector<int> pictures; bool open, tabs; };
    for (const auto& c : {Case{{34, 36}, true, true}, Case{{34, 36, 25}, true, true}, Case{{10, 34, 36}, true, true}, Case{{10}, true, false},
                          Case{{34}, false, false}, Case{{36}, false, false}, Case{{30, 31}, false, false},
                          // The game's usual display, made anew after loading
                          Case{{32, 33, 34, 36}, false, false}, Case{{10, 32}, false, false}, Case{{34, 35, 36, 37}, false, false}}) {
        Game g;
        g.duration = 2400;
        g.movie(hud, g.item("Already open", {picture(g, 34), picture(g, 36)}));  // from before we came
        bool added = false, open = false, tabs = false;
        g.shop = [&](bool o, bool t) { CHECK(!o || added); CHECK(!t || o); open |= o; tabs |= t; };
        g.each_frame = [&] {
            if (added || g.time < 1500) return;  // earlier the menus may not have been read once
            added = true;
            std::vector<Item*> all;
            for (const auto n : c.pictures) all.push_back(picture(g, n));
            g.movie("MovieView (memory:$30,314637,0:str:30)", g.item("Page", all));
        };
        g.run();
        CHECK(clean(g) && added && open == c.open && tabs == c.tabs);
    }
}
TEST(shop_only_a_later_list_counts_and_closing_it_ends_the_signal) { check_shop_list(1, false, false); }
TEST(shop_stopping_the_reader_while_inside_sends_closed) { check_shop_list(1, false, true); }
TEST(shop_late_lists_are_seen_when_other_menus_fill_their_share) { check_shop_list(13, false, false); }
TEST(shop_late_lists_are_seen_with_a_smaller_drawing_area) { check_shop_list(1, true, false); }

TEST(both_triggers_requires_circle_and_both_triggers_and_rejects_each_of_the_four_other_buttons) {
    for (int extra = -1; extra < 64; ++extra) {
        Game g;
        g.duration = 1000;
        auto* line = g.item("Main", {picture(g, 31), picture(g, 35), picture(g, 37)});
        if (extra >= 0) line->children.push_back(picture(g, extra));
        g.movie(hud, line);
        const bool expected = extra != 32 && extra != 33 && extra != 34 && extra != 36;
        std::vector<bool> states;
        g.triggers = [&](bool both) { if (g.time >= 1500) states.push_back(both); };
        g.run();
        CHECK(clean(g) && states.size() > 2 && !states.back());  // closing always clears the signal
        states.pop_back();
        CHECK(std::all_of(states.begin(), states.end(), [&](bool both) { return both == expected; }));
    }
}

TEST(list_is_cross_and_circle_in_one_line_with_nothing_but_square_triangle_r2_and_the_dpad) {
    for (int extra = -1; extra < 40; ++extra) {
        Game g;
        g.duration = 1000;
        auto* line = g.item("Main", {picture(g, 30), picture(g, 31)});
        if (extra >= 0) line->children.push_back(picture(g, extra));
        g.movie(hud, line);
        const bool expected = extra < 0 || (extra >= 4 && extra <= 11) || (extra >= 30 && extra <= 33) || extra == 37;
        std::vector<bool> states;
        g.list_open = [&](bool open) { if (g.time >= 1500) states.push_back(open); };
        g.run();
        CHECK(clean(g) && states.size() > 2 && !states.back());  // closing always clears the signal
        states.pop_back();
        CHECK(std::all_of(states.begin(), states.end(), [&](bool open) { return open == expected; }));
    }
}
TEST(list_goes_on_while_a_row_is_made_anew_and_needs_both_in_the_same_line) {
    Game g;
    g.duration = 3000;
    auto* cross = picture(g, 30);
    g.movie(hud, g.item("Main", {picture(g, 31), cross}));
    g.movie("MovieView (memory:$2,314637,0:str:1)", g.item("Main", {picture(g, 30)}));  // alone in another one
    g.each_frame = [&] { cross->visible = (g.time >= 1600 && g.time < 2000) || (g.time >= 2300 && g.time < 2700); };
    std::vector<std::pair<bool, u64>> states;
    g.list_open = [&](bool open) { if (g.time >= 1400 && (states.empty() || open != states.back().first)) states.emplace_back(open, g.time); };
    g.run();
    CHECK(clean(g) && states.size() == 3 && !states[0].first && states[1].first && !states[2].first);
    CHECK(states[2].second >= 3000 && states[2].second < 3250);
}
TEST(both_triggers_only_counts_visible_icons_in_the_same_menu) {
    for (int missing : {31, 35, 37}) {
        Game g;
        g.duration = 1800;
        auto* line = g.item("Main");
        for (int n : {31, 35, 37}) if (n != missing) line->children.push_back(picture(g, n));
        auto* third = picture(g, missing);
        auto* wrong = picture(g, 32);
        line->children.push_back(third);
        line->children.push_back(wrong);
        g.movie(hud, line);
        g.movie("MovieView (memory:$2,314637,0:str:1)", g.item("Main", {picture(g, missing), picture(g, 32)}));
        g.each_frame = [&] {
            third->visible = g.time >= 1600 && g.time < 2200;
            wrong->visible = g.time >= 1800 && g.time < 2000;
        };
        std::vector<bool> states;
        g.triggers = [&](bool both) {
            if (g.time >= 1400 && (states.empty() || both != states.back())) states.push_back(both);
        };
        g.run();
        CHECK(clean(g) && states == std::vector<bool>{false, true, false, true, false});
    }
}

TEST(phone_scrolls_and_scope_follow_only_their_own_visible_icons) {
    for (int number : {10, 21, 22, 27}) {
        Game g;
        g.duration = 2000;
        auto* icon = picture(g, number);
        icon->visible = false;
        auto* root = g.item("Main", {picture(g, 11), picture(g, 23), picture(g, 28), icon});
        g.movie(hud, root);
        const bool phone = number != 10;
        if (phone) g.movie("MovieView (memory:$3,1379793,0:str:3)", g.item("Phone"));
        g.each_frame = [&] {
            if (!g.reader) return;
            icon->visible = (g.time >= 1500 && g.time < 1700) || g.time >= 1900;
            if (g.time >= 2100 && root->children.back() == icon) root->children.pop_back();
            if (g.time >= 2300) g.reader = false;
        };
        bool open = false, scrolls = false, scope = false;
        g.phone = [&](bool now, bool can_scroll) { open = now; scrolls = can_scroll; };
        std::vector<bool> states;
        g.scope = [&](bool there) {
            scope = there;
            if (!g.reader || g.time < 1350) return;
            CHECK(open == phone);
            CHECK(phone ? !scope : !scrolls);
            const bool seen = phone ? scrolls : scope;
            if (states.empty() || seen != states.back()) states.push_back(seen);
        };
        g.run();
        CHECK(clean(g) && !open && !scrolls && !scope);
        CHECK(states == std::vector<bool>{false, true, false, true, false});
    }
}

TEST(phone_file_reports_open_and_closed_and_the_drawings_follow_the_wheel_hint) {
    Game g;
    g.duration = 2000;
    g.record_points = true;
    auto* root = g.item("Main", {picture(g, 21), picture(g, 22), picture(g, 27)});
    g.movie(hud, root);
    g.movie("MovieView (memory:$2,13797930,0:str:2)", g.item("Other"));  // similar number
    g.each_frame = [&] {
        if (!g.reader) return;
        const bool phone = (g.time >= 1500 && g.time < 1700) || g.time >= 1900;
        if (phone && g.movies.size() == 2) g.movie("MovieView (memory:$3,1379793,0:str:3)", g.item("Phone"));
        if (!phone && g.movies.size() == 3) g.close(2);
        if (g.time >= 2100) g.reader = false;  // stop with the phone still open
    };
    bool open = false, sent = false;
    std::vector<u64> changes;
    g.phone = [&](bool now, bool scrolls) {
        CHECK(scrolls == now);  // all three icons stay visible even when the phone closes
        if (now != open) changes.push_back(g.time);
        open = now;
    };
    const auto layout = candidate_layout();
    const auto keys = button_keys(g.config, layout, Context::Gameplay);
    const auto mouse = layout.mouse_on(Context::Gameplay);
    const auto ordinary = button_pictures(keys, mouse);
    const auto phone = button_pictures(keys, mouse, PadLayout::Stick::Right);
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (open == sent) return {};
        sent = open;
        return sent ? phone : ordinary;
    };
    int up = 0, away = 0, wrong = 0;
    g.picture_taken = [&](Movie& m) {
        if (m.root != root || !g.reader || g.time < 1500) return;
        const auto& pictures = sent ? phone : ordinary;
        for (auto number : {21u, 22u, 27u}) {
            const auto* icon = root->children[number == 27 ? 2 : number - 21];
            const auto want = std::ranges::find(pictures, number, &ButtonPicture::number);
            wrong += want == pictures.end() || !one_key(icon) ||
                     g.points[icon->children.back()->graphics] != outline(want->shape);
        }
        if (sent) ++up;
        else ++away;
    };
    g.run();
    std::printf("changes %zu, phone %d, away %d, wrong %d\n", changes.size(), up, away, wrong);
    CHECK(clean(g));
    CHECK(changes.size() == 4 && !open);
    CHECK(changes[0] >= 1500 && changes[0] <= 1532 && changes[1] >= 1700 && changes[1] <= 1732);
    CHECK(changes[2] >= 1900 && changes[2] <= 1932 && changes[3] >= 2100);
    CHECK(up > 0 && away > 0 && !wrong);
    CHECK(std::ranges::all_of(root->children, original));
}

TEST(every_icon_pause_to_map_and_back_uses_each_pages_keys_in_its_first_picture) {
    Game g;
    g.duration = 1600;
    g.record_points = true;
    auto* cross = picture(g, 30);
    auto* square = picture(g, 32);
    auto* root = g.item("Main", {cross, square, picture(g, 33)});
    g.movie(hud, root);
    bool sent = false;
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (g.time < 1500 || sent) return {};
        sent = true;
        return pause_pictures(g.config);  // no further message on either page change
    };
    int frames = 0, wrong = 0;
    g.orders = [&](Movie&) {
        if (!sent || !g.reader) return;
        if (frames == 8) root->children.back() = picture(g, 16);
        if (frames == 16) root->children.back() = picture(g, 33);
    };
    g.picture_taken = [&](Movie&) {
        if (!sent || !g.reader) return;
        const bool map = frames >= 8 && frames < 16;
        wrong += !shows_key(g, cross, map ? Key::Enter : Key::MouseLeft);
        wrong += !shows_key(g, square, map ? Key::MouseMiddle : Key::R);
        wrong += !shows_key(g, root->children.back(), map ? Key::C : Key::Y);
        if (++frames == 24) g.reader = false;
    };
    g.run();
    CHECK(clean(g) && frames == 24 && !wrong);
    CHECK(std::ranges::all_of(root->children, original));
}

TEST(every_icon_hud_824569_shows_l1_and_r1_from_the_first_picture) {
    Game g;
    g.record_points = true;
    g.duration = 1600;
    g.movie(hud, g.item("Main"));
    auto& tabs = g.movie("MovieView (memory:$2,824569,0:str:2)", g.item("Tabs"));
    int frames = 0, wrong = 0;
    bool sent = false;
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (g.time < 1500 || sent) return {};
        sent = true;
        return pause_pictures(g.config);
    };
    g.orders = [&](Movie& m) {
        if (&m == &tabs && sent && !frames) m.root->children = {picture(g, 34), picture(g, 36)};
    };
    g.picture_taken = [&](Movie& m) {
        if (&m != &tabs || !sent || !g.reader) return;
        wrong += !shows_key(g, m.root->children.at(0), Key::Q);
        wrong += !shows_key(g, m.root->children.at(1), Key::E);
        if (++frames == 16) g.reader = false;
    };
    g.run();
    CHECK(clean(g) && frames == 16 && !wrong);
    CHECK(std::ranges::all_of(tabs.root->children, original));
}

TEST(every_icon_a_5000_object_hud_leaves_room_for_the_prompts_in_their_first_picture) {
    Game g;
    g.duration = 1800;
    g.most_memory = small_room;  // 1 MiB, fewer than 5000 places after the reservations
    g.record_points = true;
    auto* overlay = g.item("Hud");
    for (int i = 0; i < 20; ++i) {
        auto* row = g.item("Row");
        for (int j = 0; j < 249; ++j) row->children.push_back(g.item("Shape"));
        overlay->children.push_back(row);
    }
    auto& large = g.movie("MovieView (memory:$2,824569,0:str:2)", overlay);
    auto& prompts = g.movie(hud, g.item("Main"));
    int frames = 0, wrong = 0;
    g.orders = [&](Movie& m) {
        if (&m != &prompts || g.time < 1500 || !m.root->children.empty()) return;
        for (int i = 0; i < 28; ++i) m.root->children.push_back(picture(g, i % 2 ? 33 : 30));
    };
    g.picture_taken = [&](Movie& m) {
        if (&m != &prompts || !g.reader || m.root->children.empty()) return;
        for (std::size_t i = 0; i < m.root->children.size(); ++i)
            wrong += !shows_key(g, m.root->children[i], i % 2 ? Key::E : Key::Space);
        ++frames;
    };
    g.after_frame = [&] {
        if (!g.reader || frames != 16) return;
        WatchedMenu menus[AgentBox::most_menus];
        const auto address = g.word(data_begin + offsetof(AgentBox, menus));
        CHECK(g.read(address, {reinterpret_cast<std::uint8_t*>(menus), sizeof menus}));
        const auto other = std::ranges::find(menus, large.object(), &WatchedMenu::object);
        const auto main = std::ranges::find(menus, prompts.object(), &WatchedMenu::object);
        CHECK(other != std::end(menus) && main != std::end(menus));
        CHECK(other->most == 1200 && other->live > 500 && other->live <= other->most);
        CHECK(main->most == 0 && main->live == 29);
        g.reader = false;
    };
    g.run();
    CHECK(clean(g) && frames == 16 && !wrong);
    CHECK(std::ranges::all_of(prompts.root->children, original));
}

TEST(every_icon_all_four_tables_fit_in_each_half_for_every_context) {
    Game g;
    g.duration = 1800;
    g.most_memory = small_room;
    g.movie(hud, g.item("Main"));
    const auto layout = candidate_layout();
    std::vector<PromptPictures> tables;
    for (auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        auto config = default_config(keyboard);
        if (keyboard == KeyboardLayout::Compact) config.edit(Context::Menu, Action::TabLeft) = {Key::Mouse4};
        const auto map = button_pictures(button_keys(config, layout, Context::Map));
        for (std::size_t i = 0; i < context_count; ++i) {
            auto& pictures = tables.emplace_back(button_pictures(config, layout, static_cast<Context>(i)));
            pictures.map = map;  // include the second set even in contexts that normally repeat the first
            pictures.pair = button_pictures(config, layout, Context::Menu);
            pictures.page = button_pictures(config, layout, Context::Plane);
            pictures.page_plain = i % 2 != 0;
            CHECK(!pictures.page.empty() && !pictures.pair.empty());
        }
    }
    std::size_t sent = 0, checked = 0;
    std::set<u64> halves;
    constexpr u64 bytes = 0x24000;
    u64 largest = 0;
    g.pictures = [&]() -> std::optional<PromptPictures> {
        if (g.time < 1500 || sent == tables.size()) return {};
        return tables.at(sent++);
    };
    g.map = [&](bool) {  // after the reader publishes the table, before the next update
        if (sent == checked) return;
        const auto base = g.word(data_begin + offsetof(AgentBox, recipes));
        halves.insert(base);
        Recipe recipes[Recipe::tables][Recipe::most];
        CHECK(g.read(base, {reinterpret_cast<std::uint8_t*>(recipes), sizeof recipes}));
        const auto& expected = tables.at(checked++);
        static_assert(Recipe::tables == 4 && KeyTable::Plain == 3);
        const std::array sets{&expected.now, &expected.map, &expected.pair, &expected.page};
        for (unsigned which = 0; which < Recipe::tables; ++which) {
            if (which == KeyTable::Plain && expected.page_plain) {
                for (std::size_t n = 0; n < Recipe::tab_left; ++n) CHECK(!recipes[which][n].id && !recipes[which][n].size && !recipes[which][n].shape);
                continue;
            }
            for (const auto& p : *sets[which]) {
                CHECK(p.number < Recipe::tab_left);
                const auto& r = recipes[which][p.number];
                if (!r.id || r.size != p.shape.size())
                    fail_check(__FILE__, __LINE__, "missing picture " + p.key + " #" + std::to_string(p.number) +
                               " in set " + std::to_string(checked - 1) + " table " + std::to_string(which));
                CHECK(r.shape >= base + sizeof recipes && r.shape + p.shape.size_bytes() <= base + bytes);
                CHECK(std::memcmp(reinterpret_cast<const void*>(r.shape), p.shape.data(), p.shape.size_bytes()) == 0);
                largest = std::max(largest, r.shape - base + p.shape.size_bytes());
            }
        }
        if (checked == tables.size()) g.reader = false;
    };
    g.run();
    std::printf("%zu sets of tables, largest %llu bytes out of %llu\n", checked, static_cast<unsigned long long>(largest),
                static_cast<unsigned long long>(bytes));
    CHECK(clean(g) && checked == tables.size());
    CHECK(halves.size() == 2 && *halves.rbegin() - *halves.begin() == bytes);
}

namespace {
// The pointer is a direct child, unlike a key drawn inside a button.
Item* visible_pointer(const Item* root) {
    Item* found = nullptr;
    for (auto* child : root->children) {
        if (!child->visible || !child->graphics || child->graphics->drawn.empty()) continue;
        CHECK(child->kind == "Shape" && !found);
        found = child;
    }
    return found;
}

void pointer_clean(Game& g) {
    CHECK(clean(g));
    for (const auto& m : g.movies) CHECK(!visible_pointer(m->root));
    const auto hidden = g.of("hidden");
    CHECK(hidden.size() == 1);
    std::printf("ptr hidden %.0f, gone %.0f, left %.0f\n", hidden[0]->find("hidden")->number,
                hidden[0]->find("gone")->number, hidden[0]->find("left")->number);
    CHECK(hidden[0]->find("left")->number == 0);
}

void failed_pointer(bool add, bool persistent) {
    Game g;
    g.duration = 4000;
    auto* root = g.item("Main");
    g.movie(hud, root);
    auto& fail = add ? g.add_fails : g.create_fails;
    const auto& failures = add ? g.failed_adds : g.failed_creates;
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        fail = persistent || g.time < 1750;
        return PointerAt{320, 240, true};
    };
    int shown = 0, false_reports = 0;
    g.pointer_drawn = [&](bool drawn) { false_reports += drawn && !visible_pointer(root); };
    g.picture_taken = [&](Movie&) {
        if (auto* p = visible_pointer(root)) {
            CHECK(!fail && p->x == 320 && p->y == 240);
            ++shown;
        }
    };
    g.run();
    std::printf("ptr failures %d, shown frames %d, reported shown %zu, false reports %d\n",
                failures, shown, g.of("pointer_shown").size(), false_reports);
    pointer_clean(g);
    CHECK(failures > 0);
    CHECK(!false_reports);
    if (persistent) CHECK(!shown && g.of("pointer_shown").empty());
    else CHECK(shown > 0 && g.of("pointer_shown").size() == 1);
}
}  // namespace

TEST(pointer_create_failure_recovers) { failed_pointer(false, false); }
TEST(pointer_create_failure_persists) { failed_pointer(false, true); }
TEST(pointer_add_child_failure_recovers) { failed_pointer(true, false); }
TEST(pointer_add_child_failure_persists) { failed_pointer(true, true); }

TEST(pointer_removed_from_the_root_returns_while_moving_or_standing_still) {
    for (bool moving : {true, false}) {
        Game g;
        g.duration = 2400;
        auto* root = g.item("Main");
        g.movie(hud, root);
        u64 removed = 0, back = 0;
        Item* original_arrow = nullptr;
        bool lost = false;
        PointerAt want{135, 250, true};
        g.pointer = [&]() -> std::optional<PointerAt> {
            if (g.time < 1500) return {};
            return want;
        };
        g.pointer_drawn = [&](bool drawn) {
            if (!g.reader) return;
            if (!drawn && removed) lost = true;
            if (!drawn || !visible_pointer(root)) return;
            auto* p = visible_pointer(root);
            CHECK(p->x == want.x && p->y == want.y);
            if (!removed) {
                original_arrow = p;
                removed = g.time;
                std::erase(root->children, p);
            } else {
                CHECK(p == original_arrow && root->children.size() == 1);
                back = g.time;
                g.reader = false;
            }
        };
        g.after_frame = [&] { if (moving && removed && !visible_pointer(root)) ++want.x; };
        g.run();
        pointer_clean(g);
        CHECK(removed && lost && back > removed && back - removed <= 540);  // checked every 500 ms, moving or still
    }
}

namespace {
void remake_pointer(bool same_movie, bool stop) {
    Game g;
    g.duration = 3200;
    auto* root = g.item("Main");
    g.movie(hud, root);
    auto* next = g.item("Main");
    bool replaced = false, returned = false;
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        return PointerAt{replaced ? 901. : 899., 204, true};
    };
    g.after_frame = [&] {
        if (!g.reader) return;
        if (!replaced && visible_pointer(root)) {
            replaced = true;
            if (same_movie) {
                g.empty_movie(0);
                g.movies[0]->root = next;
            } else {
                g.close(0);
                g.movie(hud, next);
            }
            if (stop) g.reader = false;
        } else if (auto* p = visible_pointer(next)) {
            CHECK(p->x == 901 && p->y == 204);
            returned = true;
            g.reader = false;
        }
    };
    g.run();
    pointer_clean(g);
    CHECK(replaced && returned == !stop && !g.closed_calls && !g.closed_lookups);
}
}  // namespace

TEST(pointer_movie_closes_while_visible) { remake_pointer(false, false); }
TEST(pointer_movie_rebuilt_in_place_while_visible) { remake_pointer(true, false); }
TEST(pointer_movie_closes_at_shutdown) { remake_pointer(false, true); }
TEST(pointer_movie_rebuilt_in_place_at_shutdown) { remake_pointer(true, true); }

TEST(pointer_unshown_menu_cannot_check_the_shape_and_recovers_on_return) {
    Game g;
    g.duration = 3200;
    auto* root = g.item("Main");
    auto& m = g.movie(hud, root);
    u64 away = 0, failed = 0, returned = 0;
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        return PointerAt{away ? 800. : 700., 444, true};
    };
    u64 first = 0;
    g.each_frame = [&] {
        if (first && !away && g.time >= first + 400) {
            away = g.time;
            m.shown = false;  // leave just before the periodic contains call
        }
        if (away && g.time >= away + 1800) m.shown = true;
    };
    g.pointer_drawn = [&](bool drawn) {
        if (drawn && !first) first = g.time;
        if (!g.reader || !away) return;
        if (!m.shown && !drawn && !failed) {
            failed = g.time;
        }
        if (drawn && m.shown) {
            CHECK(visible_pointer(root));
            if (visible_pointer(root)->x != 800) return;  // it moves there with the next picture
            returned = g.time;
            g.reader = false;
        }
    };
    g.run();
    pointer_clean(g);
    std::printf("ptr away %lu failed %lu returned %lu\n", away, failed, returned);
    CHECK(away && failed >= away && failed < away + 1200 && returned > failed);
    CHECK(g.of("unfinished").empty() && root->children.size() == 1);
}

TEST(pointer_starts_hidden_sets_coordinates_before_show_and_clears_the_drawing_at_stop) {
    Game g;
    g.duration = 1800;
    g.record_points = true;
    auto* root = g.item("Main");
    g.movie(hud, root);
    Item* arrow = nullptr;
    bool end = false, positioned = false;
    int first = 0, hidden = 0, left = 0, again = 0;
    g.adding = [&](Item* parent, Item* child) {
        CHECK(parent == root && !child->visible && child->graphics);
        if (!arrow) arrow = child;
        CHECK(child == arrow);
    };
    g.property_access = [&](Item* object, std::string_view name, bool set) {
        if (!set) return;  // the reader records places too
        CHECK(object->kind == "Shape");
        if (name == "x" || name == "y") CHECK(object == arrow && (!object->visible || g.word(data_begin + offsetof(AgentBox, pointer))));
        else CHECK(name == "visible");
    };
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500 || (g.time >= 1700 && g.time < 1800)) return {};
        if (g.time < 1700) return PointerAt{870, 605, g.time < 1600};
        return PointerAt{1919, 1079, true};
    };
    g.pointer_drawn = [&](bool drawn) {
        auto* p = visible_pointer(root);
        if (!g.reader) { end = !drawn && !g.word(data_begin + offsetof(AgentBox, pointer)); return; }
        CHECK(drawn == (p != nullptr));
        if (g.time < 1500) CHECK(!p && !arrow);
        else if (g.time < 1600) { CHECK(p && p->x == 870 && p->y == 605); ++first; }
        else if (g.time < 1700) { CHECK(!p); ++hidden; }
        else if (g.time < 1800) { CHECK(!p); ++left; }
        else {
            CHECK(p && p == arrow && p->x == 1919 && p->y == 1079);
            const auto& path = g.points.at(p->graphics);
            positioned = path.size() == 16 && path.front() == std::pair{0., 0.};
            if (++again == 8) g.reader = false;
        }
    };
    g.run();
    pointer_clean(g);
    CHECK(first && hidden && left && again == 8 && positioned && end);
    CHECK(root->children.size() == 1 && !arrow->visible && arrow->graphics->drawn.empty());
}

TEST(pointer_prefers_prompt_files_then_visible_icons_and_stays_until_the_layer_changes) {
    Game g;
    g.duration = 3000;
    auto* few = g.item("Main", {picture(g, 33), picture(g, 31), picture(g, 30)});
    few->children[1]->visible = few->children[2]->visible = false;
    auto* many = g.item("Main", {picture(g, 33), picture(g, 30)});
    auto* other = g.item("Other", {picture(g, 30), picture(g, 31), picture(g, 32), picture(g, 33)});
    g.movie(hud, few);
    g.movie("MovieView (memory:$2,314637,0:str:2)", many);
    g.movie("MovieView (memory:$3,824569,0:str:3)", other);
    unsigned layer = 0;
    bool changed = false;
    int checked = 0;
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1600) return {};
        if (g.time >= 1750 && !changed) {
            // The first file now has more visible buttons. Stay in the second until F6.
            few->children[1]->visible = few->children[2]->visible = true;
            changed = true;
        }
        return PointerAt{300, 400, true, layer};
    };
    g.pointer_drawn = [&](bool drawn) {
        if (!g.reader || g.time < 1600) return;
        CHECK(drawn);
        CHECK(bool(visible_pointer(few)) == (layer == 2));
        CHECK(bool(visible_pointer(other)) == (layer == 1));
        CHECK(bool(visible_pointer(many)) == (layer == 0 || layer == 3));
        if (layer == 3 && ++checked == 10) g.reader = false;
        layer = g.time < 2200 ? 0u : g.time < 2400 ? 1u : g.time < 2600 ? 2u : 3u;
    };
    g.run();
    pointer_clean(g);
    CHECK(changed && checked == 10 && g.of("pointer").size() == 3 && g.of("pointer_shown").size() == 4);
}

TEST(pointer_new_button_has_the_right_key_in_its_first_picture_during_continuous_motion) {
    Game g;
    g.duration = 3400;
    g.record_points = true;
    auto* root = g.item("Main");
    for (int i = 0; i < 110; ++i) root->children.push_back(g.item("Sprite"));
    g.movie(hud, root);
    unsigned created = 0, captured = 0, wrong = 0;
    Item* icon = nullptr;
    PointerAt at{100, 500, true};
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        return at;
    };
    g.orders = [&](Movie&) {
        if (!g.reader || !g.word(data_begin + offsetof(AgentBox, pointer))) return;
        if (icon) std::erase(root->children, icon);
        ++created;
        icon = picture(g, created % 2 ? 31 : 30);
        root->children.push_back(icon);
    };
    g.picture_taken = [&](Movie&) {
        if (!g.reader || !icon) return;
        wrong += !shows_key(g, icon, created % 2 ? Key::LCtrl : Key::Space);
        const auto* p = visible_pointer(root);
        wrong += !p || p->x != at.x || p->y != at.y;
        ++at.x;
        --at.y;
        if (++captured == 100) g.reader = false;
    };
    g.run();
    pointer_clean(g);
    CHECK(created == 100 && captured == created && !wrong && original(icon));
}

TEST(pointer_two_hours_of_movement_reuse_the_same_slots) {
    Game g;
    g.duration = 2 * 60 * 60 * 1000;
    g.most_memory = small_room;
    auto* root = g.item("Main", {g.item("Sprite")});
    g.movie(hud, root);
    unsigned sent = 0, received = 0;
    bool between = false;
    PointerAt at{0, 0, true};
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        return at;
    };
    g.pointer_drawn = [&](bool drawn) { between = drawn; };
    g.run([&](unsigned ms) {
        // Space out the movements, leaving waits inside a menu operation unchanged.
        const bool move = std::exchange(between, false);
        g.time += move ? 96 : ms;
        if (move) {
            ++sent;
            at = {double(sent % 1920), double(sent % 1080), true};
            g.now_and_then();
        }
        g.frame();
        if (move) {
            auto* p = visible_pointer(root);
            if (p && p->x == at.x && p->y == at.y) ++received;
        }
    });
    pointer_clean(g);
    const auto reports = g.of("time");
    CHECK(sent > 70000 && sent == received && reports.size() > 3500);
    CHECK(g.of("pointer").size() == 1);
    for (std::size_t i = 3; i < reports.size(); ++i) {
        CHECK(!reports[i]->find("full")->boolean);
        CHECK(reports[i]->find("slots")->number == reports[2]->find("slots")->number);
    }
}

TEST(pointer_scales_all_four_corners_and_the_arrow_to_the_menu_or_4k_fallback) {
    struct Size { float w, h; double width, height; };
    const Size cases[]{
        {1920, 1080, 1920, 1080}, {3840, 2160, 3840, 2160}, {2560, 1080, 2560, 1080},
        {640, 360, 640, 360}, {7680, 4320, 7680, 4320}, {0, 0, 3840, 2160},
        {639, 720, 3840, 2160}, {1280, 359, 3840, 2160}, {7681, 1080, 3840, 2160},
        {1920, 4321, 3840, 2160}, {std::numeric_limits<float>::quiet_NaN(), 1080, 3840, 2160},
    };
    for (const auto& size : cases) {
        Game g;
        g.duration = 1800;
        g.record_points = true;
        auto* root = g.item("Main");
        g.movie(hud, root).size(size.w, size.h);
        const PointerAt points[]{{0, 0, true}, {1919, 0, true}, {1919, 1079, true}, {0, 1079, true}, {960, 540, true}};
        std::size_t next = 0;
        g.pointer = [&]() -> std::optional<PointerAt> {
            if (g.time < 1500 || next == std::size(points)) return {};
            return points[next];
        };
        g.picture_taken = [&](Movie&) {
            if (!g.reader || !g.word(data_begin + offsetof(AgentBox, pointer))) return;
            const auto* p = visible_pointer(root);
            CHECK(p && next < std::size(points));
            CHECK_NEAR(p->x, points[next].x * size.width / 1920);
            CHECK_NEAR(p->y, points[next].y * size.height / 1080);
            const auto& outline = g.points.at(p->graphics);
            CHECK(outline.size() == 16 && outline.front() == std::pair{0., 0.});
            // The tip stays at the origin. Both axes of the arrow use the height, even on a wide menu.
            CHECK_NEAR(outline[1].first, std::round(381 * size.height / 1080) / 16);
            CHECK_NEAR(outline[4].second, std::round(545 * size.height / 1080) / 16);
            if (++next == std::size(points)) g.reader = false;
        };
        g.run();
        pointer_clean(g);
        CHECK(next == std::size(points));
        const auto pointers = g.of("pointer");
        CHECK(pointers.size() == 1 && pointers[0]->find("width")->number == size.width);
        CHECK(pointers[0]->find("height")->number == size.height);
    }
}

TEST(pointer_agent_matches_both_object_and_movie_even_without_a_pending_request) {
    Game g;
    g.duration = 2200;
    auto& chosen = g.movie(hud, g.item("Main"));
    auto& other = g.movie("MovieView (memory:$2,824569,0:str:2)", g.item("Other"));
    PointerAt at{312, 411, true};
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        return at;
    };
    Item* arrow = nullptr;
    std::string sets;
    bool checked = false, hidden = false, ended = false;
    const auto list = [&] { return g.word(data_begin + offsetof(AgentBox, pointer)); };
    g.property_access = [&](Item* item, std::string_view name, bool set) {
        if (!set || (name != "x" && name != "y")) return;
        CHECK(!hidden && !ended);
        if (!arrow) arrow = item;
        CHECK(item == arrow);
        sets += name;
    };
    g.pointer_drawn = [&](bool drawn) {
        if (!g.reader) { ended = !drawn && !list(); return; }
        if (!checked && drawn) {
            CHECK(list() && visible_pointer(chosen.root) == arrow);
            PointerList work;
            std::memcpy(&work, reinterpret_cast<void*>(list()), sizeof work);
            CHECK(work.object == chosen.object() && work.movie == chosen.movie());
            for (std::size_t i = 0; i < 2; ++i) {
                const auto& call = work.calls[i];
                CHECK(call.kind == MenuCall::Set && call.count == 1 && !call.out);
                CHECK(call.object == work.calls[0].object && g.held.at(call.object).value == reinterpret_cast<u64>(arrow));
                CHECK(std::string_view(reinterpret_cast<char*>(call.name)) == (i ? "y" : "x"));
                CHECK(call.args == list() + offsetof(PointerList, at) + i * sizeof(MenuValue));
                CHECK(work.at[i].type == MenuValue::number);
            }
            std::uint32_t phase = 0;
            std::memcpy(&phase, g.image + data_begin + offsetof(AgentBox, phase), sizeof phase);
            CHECK(phase == AgentBox::Idle);
            sets.clear();
            g.acquire(other);
            // Same object with a different movie, then the correct movie in the wrong object.
            std::swap(chosen.at(0x1818), other.at(0x1818));
            g.acquire(chosen);
            g.acquire(other);
            std::swap(chosen.at(0x1818), other.at(0x1818));
            CHECK(sets.empty());
            g.acquire(chosen);
            g.acquire(chosen);
            CHECK(sets == "xyxy");
            at.shown = false;
            checked = true;
        } else if (checked && !drawn) {
            hidden = true;
            CHECK(!visible_pointer(chosen.root) && !list());
            sets.clear();
            g.acquire(chosen);
            CHECK(sets.empty());
            g.reader = false;
        }
    };
    g.run();
    pointer_clean(g);
    CHECK(checked && hidden && ended);
    g.acquire(chosen);
    CHECK(sets.empty());
}

TEST(pointer_follow_runs_during_reads_writes_and_waits_and_updates_every_opening) {
    Game g;
    g.duration = 3600;
    auto* root = g.item("Main");
    for (int i = 0; i < 180; ++i) root->children.push_back(g.item("Sprite"));
    g.movie(hud, root);
    PointerAt wanted{120, 400, true};
    bool moving = false;
    unsigned reads = 0, writes = 0, waits = 0, polls = 0, frames = 0, missed = 0;
    u64 last = 0;
    // Let reads and writes take time too. Each new position is available before the next menu opening.
    const auto move = [&] {
        g.time += 2;
        wanted.x = wanted.x == 1900 ? 120 : wanted.x + 1;
        wanted.y = wanted.y == 900 ? 400 : wanted.y + 1;
    };
    g.on_access = [&](bool writing, u64) {
        if (!g.reader || !moving || g.polling) return;
        if (writing) ++writes;
        else ++reads;
        move();
    };
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        if (g.polling && moving) {
            CHECK(g.time >= last + 2);
            last = g.time;
            ++polls;
        }
        return wanted;
    };
    g.pointer_drawn = [&](bool drawn) { moving = g.reader && drawn; };
    unsigned sets = 0;
    g.property_access = [&](Item*, std::string_view name, bool set) {
        if (!moving) return;
        if (set && (name == "x" || name == "y")) ++sets;
    };
    g.picture_taken = [&](Movie&) {
        if (!moving) return;
        const auto* p = visible_pointer(root);
        missed += !p || p->x != wanted.x || p->y != wanted.y || sets != 2;
        ++frames;
    };
    g.run([&](unsigned ms) {
        if (moving) {
            // Several pictures can pass while the outside program waits for the next answer.
            for (int i = 0; i < 3; ++i) {
                if (i != 1) { move(); ++waits; g.now_and_then(); }
                sets = 0;
                g.frame();
            }
        } else { g.time += ms; g.frame(); }
    });
    pointer_clean(g);
    std::printf("ptr polls %u reads %u writes %u waits %u frames %u missed %u\n",
                polls, reads, writes, waits, frames, missed);
    CHECK(reads > 10 && writes > 5 && waits > 10 && polls >= reads + writes + waits);
    CHECK(frames > waits && !missed);
}

namespace {
void pointer_slot_reuse(bool detached) {
    Game g;
    g.duration = 2800;
    auto* before = g.item("Main");
    auto* after = g.item("Main");
    auto& menu = g.movie(hud, before);
    u64 old_slot = 0;
    bool remade = false, reuse = false, still_published = false, recovered = false;
    unsigned wrong = 0;
    const auto list = [&] { return g.word(data_begin + offsetof(AgentBox, pointer)); };
    g.pointer = [&]() -> std::optional<PointerAt> {
        if (g.time < 1500) return {};
        return PointerAt{remade ? 215. : 120., 140, true};
    };
    g.on_access = [&](bool writing, u64 at) {
        if (remade && writing && at == old_slot && !reuse) {
            reuse = true;
            still_published = list() != 0;
        }
    };
    g.property_access = [&](Item* item, std::string_view name, bool set) {
        if (!set || (name != "x" && name != "y")) return;
        if (remade) wrong += item->kind != "Shape" || !inside(menu.root, item);
    };
    g.pointer_drawn = [&](bool drawn) {
        if (!g.reader) return;
        if (!old_slot && drawn) {
            PointerList work;
            CHECK(list());
            std::memcpy(&work, reinterpret_cast<void*>(list()), sizeof work);
            old_slot = work.calls[0].object;
            if (detached) {
                std::erase(before->children, visible_pointer(before));
                return;
            }
        }
        if (old_slot && !remade && (!detached || !drawn)) {
            // The same movie opens a new root after releasing the old menu's values.
            g.empty_movie(0);
            menu.root = after;
            remade = true;
        } else if (remade && drawn && visible_pointer(after)) {
            CHECK(visible_pointer(after)->x == 215);
            recovered = true;
            g.reader = false;
        }
    };
    g.run();
    pointer_clean(g);
    std::printf("ptr slot reused %d, still published %d, wrong targets %u, recovered %d\n",
                reuse, still_published, wrong, recovered);
    CHECK(remade && reuse && recovered && !still_published && !wrong);
}
}  // namespace

TEST(pointer_list_clears_before_the_movie_reuses_a_slot) { pointer_slot_reuse(false); }
TEST(pointer_list_clears_before_reusing_a_slot_after_the_shape_was_detached) { pointer_slot_reuse(true); }

TEST(pointer_polling_coalesces_motion_until_two_ms_and_leaves_stationary_coordinates_alone) {
    Game g;
    g.duration = 1800;
    auto& m = g.movie(hud, g.item("Main"));
    PointerAt at{34, 96, true};
    g.pointer = [&] { return at; };
    u64 values = 0;
    unsigned writes = 0;
    g.on_access = [&](bool writing, u64 address) {
        if (writing && values && address == values) ++writes;
    };
    bool done = false;
    g.pointer_drawn = [&](bool drawn) {
        if (!g.reader || !drawn) return;
        const auto list = g.word(data_begin + offsetof(AgentBox, pointer));
        CHECK(list);
        values = list + offsetof(PointerList, at);
        auto* p = visible_pointer(m.root);
        CHECK(p && p->x == 34 && p->y == 96);
        const auto advance = [&](u64 ms) {
            g.time += ms;
            g.now_and_then();
            g.acquire(m);
        };
        advance(2);
        CHECK(!writes);
        at.x = 40;
        advance(1);
        CHECK(!writes && p->x == 34);
        at.x = 48;
        at.y = 121;
        advance(1);
        CHECK(writes == 1 && p->x == 48 && p->y == 121);
        advance(2);
        CHECK(writes == 1);
        done = true;
        g.reader = false;
    };
    g.run();
    pointer_clean(g);
    CHECK(done && writes == 1);
}

TEST(pointer_hiding_a_returning_menu_does_not_stop_the_new_menus_pointer) {
    Game g;
    g.duration = 3400;
    auto& first = g.movie(hud, g.item("Main"));
    auto& second = g.movie("MovieView (memory:$2,824569,0:str:2)", g.item("Other"));
    PointerAt at{144, 208, true};
    g.pointer = [&] { return at; };
    bool left = false, returned = false;
    int checked = 0;
    g.pointer_drawn = [&](bool drawn) {
        if (!g.reader || !drawn) return;
        if (!left && visible_pointer(first.root)) {
            first.shown = false;
            left = true;
        } else if (left && !returned && visible_pointer(second.root)) {
            CHECK(visible_pointer(first.root));  // it could not be hidden while away
            first.shown = true;
            returned = true;
        } else if (returned && !visible_pointer(first.root)) {
            const auto* p = visible_pointer(second.root);
            CHECK(g.word(data_begin + offsetof(AgentBox, pointer)) && p && p->x == at.x);
            at.x += 3;
            if (++checked == 20) g.reader = false;
        }
    };
    g.run();
    pointer_clean(g);
    CHECK(checked == 20 && g.of("pointer").size() == 2);
}
