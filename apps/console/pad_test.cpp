// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_test.hpp"
#include "prompt_link.hpp"
#include "kbm/layouts.hpp"
#include "../../src/json.hpp"
#include <numbers>
#include <cerrno>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

using namespace std::chrono_literals;

namespace kbm::diag {
namespace {
struct Step { Time at; std::optional<PadOutput> button; double left_x; const char* text; };
// Nothing here can start, buy, delete or change anything: only directions, never Cross or PS.
constexpr Step script[] = {
    {0s, {}, 0, "neutral: nothing should move"},
    {5s, PadOutput::Right, 0, "Right on the directional pad: one place to the right"},
    {5200ms, {}, 0, "neutral"},
    {8s, PadOutput::Left, 0, "Left on the directional pad: one place back"},
    {8200ms, {}, 0, "neutral"},
    {11s, {}, 1, "left stick right: one place to the right"},
    {11200ms, {}, 0, "neutral"},
    {14s, {}, -1, "left stick left: one place back"},
    {14200ms, {}, 0, "neutral"},
    {17s, {}, 0, "end"},
};
constexpr std::size_t longest_command = 64 * 1024;
constexpr int most_failures = 25;  // 0.2 seconds
std::string number(const char* name, std::int64_t v) { return std::string(",\"") + name + "\":" + std::to_string(v); }
std::string text(const char* name, std::string_view v) {
    std::string out = std::string(",\"") + name + "\":\"";
    for (const char c : v) out += c == '"' || c == '\\' || c < 0x20 || c > 0x7e ? '?' : c;
    return out + '"';
}
template <class Set, class Name> std::string names(const Set& set, Name name) {
    std::string out;
    for (std::size_t i = 0; i < set.size(); ++i) if (set[i]) out += (out.empty() ? "\"" : ",\"") + std::string(name(i)) + '"';
    return '[' + out + ']';
}
std::optional<RowAnswer> read_row(const std::string& message) {
    if (!message.starts_with("{\"prompts\":1,\"op\":\"row\"")) return {};
    using T = Json::Type;
    const auto j = parse_json(message.substr(0, message.find('\n')));
    const auto whole = [&](const char* name, double below) -> std::optional<std::uint32_t> {
        const auto* n = j ? j->find(name) : nullptr;
        if (!n || !n->is(T::Number) || !(n->number >= 0 && n->number < below) || n->number != std::floor(n->number)) return {};
        return static_cast<std::uint32_t>(n->number);
    };
    const auto id = whole("click", most_clicks), step = whole("step", most_clicks), chosen = whole("chosen", 4294967296.);
    const auto* way = j ? j->find("way") : nullptr;
    if (!id || !step || !chosen || !way || !way->is(T::String)) return {};
    const auto it = std::find(row_ways.begin(), row_ways.end(), way->text);
    if (it == row_ways.end()) return {};
    return RowAnswer{*id, *step, static_cast<RowAnswer::Way>(it - row_ways.begin()), *chosen};
}
std::string pad_fields(const PadState& state) {
    const auto r = console::hid_report(state);
    return ",\"buttons\":" + names(state.buttons, [](std::size_t i) { return pad_output_id(static_cast<PadOutput>(i)); }) +
           ",\"left\":[" + std::to_string(r.left_x) + "," + std::to_string(r.left_y) + "],\"right\":[" + std::to_string(r.right_x) + "," +
           std::to_string(r.right_y) + "]" + number("l2", r.l2) + number("r2", r.r2);
}
Options usb_options(const PadTestOptions& o, DeviceHub& hub, std::function<void(Time)> before_end) {
    Options out;
    out.watch = true;
    out.limit = o.limit;
    out.version = o.version;
    out.system = o.system;
    out.hub = &hub;
    out.before_end = std::move(before_end);
    return out;
}
}  // namespace

PadTest::PadTest(console::HidPad& pad, Bus& bus, PadTestOptions options, Write write, Sleep sleep)
    : sink_(pad), options_(std::move(options)), write_(std::move(write)), input_(options_.facts && playing() ? without_reserved(options_.config) : options_.config),
      automatic_(options_.facts && playing() ? std::optional<AutomaticContext>(std::in_place, map_, AutomaticContext::default_settle, ContextRules::Partial) : std::nullopt),
      context_(automatic_ ? &*automatic_ : nullptr, AssumableSource::Lasts::UntilCleared),
      link_(options_.aim && playing() ? GameLink(input_, context_, sink_, *options_.aim, candidate_layout()) : GameLink(input_, context_, sink_, candidate_layout())),
      usb_(bus, usb_options(options_, hub_, [this](Time t) { end_pad(t); }), write_, std::move(sleep)) {
    map_.game = options_.facts;
    if (options_.measure && playing()) link_.measure(recorder_);
}
std::optional<GameFacts> PadTest::MapWatch::read(Time now) {
    auto facts = game->read(now);
    if (!facts || facts->map_open || !facts->gameplay_camera) {  // nothing certain
        plays.reset();
        may_begin.reset();
        resumes = resumes || (shop && facts && facts->map_open);
        shop = false;
        return facts;
    }
    if (*facts->gameplay_camera) open = by_key = false;
    else if (pressed && now - *std::exchange(pressed, std::nullopt) <= opens_within) open = by_key = true;
    if (!*facts->gameplay_camera && !by_key) open = seen && now - *seen < seen_counts;
    facts->map_open = open;
    const bool playing = now - facts->time <= game_state_lifetime && *facts->gameplay_camera && facts->in_vehicle && facts->minigame.value_or("").empty();
    if (playing && sits != *facts->in_vehicle) {  // into a car or out of it: no longer the same place
        plays.reset();
        shop_seen = tabs_seen = listed = asked = std::nullopt;  // Triangle was for the door
        shop = resumes = false;
    }
    if (!playing) {
        plays.reset();
        resumes = resumes || (shop && !*facts->gameplay_camera);  // not when the facts are only late
    } else {
        if (!plays) plays = now;
        sits = *facts->in_vehicle;
        if (now - *plays >= shop_after) resumes = false;
    }
    if (!playing || (sits && busy && !resumes) || (now - *plays < shop_after && !resumes)) may_begin.reset();
    else if (!may_begin) may_begin = now;
    if (busy) calm.reset();
    else if (!calm) calm = now;
    const bool ready = may_begin && (sits || resumes || (calm && now - *calm >= calm_after));
    const auto there = [&](const std::optional<Time>& heard) { return playing && heard && now - *heard < shop_counts && (shop || (ready && *heard >= *may_begin)); };  // heard since then
    if (list_seen && now - *list_seen >= shop_counts) list_seen = list_since = std::nullopt;
    if (facts->facts.gun_in_hand.value_or(false)) asked = listed = std::nullopt;
    const bool list = !sits && (list_begins() || (list_seen && (shop || resumes))) && !facts->facts.gun_in_hand.value_or(false) && there(list_seen);
    shop = there(sits ? shop_seen : tabs_seen) || list;
    if (shop) {
        facts->paused = true;
        if (!sits) listed = now;
    }
    return facts;
}

void PadTest::MapWatch::list_opens(Time now) {
    if (!list_seen) {
        list_since = now;
        of_wheel = wheel && now - *wheel < after_wheel && !(asked && *asked > *wheel);
    }
    list_seen = now;
}

// What the player pressed while walking, for plain lists.
void PadTest::MapWatch::buttons(const PadState& pad, Time now) {
    const bool t = pad.buttons[index(PadOutput::Triangle)], s = pad.buttons[index(PadOutput::Square)];
    if (plays && !shop && !sits) {
        if (pad.r2 > 0) {
            shot = now;
            asked = listed = std::nullopt;
        }
        if (pad.l2 > 0) aimed = now;
        if (pad.buttons[index(PadOutput::L1)] || pad.buttons[index(PadOutput::Left)]) wheel = now;
        if (pad.r2 > 0 || pad.l2 > 0) resumes = false;
        const auto quiet = [&](const std::optional<Time>& last) { return !last || now - *last >= after_fight; };
        if (quiet(shot) && ((t && !triangle) || (s && !square && quiet(aimed)))) asked = now;
    }
    triangle = t;
    square = s;
}

void PadTest::line(const char* type, Time now, const std::string& fields) {
    if (writable_) writable_ = write_(std::string("{\"diag\":1,\"type\":\"") + type + "\",\"time_us\":" + std::to_string(now.count()) + fields + "}\n");
}

void PadTest::start(Time now) {
    started_ = now;
    const bool steps = options_.mode == PadTestOptions::Mode::Steps;
    line("pad_hello", now, text("mode", steps ? "steps" : playing() ? "play" : "keys") + text("version", options_.version) + text("system", options_.system) +
                               number("user", options_.user) + (playing() ? number("seconds", options_.limit / 1s) : "") +
                               (playing() && !options_.kept_settings.empty() ? text("settings", options_.kept_settings) : ""));
    if (!writable_) { ended_ = true; return; }
    const bool ok = sink_.pad.add(options_.user);
    const int error = sink_.pad.counters().last_error;
    line("pad_added", now, std::string(",\"ok\":") + (ok ? "true" : "false") + (ok ? "" : number("errno", error) + text("text", std::strerror(error))));
    if (!ok) { stop("not_added", now); return; }
    if (automatic_) sink_.known = false;  // until the game has said something
    sink_.send({}, now);
    if (!steps) show(sink_.last, now);  // A rejected first neutral can recover before the first live sample.
    next_pad_ = now + pad_every;
    next_status_ = now + 1s;
    if (steps) return;
    if (automatic_) choose({}, "", now);
    else choose(Context::Menu, "", now);
    if (playing()) { tell_sensitivity(now); tell_keys(now); }
    usb_.start(now);
}

void PadTest::end_pad(Time now) {
    if (std::exchange(pad_ended_, true)) return;
    sink_.extra.reset();
    if (options_.aim && playing()) options_.aim->release();  // the camera is the game's again
    const bool gone = sink_.pad.remove();
    if (options_.finish && playing()) options_.finish();
    if (options_.prompts && playing()) options_.prompts(prompt_stop);
    tell_kept(true, now);  // the controller is gone, so the disk may take its time
    line("pad_removed", now, std::string(",\"ok\":") + (gone ? "true" : "false") +
                                 (gone ? "" : text("text", "restart the console: the virtual controller is still there")));
}
void PadTest::stop(const char* reason, Time now) {
    if (std::exchange(ended_, true)) return;
    end_pad(now);  // before the devices, which takes seconds
    if (options_.mode != PadTestOptions::Mode::Steps) usb_.stop(reason, now);
    line("pad_end", now, text("reason", reason));
}

std::string PadTest::Watched::fields(bool confirmed) const {
    if (!confirmed_at) return ",\"confirmed\":false,\"confirmed_time_us\":null";
    return std::string(confirmed ? ",\"confirmed\":true" : ",\"confirmed\":false") + number("confirmed_time_us", confirmed_at->count()) +
           (context_known ? text("context", context_id(context)) : ",\"context\":null") + text("minigame", context_known ? minigame : "") + pad_fields(last);
}
void PadTest::show(const PadState& state, Time now) {
    // Report failure and recovery even between live samples or if the state didn't change.
    const bool confirmed = sink_.confirmed();
    if (confirmed == sink_.shown_confirmed && (now < next_show_ || (state == shown_ && sink_.context == sink_.shown_context))) return;
    sink_.shown_confirmed = confirmed;
    sink_.shown_context = sink_.context;
    shown_ = state;
    next_show_ = now + 100ms;
    line("pad", now, sink_.fields(confirmed));
}
void PadTest::live(Time now) {
    if (now < next_live_ || !options_.live) return;
    next_live_ = now + 50ms;
    const bool confirmed = sink_.confirmed();
    const auto header = "{\"diag\":1,\"type\":\"pad_live\",\"time_us\":" + std::to_string(now.count()) + sink_.fields(confirmed) + context_fields() +
                        (automatic_ ? text("aim_status", aim_status_id(link_.aim_status())) + text("aim_in_use", aim_route_id(link_.aim_in_use())) : "") +
                        number("dropped", static_cast<std::int64_t>(dropped_));
    if (!confirmed) {  // Current keys, actions and held target don't belong to the previous report.
        if (!options_.live(header + "}\n")) ++dropped_;
        return;
    }
    const auto s = input_.snapshot(now);
    constexpr double degrees = 180 / std::numbers::pi;
    const auto tenths = [](double v) {
        const auto n = std::llround(std::abs(v) * 10);
        return std::string(v < 0 && n ? "-" : "") + std::to_string(n / 10) + "." + std::to_string(n % 10);
    };
    const auto exact = [](double v) {  // thousandths
        const auto n = std::llround(std::abs(v) * 1000);
        const auto digits = std::to_string(n % 1000);
        return std::string(v < 0 && n ? "-" : "") + std::to_string(n / 1000) + "." + std::string(3 - digits.size(), '0') + digits;
    };
    const auto held = link_.held_stick();
    if (!options_.live(header +
                       (held ? ",\"aim_held\":[" + exact(held->x) + "," + exact(held->y) + "]" : "") + ",\"layers\":" + names(s.layers, [](std::size_t i) { return scope_id(Scope{static_cast<Layer>(i)}); }) +
                       ",\"keys\":" + names(usb_.keys(), [](std::size_t i) { return key_name(static_cast<Key>(i)); }) +
                       ",\"actions\":" + names(s.held, [](std::size_t i) { return action_id(static_cast<Action>(i)); }) +
                       ",\"turned\":[" + tenths(s.aim.yaw * degrees) + "," + tenths(s.aim.pitch * degrees) + "]}\n")) ++dropped_;
}

namespace {
std::string pair(const char* name, MouseCounts c) { return std::string(",\"") + name + "\":[" + std::to_string(c.x) + "," + std::to_string(c.y) + "]"; }
std::string thousandths(double v) {
    const auto n = std::llround(std::abs(v) * 1000);
    const auto digits = std::to_string(n % 1000);
    return std::string(v < 0 && n ? "-" : "") + std::to_string(n / 1000) + "." + std::string(3 - digits.size(), '0') + digits;
}
std::string degrees(const char* name, Angles a) {
    constexpr double d = 180 / std::numbers::pi;
    return std::string(",\"") + name + "\":[" + thousandths(a.yaw * d) + "," + thousandths(a.pitch * d) + "]";
}
}  // namespace
std::string PadTest::aim_fields() const {
    const auto& t = meter_.totals();
    return pair("raw", t.raw) + pair("blocked", t.blocked) + pair("other", t.other) + pair("skipped", t.skipped) + pair("sent", t.sent) +
           pair("to_game", link_.game_counts()) + degrees("degrees", t.turned) + number("motion_hz", std::llround(meter_.reports_per_second())) +
           number("usb_lost", static_cast<std::int64_t>(usb_.moved().lost)) + text("backend", aim_backend_id(input_.config().aim.backend)) +
           text("aim_status", aim_status_id(link_.aim_status())) + text("aim_in_use", aim_route_id(link_.aim_in_use())) +
           text("consumed", aim_delivery_id(link_.aim_delivery()));
}
void PadTest::measure(Time now) {
    const auto usb = usb_.moved();
    meter_.update(input_.snapshot(now), usb.counts, usb.reports, link_.measured_counts(), recorder_.turned(), sink_.last.right != Vec2{}, now);
    if (const auto m = meter_.take_move())
        line("pad_move", now, number("ms", m->lasted / 1ms) + number("reports", static_cast<std::int64_t>(m->reports)) + pair("raw", m->raw) + pair("sent", m->sent) +
                                  degrees("degrees", m->turned) + number("peak", std::llround(m->peak)) + degrees("after_deg", m->after) +
                                  (m->stick_tail ? number("stick_tail_ms", *m->stick_tail / 1ms) : std::string(",\"stick_tail_ms\":null")));
    if (now >= next_aim_log_) {
        next_aim_log_ = now + 1s;
        next_aim_ = now + 100ms;
        line("pad_aim", now, aim_fields());
    } else if (now >= next_aim_ && options_.live) {
        next_aim_ = now + 100ms;
        options_.live("{\"diag\":1,\"type\":\"pad_aim\",\"time_us\":" + std::to_string(now.count()) + aim_fields() + "}\n");
    }
}

void PadTest::command(const std::string& line_text, Time now) {
    const auto j = parse_json(line_text);
    const auto* version = j ? j->find("play") : nullptr;
    const auto* id = j ? j->find("id") : nullptr;
    const auto* op = j ? j->find("op") : nullptr;
    if (!version || !version->is(Json::Type::Number) || version->number != 1 || !op || !op->is(Json::Type::String) || !id || !id->digits ||
        id->number > 1e9) return;
    if (op->text == "stop") return stop("pc", now);
    ParseResult parsed;
    const bool sensitivity = op->text == "sensitivity", keys = op->text == "keys";
    const auto* normal = j->find("normal");
    const auto* aim = j->find("aim");
    const auto factor = [&] { return normal->number > 0 ? aim->number / normal->number : 0; };  // aiming is set on its own here, but kept as a factor
    const auto set_sensitivity = [&] {
        parsed.config.mouse.sensitivity = normal->number;
        parsed.config.mouse.ads_sensitivity = factor();
    };
    // With keys they are optional: both together are taken or refused as one, for a console that has none yet.
    if ((sensitivity || (keys && (normal || aim))) && (!normal || !aim || !normal->is(Json::Type::Number) || !aim->is(Json::Type::Number))) return;
    if (!sensitivity) {
        const auto* config = j->find("text");
        if ((op->text != "config" && !keys) || !config || !config->is(Json::Type::String)) return;
        parsed = parse_config(config->text);
        if (keys && parsed.ok()) {  // the keys, and nothing else of the settings
            auto now_used = input_.config();
            now_used.layout = parsed.config.layout;
            now_used.bindings = parsed.config.bindings;
            now_used.own = parsed.config.own;
            parsed.config = std::move(now_used);
            if (normal) set_sensitivity();
        }
    }
    if (automatic_ && !sensitivity && parsed.ok()) parsed.config = without_reserved(std::move(parsed.config));
    // One that is not valid changes nothing.
    const auto issues = sensitivity ? input_.set_sensitivity(normal->number, factor(), now) :
                        parsed.ok() ? input_.set_config(std::move(parsed.config), now) : parsed.issues;
    std::string why;
    for (const auto& i : issues) if (i.severity == Severity::Error && why.empty()) why = i.message;
    const bool ok = why.empty();
    line("pad_config", now, number("id", static_cast<std::int64_t>(id->number)) + ",\"ok\":" + (ok ? "true" : "false") + text("text", ok && (sensitivity || keys) ? op->text : why.substr(0, 200)));
    if (ok && (!keys || normal)) tell_sensitivity(now);
    if (ok && !sensitivity) tell_keys(now);
    if (ok && (sensitivity || keys) && options_.keep) options_.keep(input_.config());  // a whole profile is for trying things out
}
void PadTest::tell_kept(bool last, Time now) {
    if (!options_.kept || !playing()) return;
    if (const auto why = options_.kept(last)) line("pad_saved", now, std::string(",\"ok\":") + (why->empty() ? "true" : "false") + text("text", why->substr(0, 200)));
}
// What the player changed. Everything else has the default keys of that layout.
void PadTest::tell_keys(Time now) {
    const auto config = input_.config();
    std::string scopes;
    for (std::size_t c = 0; c < scope_count; ++c) {
        std::string actions;
        for (std::size_t a = 0; a < action_count; ++a) {
            if (!config.own[c][a]) continue;
            std::string list;
            for (const auto& b : config.bindings[c][a]) list += (list.empty() ? "\"" : ",\"") + binding_text(b) + "\"";
            actions += (actions.empty() ? "\"" : ",\"") + std::string(action_id(static_cast<Action>(a))) + "\":[" + list + "]";
        }
        if (!actions.empty()) scopes += (scopes.empty() ? "\"" : ",\"") + std::string(scope_id(Scope::at(c))) + "\":{" + actions + "}";
    }
    line("pad_keys", now, text("layout", layout_id(config.layout)) + ",\"own\":{" + scopes + "}");
}
void PadTest::tell_sensitivity(Time now) {
    const auto is = sensitivity();
    std::array<char, 80> fields{};
    std::snprintf(fields.data(), fields.size(), ",\"normal\":%.4f,\"aim\":%.4f", is.normal, is.aim);
    line("pad_sensitivity", now, fields.data());
    if (options_.prompts) options_.prompts(prompt_sensitivity(is));
}
Sensitivity PadTest::sensitivity() const {
    const auto m = input_.config().mouse;
    return {m.sensitivity, m.sensitivity * m.ads_sensitivity};  // aiming is kept as a factor
}
// The player set one in the game's Settings. It is asked for again until an answer was heard.
void PadTest::use_sensitivity(const SensitivityWish& wish, Time now) {
    const auto fits = [](const std::optional<double>& v) { return !v || (v >= Sensitivity::low && v <= Sensitivity::high); };
    const auto is = sensitivity();
    const Sensitivity wanted{wish.normal.value_or(is.normal), wish.aim.value_or(is.aim)};
    if (fits(wish.normal) && fits(wish.aim) && (std::abs(is.normal - wanted.normal) > 0.0005 || std::abs(is.aim - wanted.aim) > 0.0005)) {
        if (!has_errors(input_.set_sensitivity(wanted.normal, wanted.aim / wanted.normal, now))) {
            tell_sensitivity(now);
            if (options_.keep) options_.keep(input_.config());
            return;
        }
    }
    if (options_.prompts) options_.prompts(prompt_sensitivity(is));
}
// The game has a menu open, and knows our buttons as those for it.
bool PadTest::in_menu() const { return sink_.confirmed_at && sink_.confirmed() && sink_.context_known && sink_.context == Context::Menu; }
void PadTest::tab_event(const char* how, std::uint32_t slot) {
    auto& s = choosing_.state;
    s.how = how;
    s.slot = std::min(slot, tab_no_slot);
    ++s.events;
}
void PadTest::stop_waiting(Time now) {
    auto& c = choosing_;
    if (const auto mine = std::exchange(c.capture, 0)) input_.cancel_capture(now, mine);
    c.typed.reset();
    c.state.waiting = false;
}
// The game gets nothing of it, nor of what follows, until the tab has answered.
void PadTest::keep_key(Key key, bool removes, Time now) {
    auto& c = choosing_;
    c.typed = key;
    c.removes = removes;
    c.until = now + Choosing::holds;
    c.capture = input_.start_capture(now, Choosing::holds);
    c.state.calm = !removes || now - c.moved >= Choosing::settles;
    ++c.state.typed;
}
void PadTest::change_keys(KeyChange change, Time now) {
    if (change.config) {
        if (has_errors(input_.set_config(std::move(*change.config), now))) change.how = "refused";
        else {
            tell_keys(now);
            if (options_.keep) options_.keep(input_.config());
        }
        look_at_keys(now);
    }
    tab_event(change.how, change.slot);
}
// What the tab has to show. True: the settings are others than the last time.
bool PadTest::look_at_keys(Time now) {
    auto& c = choosing_;
    const auto revision = input_.snapshot(now).config_revision;
    const bool other = std::exchange(c.config, revision) != revision;
    const auto config = input_.config();
    if (const bool page = std::exchange(c.named, c.state.page) != c.state.page; other || page || c.state.names.empty()) {
        c.state.names.clear();
        for (const auto& row : tab_keys()[c.state.page].keys) c.state.names.push_back(tab_row_words(config, row));
    }
    c.state.revision = revision;
    c.state.keys.clear();
    c.state.others.clear();
    c.state.own = false;
    if (c.state.row) {
        const auto row = *tab_key(*c.state.row);
        for (const auto& b : tab_bindings(config, row)) c.state.keys.push_back(tab_binding_words(config, row, b));
        for (const auto& o : other_keys(config, row)) if (c.state.others.size() < tab_most_others) c.state.others.push_back(other_words(o, row));
        c.state.own = !usual_keys(config, row);
    }
    return other;
}
// Which page it is about to show, and maybe the usual keys for it, or for all of its group.
void PadTest::use_tab_page(const TabPageAsk& ask, Time now) {
    auto& s = choosing_.state;
    const bool wishes = ask.reset && ask.reset != s.reset;
    if (ask.page == s.page && !wishes && ask.reset == 0) return tell_tab(now, true);
    s.page = ask.page;
    if (wishes) {
        s.reset = ask.reset;
        look_at_keys(now);
        if (!in_menu()) s.reset_how = "no_menu";
        else if (ask.seen != s.revision) s.reset_how = "changed";
        else if (auto config = reset_page(input_.config(), ask.page, ask.group); has_errors(input_.set_config(std::move(config), now))) s.reset_how = "refused";
        else {
            s.reset_how = "done";
            tell_keys(now);
            if (options_.keep) options_.keep(input_.config());
        }
    }
    look_at_keys(now);
    tell_tab(now, true);
}
// A question is repeated for as long as it holds.
void PadTest::use_tab(const TabAsk& ask, Time now) {
    auto& c = choosing_;
    auto& s = c.state;
    if (now - c.heard < std::chrono::seconds(5) && static_cast<std::int32_t>(ask.number - s.asked) < 0) return;  // an old one that comes late, and no new run of the other program
    c.heard = now;
    using What = TabAsk::What;
    if (ask.number == s.asked) {
        if (!s.row && ask.what != What::Leave) {  // it had been silent for so long that we gave up
            s.row = ask.row;
            look_at_keys(now);
        }
        return tell_tab(now, true);
    }
    // Only what is asked by a page we know of: to a mod that was just started, an old question is not a wish of the player.
    const bool known = s.row == ask.row, waited = s.waiting, removes = c.removes;
    const auto typed = ask.typed == s.typed ? c.typed : std::nullopt;
    s.asked = ask.number;
    stop_waiting(now);
    if (waited && !(known && ask.what == What::Take)) tab_event("cancelled", c.at.slot);
    c.at = ask;
    s.row = ask.what == What::Leave ? std::nullopt : std::optional(ask.row);
    look_at_keys(now);
    const auto wait = [&] {
        c.capture = input_.start_capture(now, Choosing::patience);
        s.waiting = c.capture != 0;
        if (!s.waiting) tab_event("busy", ask.slot);
    };
    if (known && (ask.what == What::Key || ask.what == What::Take || ask.what == What::Default)) {
        const auto config = input_.config();
        const auto row = *tab_key(ask.row);
        if (ask.what == What::Take && !typed) { if (waited) tab_event("cancelled", ask.slot); }
        else if (!in_menu()) tab_event("no_menu", ask.slot);
        else if (ask.seen != s.revision) tab_event("changed", ask.slot);
        else if (ask.what == What::Default) change_keys(reset_keys(config, row), now);
        else if (ask.what == What::Key) {
            if (ask.slot >= s.keys.size() && s.keys.size() >= max_bindings_per_action) tab_event("full", ask.slot);
            else wait();
        } else if (removes) change_keys(remove_key(config, row, ask.slot), now);
        else {
            auto change = put_key(config, row, ask.slot, *typed);
            const bool again = !change.config;
            change_keys(std::move(change), now);
            if (again) wait();
        }
    }
    tell_tab(now, true);
}
// Each time keys were read, so that none is lost between two frames. `removes`: Backspace or Delete went down.
// In menus these keys go back. On the page of an action they only ever remove the key the player is at.
void PadTest::edit_keys(bool removes, Time now) {
    auto& c = choosing_;
    auto& s = c.state;
    if (!s.row) return;
    if (now - c.heard >= Choosing::silence) {  // the page is gone, and nobody could say so
        if (s.waiting) tab_event("cancelled", c.at.slot);
        stop_waiting(now);
        s.row.reset();
        look_at_keys(now);
        return tell_tab(now, true);
    }
    // Out of the menu a key is for the game again, and not for a row nobody sees.
    const bool menu = sink_.known && sink_.chosen == Context::Menu;
    if (c.typed) {
        if (menu && now < c.until) {
            if (!input_.snapshot(now).capture.waiting) c.capture = input_.start_capture(now, c.until - now);
            return;
        }
        if (s.waiting) tab_event("cancelled", c.at.slot);
        stop_waiting(now);
        return tell_tab(now, true);
    }
    if (!s.waiting) {
        if (!removes || !in_menu()) return;
        keep_key(Key::Backspace, true, now);
        return tell_tab(now, true);
    }
    if (!menu) input_.cancel_capture(now, c.capture);
    const auto capture = input_.snapshot(now).capture;
    if (capture.waiting && capture.started == c.capture) return;
    c.capture = 0;
    follow(now);
    if (capture.end == CaptureEnd::Captured && sink_.known && sink_.chosen == Context::Menu) keep_key(capture.key, false, now);  // it may have come just as the menu closed
    else {
        s.waiting = false;
        tab_event(capture.end == CaptureEnd::Timeout ? "timeout" : "cancelled", c.at.slot);
    }
    tell_tab(now, true);
}
// At once when something happened, and again and again.
void PadTest::tell_tab(Time now, bool at_once) {
    if (!options_.prompts) return;
    auto& c = choosing_;
    if (input_.snapshot(now).config_revision != c.config) {  // by the web page
        look_at_keys(now);
        if (c.state.waiting || c.typed) {  // a key typed before was meant for what was there then
            stop_waiting(now);
            tab_event("changed", c.at.slot);
        }
        at_once = true;
    }
    if (!at_once && now < c.repeat) return;
    c.repeat = now + prompt_every;
    options_.prompts(tab_state(c.state));
}
// What each button does with the keys there are now: at once when they change, and again now and then.
void PadTest::tell_scheme(Time now) {
    if (!options_.prompts) return;
    const auto revision = input_.snapshot(now).config_revision;
    if (const bool other = scheme_.message.empty() || scheme_.config != revision; other) scheme_.message = scheme_message(scheme_texts(input_.config()));
    else if (now < scheme_.repeat) return;
    scheme_.config = revision;
    scheme_.repeat = now + std::chrono::seconds(2);
    options_.prompts(scheme_.message);
}
// The other way round: what they see on the screen.
void PadTest::hear_prompts(Time now) {
    std::string message;
    for (int i = 0; options_.from_prompts && i < 8 && !(message = options_.from_prompts()).empty(); ++i) {
        if (message == prompt_phone_open || message == prompt_phone_scrolls) {
            phone_seen_ = now;
            scroll_seen_ = message == prompt_phone_scrolls ? phone_seen_ : std::nullopt;
        }
        if (message == prompt_phone_closed) phone_seen_.reset();
        if (message == prompt_shop_open || message == prompt_shop_tabs) {
            map_.shop_seen = now;
            map_.tabs_seen = message == prompt_shop_tabs ? map_.shop_seen : std::nullopt;
        }
        if (message == prompt_shop_closed) map_.shop_seen = map_.tabs_seen = std::nullopt;
        if (message == prompt_list_open) map_.list_opens(now);
        if (message == prompt_list_closed) map_.list_seen = map_.list_since = std::nullopt;
        if (message == prompt_scope_there) scope_seen_ = now;
        if (message == prompt_scope_gone) scope_seen_.reset();
        if (message == prompt_triggers_both) triggers_seen_ = now;
        if (message == prompt_triggers_gone) triggers_seen_.reset();
        if (message == prompt_pointer_drawn) {
            pointer_.drawn = pointer_.heard = now;
            pointer_.failed = false;
        }
        if (message == prompt_pointer_away) {
            pointer_.drawn.reset();
            pointer_.heard = now;
        }
        if (const auto s = read_sensitivity(message); s && playing()) use_sensitivity(*s, now);
        if (const auto row = read_row(message)) click_.answer = row;
        if (const auto ask = read_tab_ask(message); ask && playing()) use_tab(*ask, now);
        if (const auto ask = read_tab_page_ask(message); ask && playing()) use_tab_page(*ask, now);
        const bool open = message == prompt_map_open;
        if (!open && message != prompt_map_closed) continue;
        map_.seen = open ? std::optional(now) : std::nullopt;
    }
}
// Which key each button has now. While that changes, it is said beforehand what it is going to be: icons that
// come up then have the right key from the start, and those on the screen keep theirs. The game shows its own
// pictures only when nothing has been certain for a while.
void PadTest::tell_prompts(Time now) {
    if (!options_.prompts) return;  // each time: with a button held, its keys change on the screen at once
    const auto snapshot = input_.snapshot(now);
    const auto open = prompt_layer(snapshot.layers);
    PromptsFor is{{}, {}, {}, snapshot.config_revision};
    const bool works = sink_.confirmed_at && sink_.confirmed();
    const bool options = works && sink_.last.buttons[index(PadOutput::Options)], touchpad = works && sink_.last.buttons[index(PadOutput::Touchpad)];
    const bool in_menu = sink_.context == Context::Menu || sink_.context == Context::Map;
    if (works && sink_.context_known) {
        if (in_menu) {
            opening_.what.reset();
            menu_seen_ = now;
        }
        if (!in_menu && automatic_ && !context_.assumed()) {
            if (options && !opening_.options) opening_ = {Context::Menu, now};
            if (touchpad && !opening_.touchpad) opening_ = {Context::Map, now};
        }
    }
    if (context_.assumed()) {  // the player says what is on
        opening_.what.reset();
        leaving_.since.reset();
    }
    const auto pressed = works ? sink_.last.buttons & ~leaving_.before : decltype(leaving_.before){};
    if (works) leaving_.before = sink_.last.buttons;
    if (works && sink_.context_known) {
        if (!in_menu) {
            leaving_.since.reset();
            leaving_.play = sink_.context;
            leaving_.minigame = sink_.minigame;
        }
        leaving_.from_menu = sink_.context == Context::Menu || (sink_.context == Context::Map && leaving_.from_menu);
    }
    if (pressed.any()) {
        leaving_.since.reset();  // whoever goes on in the menu does not leave it
        if (in_menu && !map_.shop && pressed[index(PadOutput::Circle)] && !(sink_.context == Context::Map && leaving_.from_menu) && automatic_ && !context_.assumed()) leaving_.since = now;
    }
    const bool leaves = leaving_.since && leaving_.play && now - *leaving_.since >= Leaving::after && now - *leaving_.since < Opening::within;
    opening_.options = options;
    opening_.touchpad = touchpad;
    if (opening_.what && now - opening_.since > Opening::within) opening_.what.reset();
    const bool settling = automatic_ && !context_.assumed() && !sink_.context_known && automatic_->why() == NoContext::Settling && automatic_->soon().context;
    if (works && settling) {
        is.context = automatic_->soon().context;
        is.minigame = automatic_->soon().minigame;
        is.soon = true;
        // The camera has stopped: that is a menu for the rules, until the map is known by its button.
        if (is.context == Context::Menu && opening_.what) is.context = opening_.what;
    } else if (works && sink_.context_known && opening_.what) {
        is.context = opening_.what;
        is.soon = true;
    } else if (works && sink_.context_known && in_menu && leaves) {
        is.context = leaving_.play;
        is.minigame = leaving_.minigame;
        is.soon = true;
    } else if (works && sink_.context_known) {
        is.context = sink_.context;
        is.minigame = sink_.minigame;
        // Two menus at once: most buttons are what they were with the one that was open first.
        if (open.certain) is.layer = open.layer;
        else if (prompts_for_ && prompts_for_->context == is.context) is.layer = prompts_for_->layer;
        // With a button held, the keys of what is on the screen do change, and at once. Then the menu is over.
        if (!in_menu && (!open.certain || open.layer)) menu_seen_.reset();
        is.soon = automatic_ && !context_.assumed() && !in_menu && menu_seen_ && now - *menu_seen_ < closing;
    }
    is.scrolls = is.context && !in_menu && is.context != Context::Menu && is.context != Context::Map && is.context != Context::Minigame && open.certain && !open.layer && phone_open(now);
    if (is.context) prompts_known_ = now;
    else if (prompts_for_ && prompts_known_ && now - *prompts_known_ < prompts_stay) is = *prompts_for_;
    if (is == prompts_for_ && now < repeat_prompts_) return;
    if (is != prompts_for_) {
        using Keys = std::array<std::optional<Binding>, pad_output_count>;
        const auto layout = candidate_layout();
        const auto config = input_.config();
        const auto keys = is.context ? std::optional(button_keys(config, layout, *is.context, is.layer)) : std::nullopt;
        const auto map = is.context == Context::Menu ? std::optional(button_keys(config, layout, Context::Map)) : std::nullopt;
        std::optional<std::array<Key, 2>> zoom;
        if (is.context == Context::Gameplay && is.layer == Layer::Aim)
            if (const auto &in = config.keys(Layer::Aim, Action::ZoomIn), &out = config.keys(Layer::Aim, Action::ZoomOut); !in.empty() && !out.empty()) zoom = {in.front().key, out.front().key};
        // The style of a hat, and the like: the game shows left and right in its weapon wheel, but it is up and down.
        if (is.layer == Layer::WeaponWheel)
            if (const auto &up = (*keys)[index(PadOutput::Up)], &down = (*keys)[index(PadOutput::Down)]; up && down) zoom = {up->key, down->key};
        // Both sticks at once are Focus, where that has a key.
        std::optional<Key> pair;
        if (is.context && action_available(Action::FocusMode, *is.context))
            if (const auto& focus = config.keys(*is.context, Action::FocusMode); !focus.empty()) pair = focus.front().key;
        prompts_ = prompt_show(keys ? &*keys : nullptr, PromptMore<Keys>{map ? &*map : nullptr, is.context ? layout.mouse_on(*is.context, is.minigame) : std::nullopt, is.soon,
                                                                  is.scrolls ? std::optional(PadLayout::Stick::Right) : std::nullopt, zoom, pair});
        prompts_for_ = is;
    }
    repeat_prompts_ = now + prompt_every;
    options_.prompts(prompts_);
    options_.prompts(prompt_sensitivity(sensitivity()));
}
bool PadTest::uses(const Config& config, Key key) {
    for (const auto& scope : config.bindings) for (const auto& keys : scope)
        if (std::any_of(keys.begin(), keys.end(), [&](const Binding& b) { return b.key == key || b.with == key; })) return true;
    return false;
}
// Not in the map: there the mouse moves the map.
void PadTest::tell_pointer(Time now) {
    if (!options_.prompts || !options_.menu_pointer) return;
    const bool works = sink_.confirmed_at && sink_.confirmed();
    const auto pressed = works ? sink_.own & ~pointer_.before : decltype(pointer_.before){};
    if (works) pointer_.before = sink_.own;
    const auto cursor = input_.snapshot(now).cursor;
    if (!works || !sink_.context_known || sink_.context != Context::Menu || !cursor.visible) {
        pointer_.at.reset();
        pointer_.shown = false;
    } else {
        const bool moved = pointer_.at && *pointer_.at != cursor.position;
        const bool next = pointer_.next && !uses(input_.config(), Key::F7);  // it may lie behind another menu
        pointer_.layer += next;
        if ((moved || next) && !std::exchange(pointer_.shown, true)) pointer_.since = now;
        pointer_.at = cursor.position;
        for (const auto way : {PadOutput::Up, PadOutput::Down, PadOutput::Left, PadOutput::Right})
            if (pressed[index(way)]) pointer_.shown = false;
    }
    pointer_.next = false;
    share_mouse(now);
    std::optional<MenuPointer> is;
    const bool asks = click_.stage != Click::Stage::None && !click_.wheel && !click_.last;
    if (pointer_.at) {
        is = pointer_on(*pointer_.at, cursor.viewport);
        if (asks) is->click = click_.at;
    }
    if (is) pointer_.goodbyes = 3;
    else if (pointer_.goodbyes == 0) return;
    if (is == pointer_.told && now < pointer_.repeat) return;
    pointer_.told = is;
    pointer_.repeat = now + (is && !asks ? prompt_every : std::chrono::milliseconds(100));
    if (!is) --pointer_.goodbyes;
    options_.prompts(prompt_pointer(is));
}
MenuPointer PadTest::pointer_on(Vec2 position, Vec2 viewport) const {
    const auto on = [](double at, double of, int size) { return std::clamp(static_cast<int>(at * size / of + 1e-6), 0, size - 1); };
    return {on(position.x, viewport.x, pointer_width), on(position.y, viewport.y, pointer_height), pointer_.shown, pointer_.layer, {}};
}
void PadTest::end_click(const char* how, Time now) {
    if (click_.stage != Click::Stage::None && !click_.wheel)
        line("pad_click", now, number("id", click_.at.id) + number("x", click_.at.x) + number("y", click_.at.y) + text("result", how) + number("presses", click_.presses) + number("ms", (now - click_.began) / 1ms));
    click_.stage = Click::Stage::None;
    click_.answer.reset();
    click_.last = click_.wheel = false;
    click_.rows = 0;
    sink_.extra.reset();
}
// Before each frame for the game.
void PadTest::tend_click(Time now) {
    using Stage = Click::Stage;
    using Way = RowAnswer::Way;
    auto& c = click_;
    const bool in_menu = sink_.confirmed_at && sink_.confirmed() && sink_.context_known && sink_.context == Context::Menu;
    const auto snapshot = input_.snapshot(now);
    const std::array<std::uint64_t, 2> steps{snapshot.presses[index(Action::ScrollUp)], snapshot.presses[index(Action::ScrollDown)]};
    const auto before = std::exchange(c.steps, steps).value_or(steps);
    const int turned = static_cast<int>(steps[1] - before[1]) - static_cast<int>(steps[0] - before[0]);
    const auto wanted = std::exchange(c.wanted, std::nullopt);

    // Whoever uses the keys goes on from where the choice is now.
    if (!in_menu || sink_.own.any()) return end_click(c.last && sink_.clicked ? "done" : in_menu ? "keys" : "left", now);
    if (std::exchange(sink_.click_lost, false)) end_click("interrupted", now);
    const auto press = [&](PadOutput button, bool last) {
        c.button = button;
        c.last = last;
        c.since = c.pressed = now;
        c.stage = Stage::Pressing;
        sink_.extra = button;
        sink_.clicked = sink_.click_lost = false;
    };
    if (turned) {
        if (c.stage != Stage::None && !c.wheel && !c.last) end_click("wheel", now);
        if (c.stage == Stage::None || c.wheel) c.rows = std::clamp(c.rows + turned, -Click::most_rows, Click::most_rows);
    }
    if (wanted && pointer_.at) {
        const bool busy = c.stage == Stage::Pressing || c.stage == Stage::Released;
        end_click("another", now);
        const auto at = pointer_on(*wanted, snapshot.cursor.viewport);
        c.at = {(c.at.id + 1) % most_clicks, 0, at.x, at.y};
        c.began = c.since = now;
        c.presses = c.turns = c.unmoved = 0;
        c.stage = busy ? Stage::Released : Stage::Asking;  // the button that was down is up for a while first
    }
    if (c.stage == Stage::Pressing) {
        const bool held = c.last && usb_.keys()[index(Key::MouseLeft)] && now - c.since < Click::longest_hold;
        if (now - c.since < Click::press || held) return;
        sink_.extra.reset();
        c.since = now;
        c.stage = Stage::Released;
        return;
    }
    if (c.stage == Stage::Released) {
        if (now - c.since < Click::press) return;
        if (c.last) return end_click(sink_.clicked ? "done" : "left", now);
        if (c.wheel) {
            c.wheel = false;
            c.stage = Stage::None;
        } else {
            ++c.at.step;
            c.answer.reset();
            c.since = now;
            c.stage = Stage::Asking;
            return;
        }
    }
    if (c.stage == Stage::None) {
        if (!c.rows) return;
        c.wheel = true;
        press(c.rows > 0 ? PadOutput::Down : PadOutput::Up, false);
        c.rows += c.rows > 0 ? -1 : 1;
        return;
    }
    if (now - c.since >= Click::answers_within) return end_click("no_answer", now);
    const auto answer = std::exchange(c.answer, std::nullopt);
    if (!answer || answer->id != c.at.id || answer->step != c.at.step || answer->way == Way::Wait) return;
    if (answer->way == Way::None) return end_click("nothing", now);
    if (answer->way == Way::Here) return press(PadOutput::Cross, true);
    if (c.presses && answer->chosen == c.chosen) {  // the game has not moved yet, or cannot
        if (now - c.pressed < Click::moves_within) return;
        if (c.unmoved++) return end_click("stuck", now);
    } else c.unmoved = 0;
    const auto button = answer->way == Way::Up ? PadOutput::Up : answer->way == Way::Down ? PadOutput::Down : answer->way == Way::Left ? PadOutput::Left : PadOutput::Right;
    const auto opposite = [](PadOutput a, PadOutput b) { return (a == PadOutput::Up && b == PadOutput::Down) || (a == PadOutput::Left && b == PadOutput::Right); };
    if (c.presses && (opposite(button, c.button) || opposite(c.button, button)) && ++c.turns > Click::most_turns) return end_click("missed", now);
    if (++c.presses > Click::most_presses) return end_click("too_far", now);
    c.chosen = answer->chosen;
    press(button, false);
}
// Only while the pointer really is there, or about to come, the mouse no longer turns anything in a menu, and its left
// button is for the row under it (Click). With the middle button held it turns as before.
void PadTest::share_mouse(Time now) {
    if (!options_.prompts || !options_.menu_pointer) return;
    const auto lately = [&](const std::optional<Time>& t, Time within) { return t && now - *t < within; };
    const bool drawn = lately(pointer_.drawn, phone_counts), soon = lately(pointer_.since, Pointer::expected);
    if (pointer_.shown && !drawn && pointer_.since && !soon) pointer_.failed = true;
    const bool there = pointer_.shown && (drawn || (soon && !pointer_.failed && lately(pointer_.heard, phone_counts)));
    const bool turns = usb_.keys()[index(Key::MouseMiddle)];
    pointer_.there = there;
    input_.menu_pointer(there, there && turns);
    link_.mouse_turns_in_menus(!there || turns);
}
// At most one command a call, so that a flood of them cannot hold up the controller.
void PadTest::commands(Time now) {
    if (!options_.read) return;
    if (received_.size() <= longest_command) received_ += options_.read();
    const auto end = received_.find('\n');
    if (end == std::string::npos) {
        if (received_.size() > longest_command) { received_.clear(); skipping_ = true; }
        return;
    }
    const auto one = received_.substr(0, end);
    received_.erase(0, end + 1);
    if (!std::exchange(skipping_, false) && one.size() <= longest_command) command(one, now);
}
void PadTest::status(Time now) {
    const auto& c = sink_.pad.counters();
    line("pad_status", now, number("sent", static_cast<std::int64_t>(c.sent)) + number("failed", static_cast<std::int64_t>(c.failed)) +
                                number("longest_gap_us", c.longest_gap.count()) + number("longest_call_us", c.longest_call.count()) +
                                (sink_.confirmed() ? ",\"confirmed\":true" : ",\"confirmed\":false"));
    sink_.pad.next_period();
    next_status_ = now + 1s;
}

void PadTest::steps(Time now) {
    const auto passed = now - started_;
    while (next_step_ < std::size(script) && passed >= script[next_step_].at) {
        line("pad_step", now, number("number", static_cast<std::int64_t>(next_step_)) + text("text", script[next_step_].text));
        if (++next_step_ == std::size(script)) return stop("done", now);
    }
    const auto& s = script[next_step_ - 1];
    PadState state;
    if (s.button) state.buttons.set(index(*s.button));
    state.left.x = s.left_x;
    sink_.send(state, now);
}
void PadTest::choose(std::optional<Context> context, const char* minigame, Time now) {
    end_click("left", now);
    click_.wanted.reset();
    context_.assume(context, minigame);
    link_.refresh(now);  // now, not with the next frame: a key pressed in between is a new one
    if (context) {
        sink_.chosen = *context;
        sink_.chosen_minigame = minigame;
        sink_.known = true;
    }
    follow(now);
}
// Whose context it is, and why there is none. Simulated facts are always named as such.
std::string PadTest::context_fields() const {
    if (!automatic_) return "";
    const bool by_hand = context_.assumed().has_value();
    return text("context_from", by_hand ? "player" : options_.facts_from) + text("no_context", by_hand ? "none" : no_context_id(automatic_->why())) +
           (!by_hand && automatic_->assumed() ? ",\"context_assumed\":true" : ",\"context_assumed\":false");
}
void PadTest::follow(Time now) {
    if (automatic_ && !context_.assumed()) {
        link_.refresh(now);
        const auto& answer = automatic_->answer();
        sink_.known = answer.context.has_value();
        if (answer.context) {
            sink_.chosen = *answer.context;
            sink_.chosen_minigame = answer.minigame;
        }
    }
    const auto fields = (sink_.known ? text("context", context_id(sink_.chosen)) : ",\"context\":null") +
                        (sink_.chosen_minigame.empty() || !sink_.known ? "" : text("minigame", sink_.chosen_minigame));
    const auto from = context_fields() + (!automatic_ ? "" : by_hand_ ? ",\"by_hand\":true" : ",\"by_hand\":false");
    if (std::exchange(told_, fields + from) != fields + from) line("pad_context", now, fields + from);
    if (options_.facts_note) if (const auto note = options_.facts_note(now); !note.empty()) line("pad_facts", now, note);
}
void PadTest::greet(Time now, bool edits) {
    if (!automatic_) return;
    auto& e = sink_.enter;
    e.held = usb_.keys()[index(Key::Enter)];
    if (edits || context_.assumed()) e.on = false;
    // Held while it is plugged in again, it would look like a new press.
    if (usb_.taken() < std::exchange(devices_, usb_.taken())) greets_ = e.on = false;
    if (e.sent && now - started_ >= greets_for) greets_ = false;
    if (!greets_ || !e.held || before_[index(Key::Enter)] || edits || context_.assumed()) return;
    const auto config = input_.config();
    if (sink_.known)
        for (std::size_t a = 0; a < action_count; ++a)
            for (const auto& b : config.keys(sink_.chosen, static_cast<Action>(a))) if (b.key == Key::Enter) return;  // it has a use here
    e = {true, true, false, Time{0}, sink_.known, sink_.chosen, sink_.chosen_minigame};
}
void PadTest::keys(Time now) {
    // Without facts nobody else says what the game is doing. With them only after F6.
    struct Choice { Key key; Context context; const char* minigame; };
    constexpr Choice choices[] = {{Key::F1, Context::Menu, ""}, {Key::F2, Context::Gameplay, ""}, {Key::F3, Context::Vehicle, ""},
                                  {Key::F4, Context::Minigame, "hotwire"}};
    const auto down = usb_.keys();
    const bool edits = choosing_.state.waiting;  // the next key is for an action, in our tab of the Settings
    if (automatic_ && !edits && down[index(Key::F6)] && !before_[index(Key::F6)]) {
        by_hand_ = !by_hand_;
        if (!by_hand_ && context_.assumed()) choose({}, "", now);
        else follow(now);
    }
    const bool chooses = !edits && (!automatic_ || by_hand_);
    for (const auto& [key, context, minigame] : choices) {
        if (!chooses || !down[index(key)] || before_[index(key)] || (context == Context::Minigame && !playing())) continue;
        choose(context, minigame, now);
    }
    if (automatic_ && chooses && down[index(Key::F5)] && !before_[index(Key::F5)]) choose({}, "", now);
    if (!edits && down[index(Key::MouseLeft)] && !before_[index(Key::MouseLeft)] && pointer_.there) click_.wanted = input_.snapshot(now).cursor.position;
    greet(now, edits);
    if (down[index(Key::F7)] && !before_[index(Key::F7)] && pointer_.at) {
        pointer_.next = true;
        click_.wanted.reset();
        if (click_.stage != Click::Stage::None) end_click("keys", now);
    }
    if (playing() && !edits && sink_.known && sink_.chosen == Context::Menu) {
        const auto config = input_.config();
        for (const auto& b : config.keys(Context::Gameplay, Action::Map)) {
            if (!down[index(b.key)] || before_[index(b.key)]) continue;
            if (context_.assumed()) choose(Context::Map, "", now);
            else map_.open = map_.by_key = true;
            break;
        }
    }
    const bool removes = (down[index(Key::Backspace)] && !before_[index(Key::Backspace)]) || (down[index(Key::Delete)] && !before_[index(Key::Delete)]);
    before_ = down;
    if (playing()) {
        if (down[index(Key::F10)]) return stop("f10", now);
        commands(now);
        if (ended_) return;  // by a command: then the last result has been told
        tell_kept(false, now);
        if (ended_) return;
        share_mouse(now);  // each time: the middle button counts for the next movement
    }
    if (playing()) edit_keys(removes, now);
    if (now < next_pad_) return;
    // From the time it was due, so that a late frame does not delay all that follow.
    next_pad_ = now - next_pad_ < pad_every ? next_pad_ + pad_every : now + pad_every;
    hear_prompts(now);
    map_.busy = sink_.last.l2 || sink_.last.r2;
    for (const auto b : {PadOutput::L1, PadOutput::Left, PadOutput::Right}) map_.busy = map_.busy || sink_.last.buttons[index(b)];
    map_.busy = map_.busy || (map_.sits && sink_.last.buttons[index(PadOutput::R1)]);  // shooting from the car
    if ((map_.shop_seen || map_.list_seen) && !map_.shop && !map_.busy) {  // also one that is only pressed now
        const auto config = input_.config();
        const auto pressed = [&](Context c, Action a) { return std::ranges::any_of(config.keys(c, a), [&](const Binding& b) { return down[index(b.key)]; }); };
        if (!map_.sits) map_.busy = pressed(Context::Gameplay, Action::Aim) || pressed(Context::Gameplay, Action::Fire);
        else for (const auto a : {Action::Accelerate, Action::Brake}) for (const auto c : {Context::Vehicle, Context::Motorcycle}) map_.busy = map_.busy || pressed(c, a);
    }
    const bool scope = scope_there(now) && !map_.shop;  // its pages have the same prompt
    link_.wheel_scrolls(phone_scrolls(now) ? std::optional(PadLayout::Stick::Right) : std::nullopt);
    link_.wheel_steps(phone_open(now) && !phone_scrolls(now));
    link_.scope(scope);
    link_.slow_triggers(both_triggers(now));
    if (const std::array sees{phone_open(now), phone_scrolls(now), scope, map_.shop, both_triggers(now)}; std::exchange(told_seen_, sees) != sees)
        line("pad_sees", now, std::string(",\"phone\":") + (sees[0] ? "true" : "false") + ",\"scrolls\":" + (sees[1] ? "true" : "false") + ",\"scope\":" + (sees[2] ? "true" : "false") + ",\"shop\":" + (sees[3] ? "true" : "false") + ",\"triggers\":" + (sees[4] ? "true" : "false"));
    follow(now);
    if (playing() && options_.menu_pointer) tend_click(now);
    link_.update(now);
    if (sink_.last.buttons.any()) choosing_.moved = now;
    if (sink_.last.buttons[index(PadOutput::Touchpad)]) map_.pressed = now;
    map_.buttons(sink_.last, now);
    if (options_.measure && playing()) measure(now);
    if (playing()) {  // after the update: context and buttons belong together
        live(now);
        tell_prompts(now);
        tell_pointer(now);
        tell_tab(now, false);
        tell_scheme(now);
    }
    show(sink_.last, now);
}

bool PadTest::step(Time now) {
    if (ended_) return false;
    if (options_.mode != PadTestOptions::Mode::Steps) {
        if (!usb_.step(now)) {  // it has said why, and given the devices back
            ended_ = true;
            line("pad_end", now, text("reason", "usb_ended"));
            return false;
        }
        keys(now);
    } else if (now >= next_pad_) {
        next_pad_ = now + pad_every;
        steps(now);
    }
    if (ended_) return false;
    if (!writable_) stop("output_closed", now);
    else if (!sink_.pad.present()) stop("removed_by_guard", now);
    else if (sink_.failures >= most_failures) stop("send_failed", now);
    else if (now >= next_status_) status(now);
    return !ended_;
}
}  // namespace kbm::diag
