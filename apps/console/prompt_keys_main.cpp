// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The button prompts of GTA VI show the player's keys. THIS CHANGES THE RUNNING GAME,
// in its memory only. Everything it does is in src/gfx/prompt_keys.cpp. docs/INGAME-PROMPTS.md
#include "agent_code.inc"
#include "tab_code.inc"
#include "../../src/json.hpp"
#include "icons/game_to_change.hpp"
#include "outbox.hpp"
#include "output.hpp"
#include "prompt_listener.hpp"
#include "scheme_page.hpp"
#include "sensitivity_tab.hpp"
#include "kbm/config.hpp"
#include "kbm/gfx/prompt_keys.hpp"
#include "kbm/layouts.hpp"
#include <algorithm>
#include <chrono>
#include <csignal>
#include <string>
#include <utility>
#include <unistd.h>

namespace {
// tools/prompt_keys.py writes the player's own keys behind the mark before it sends the program.
extern "C" __attribute__((used)) volatile const char kbm_own_keys[16384] = "KBM-OWN-KEYS-01:";
constexpr std::size_t mark = 16;
constexpr kbm::Time run_time = std::chrono::hours(12);  // the PC ends it
constexpr std::uint64_t no_limit = std::uint64_t{365} * 24 * 60 * 60 * 1000;           // the mod ends it, or its silence

// What the PC sends, a JSON line each: {"prompts":1,"op":"keys","text":CONFIG},
// {"prompts":1,"op":"now","context":ID or null,"layer":ID or ""} and {"prompts":1,"op":"stop"}.
// Once the mod on this console has spoken (prompt_link.hpp), only it counts, and "stop" from both. Then the
// PC may go. The mod sends {"prompts":1,"op":"show","keys":{BUTTON:KEY}} and "stop"; when it falls silent, it is gone.
class Wishes {
public:
    explicit Wishes(kbm::Config config) : config_(std::move(config)) { mod_.listen(); }
    [[nodiscard]] bool linked() const { return mod_.linked(); }
    [[nodiscard]] bool stopped() const { return stop_ || mod_.stopped(); }
    kbm::gfx::PromptPictures pictures() const {
        if (linked()) {
            kbm::gfx::PromptPictures out(kbm::gfx::button_pictures(mod_.keys(), mod_.mouse(), mod_.wheel(), mod_.zoom()));
            if (mod_.map_keys()) out.map = kbm::gfx::button_pictures(*mod_.map_keys());
            if (!mod_.map_keys()) {  // in play: the tip for Focus, and the time of the alarm
                auto keys = mod_.keys();
                if (const auto key = mod_.pair()) for (const auto o : {kbm::PadOutput::L3, kbm::PadOutput::R3}) keys[kbm::index(o)] = kbm::Binding(*key);
                out.pair = kbm::gfx::button_pictures(keys, mod_.mouse(), mod_.wheel(), mod_.zoom());
                out.pair.erase(std::remove_if(out.pair.begin(), out.pair.end(), [](const auto& p) { return p.number == 10; }), out.pair.end());
                if (const auto upright = std::find_if(out.pair.begin(), out.pair.end(), [](const auto& p) { return p.number == 11; }); upright != out.pair.end()) {
                    auto time = *upright;
                    time.number = 10;
                    out.pair.push_back(time);
                }
            }
            out.soon = mod_.soon();
            return out;
        }
        if (!context_) return {};  // not certain what the keys mean: the game keeps its own pictures
        return kbm::gfx::button_pictures(config_, kbm::candidate_layout(), *context_, layer_);
    }
    const std::optional<kbm::diag::PromptListener::Used>& sensitivity() const { return mod_.sensitivity(); }
    const std::optional<kbm::diag::TabKeyState>& tab() const { return mod_.tab(); }
    const std::optional<std::vector<kbm::diag::SchemeText>>& scheme() const { return mod_.scheme(); }
    void ask(const std::string& message) { mod_.ask(message); }
    void tell_shop(bool open, bool tabs) { mod_.tell_shop(open, tabs, kbm::diag::now()); }
    void tell_map(bool open) { mod_.tell_map(open, kbm::diag::now()); }
    std::optional<kbm::gfx::PointerAt> pointer() const {
        const auto p = mod_.pointer(kbm::diag::now());
        if (!p) return {};
        kbm::gfx::PointerAt at{double(p->x), double(p->y), p->shown, p->layer, {}};
        if (p->click) at.click = {p->click->id, p->click->step, double(p->click->x), double(p->click->y)};
        return at;
    }
    void tell_row(const kbm::gfx::ClickAnswer& a) {
        for (std::size_t i = 0; i < kbm::diag::row_ways.size(); ++i)
            if (kbm::diag::row_ways[i] == kbm::gfx::click_way_id(a.way)) mod_.tell_row({a.id, a.step, static_cast<kbm::diag::RowAnswer::Way>(i), a.chosen});
    }
    void tell_pointer(bool drawn) { mod_.tell_pointer(drawn, kbm::diag::now()); }
    void tell_phone(bool open, bool scrolls) { mod_.tell_phone(open, scrolls, kbm::diag::now()); }
    void tell_list(bool open) { mod_.tell_list(open, kbm::diag::now()); }
    void tell_triggers(bool both) { mod_.tell_triggers(both, kbm::diag::now()); }
    void tell_scope(bool there) { mod_.tell_scope(there, kbm::diag::now()); }
    // Since this was last asked, the pictures may have become others.
    bool changed() { return std::exchange(changed_, false); }
    // Reads what is there and does not wait.
    void read() {
        std::string part;
        for (int i = 0; i < 16 && !stop_ && !(part = kbm::diag::read_input(open_)).empty(); ++i) {
            received_ += part;
            for (std::size_t end; !stop_ && (end = received_.find('\n')) != std::string::npos; received_.erase(0, end + 1)) changed_ |= line(received_.substr(0, end));
            if (received_.size() > 64 * 1024) received_.clear();
        }
        changed_ |= mod_.read(kbm::diag::now());
    }
private:
    bool line(const std::string& text) {
        using T = kbm::Json::Type;
        const auto j = kbm::parse_json(text);
        const auto field = [&](const char* name, T type) { const auto* f = j ? j->find(name) : nullptr; return f && f->is(type) ? f : nullptr; };
        const auto* version = field("prompts", T::Number);
        const auto* op = field("op", T::String);
        if (!version || version->number != 1 || !op) return false;
        if (op->text == "stop") stop_ = true;
        if (linked()) return false;
        if (op->text == "keys") {
            const auto* config = field("text", T::String);
            auto parsed = config ? kbm::parse_config(config->text) : kbm::ParseResult{};
            if (!config || !parsed.ok()) return false;
            config_ = std::move(parsed.config);
            return true;
        }
        if (op->text != "now") return false;
        const auto* context = field("context", T::String);
        const auto* layer = field("layer", T::String);
        auto is = context ? kbm::parse_context(context->text) : std::nullopt;
        std::optional<kbm::Layer> open;
        if (layer && !layer->text.empty()) {
            const auto scope = kbm::parse_scope(layer->text);
            for (std::size_t l = 0; scope && l < kbm::layer_count; ++l)
                if (*scope == kbm::Scope{static_cast<kbm::Layer>(l)}) open = static_cast<kbm::Layer>(l);
        }
        if (layer && !layer->text.empty() && !open) is = std::nullopt;  // one this program does not know
        const bool changed = is != context_ || open != layer_;
        context_ = is;
        layer_ = open;
        return changed;
    }
    kbm::diag::PromptListener mod_;
    kbm::Config config_;
    std::optional<kbm::Context> context_ = kbm::Context::Gameplay;
    std::optional<kbm::Layer> layer_;
    std::string received_;
    bool open_ = true, stop_ = false, changed_ = false;
};
}  // namespace

int main() {
    using namespace std::chrono;
    std::signal(SIGPIPE, SIG_IGN);  // when the PC goes, the game still has to be put back
    if (!kbm::diag::unblocked_output()) return 1;  // a PC that sleeps must not hold this up
    kbm::diag::Outbox out([](const char* data, std::size_t size) { return ::write(STDOUT_FILENO, data, size); }, kbm::diag::now);
    const auto write_line = [&](const std::string& line) { out.write(line); };
    const auto finish = [&](int code) {
        for (const auto until = kbm::diag::now() + kbm::diag::Outbox::patience; !out.empty() && out.flush() && kbm::diag::now() < until;) usleep(1000);
        return code;
    };
    write_line("{\"prompts\":1,\"type\":\"hello\",\"version\":\"" KBM_VERSION "\"}\n");
    std::string own;
    for (std::size_t i = mark; i < sizeof kbm_own_keys && kbm_own_keys[i]; ++i) own += kbm_own_keys[i];
    const auto config = kbm::parse_config(own.empty() ? "version = 2\n" : own);
    if (!config.ok()) {
        write_line("{\"prompts\":1,\"type\":\"refused\",\"why\":\"bad_keys\"}\n");
        return finish(1);
    }
    Wishes wishes(config.config);
    bool told = false;
    const auto began = kbm::diag::now();
    const auto go_on = [&] {
        wishes.read();
        if (wishes.linked() && !std::exchange(told, true)) write_line("{\"prompts\":1,\"type\":\"link\"}\n");  // from now on without the PC
        const bool reader = out.flush() && !kbm::diag::reader_left();
        return !wishes.stopped() && (wishes.linked() || (reader && kbm::diag::now() - began < run_time));
    };
    for (int i = 0; i < 40 && !wishes.linked() && go_on(); ++i) usleep(50'000);  // the mod speaks twice a second
    const auto game = kbm::console::GameMemory::find();
    const auto image = game ? game->image() : 0;
    if (!image) {
        write_line("{\"prompts\":1,\"type\":\"refused\",\"why\":\"no_game\"}\n");
        return finish(1);
    }
    kbm::console::GameToChange memory(*game);
    // Our tab in the game's Settings, once play has begun: then this is the only program of ours in the game.
    kbm::gfx::SettingsTab in_settings(memory, image, tab_code);
    kbm::diag::SensitivityTab tab(in_settings, [&](const std::string& type, const std::string& more) { write_line("{\"prompts\":1,\"type\":\"" + type + "\"" + more + "}\n"); },
                                  [&](const std::string& message) { wishes.ask(message); });
    kbm::diag::SchemePage controller(in_settings, [&](const std::string& type, const std::string& more) { write_line("{\"prompts\":1,\"type\":\"" + type + "\"" + more + "}\n"); });
    const auto still_on = [&] {
        const bool alive = game->alive(), on = go_on() && alive;
        if (!on && alive) tab.end();
        return on;
    };
    bool own_pictures = false;
    kbm::gfx::PromptKeys keys(memory, image,
                          {.mmap = game->function("mmap"), .error = game->function("__error"),
                           .direct = game->function("sceKernelAllocateMainDirectMemory"), .map_direct = game->function("sceKernelMapDirectMemory"),
                           .malloc = game->function("malloc"),
                           .flexible_left = game->function("sceKernelAvailableFlexibleMemorySize"), .direct_left = game->function("sceKernelAvailableDirectMemorySize")},
                          agent_code,
                          wishes.pictures(),
                          {.now = [] { return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count()); },
                           .wait = [&](unsigned ms) { for (const auto until = kbm::diag::now() + milliseconds(ms); kbm::diag::now() < until; memory.now_and_then()) usleep(1000); },
                           .go_on = still_on,
                           .game_runs = [&] { return game->alive(); },
                           .write = write_line,
                           .pictures = [&]() -> std::optional<kbm::gfx::PromptPictures> {
                               tab.tend(wishes.sensitivity(), wishes.tab(), kbm::diag::now());
                               controller.tend(wishes.scheme(), kbm::diag::now());
                               const bool before = std::exchange(own_pictures, tab.pictures()), other = before != own_pictures, changed = wishes.changed(), turned = controller.look(kbm::diag::now());
                               if (other) write_line(std::string("{\"prompts\":1,\"type\":\"tab_pictures\",\"on\":") + (own_pictures ? "true}\n" : "false}\n"));
                               if (!other && !changed && !turned) return {};
                               auto pictures = wishes.pictures();
                               pictures.page_plain = own_pictures;
                               pictures.page = controller.pictures();
                               return pictures;
                           },
                           .map = [&](bool open) { wishes.tell_map(open); },
                           .phone = [&](bool open, bool scrolls) { wishes.tell_phone(open, scrolls); },
                           .scope = [&](bool there) { wishes.tell_scope(there); },
                           .triggers = [&](bool both) { wishes.tell_triggers(both); },
                           .shop = [&](bool open, bool tabs) { wishes.tell_shop(open, tabs); },
                           .list = [&](bool open) { wishes.tell_list(open); },
                           .pointer = [&] { return wishes.pointer(); },
                           .pointer_drawn = [&](bool drawn) { wishes.tell_pointer(drawn); },
                           .row = [&](const kbm::gfx::ClickAnswer& a) { wishes.tell_row(a); }});
    memory.between = [&] { wishes.read(); keys.follow_pointer(); };
    const bool played = keys.run(no_limit, wishes.linked() ? no_limit : kbm::gfx::PromptKeys::wait_for_play);  // go_on() has the limit without the mod
    // Without the pictures, the tab and the page of the controller still work.
    if (played && wishes.linked() && still_on()) {
        memory.between = [&] { wishes.read(); };
        write_line("{\"prompts\":1,\"type\":\"tab_only\"}\n");
        for (; still_on(); usleep(15'000)) {
            tab.tend(wishes.sensitivity(), wishes.tab(), kbm::diag::now());
            controller.tend(wishes.scheme(), kbm::diag::now());
            (void)controller.look(kbm::diag::now());
        }
    }
    if (game->alive()) tab.end();
    return finish(0);
}
