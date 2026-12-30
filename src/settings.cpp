// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/settings.hpp"
#include "json.hpp"
#include "settings_list.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <utility>

namespace kbm {
namespace {
using T = Json::Type;

std::string quote(std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
    return out + '"';
}
std::string flag(bool b) { return b ? "true" : "false"; }
// `write` appends one item.
template <class List, class F> std::string join(const List& list, F write) {
    std::string out;
    for (const auto& item : list) out += (out.empty() ? "" : ",") + write(item);
    return out;
}
std::string value_text(bool v) { return flag(v); }
std::string value_text(int v) { return std::to_string(v); }
std::string value_text(double v) { return write_number(v); }

template <class F> void each_action(Scope c, F f) {
    for (std::size_t a = 0; a < action_count; ++a)
        if (action_available(static_cast<Action>(a), c)) f(static_cast<Action>(a));
}

std::string write_config(const Config& config) {
    std::string settings = "\"aim.backend\":" + quote(aim_backend_id(config.aim.backend)), bindings;
    each_setting(config, [&](const char* s, const char* n, const auto& v, double, double, const char*) {
        settings += "," + quote(std::string(s) + "." + n) + ":" + value_text(v);
    });
    std::string own;
    for (std::size_t c = 0; c < scope_count; ++c) {
        const auto scope = Scope::at(c);
        std::string actions, set;
        each_action(scope, [&](Action a) {
            actions += (actions.empty() ? "" : ",") + quote(action_id(a)) + ":[" +
                       join(config.keys(scope, a), [](const Binding& b) { return quote(binding_text(b)); }) + "]";
            if (config.own[c][index(a)]) set += (set.empty() ? "" : ",") + quote(action_id(a));
        });
        bindings += (c ? "," : "") + quote(scope_id(scope)) + ":{" + actions + "}";
        own += (c ? "," : "") + quote(scope_id(scope)) + ":[" + set + "]";
    }
    return "{\"layout\":" + quote(layout_id(config.layout)) + ",\"settings\":{" + settings + "},\"bindings\":{" + bindings +
           "},\"own\":{" + own + "}}";
}

std::string_view code_id(IssueCode code) {
    switch (code) {
        case IssueCode::Io: return "io";
        case IssueCode::Syntax: return "syntax";
        case IssueCode::Version: return "version";
        case IssueCode::UnknownName: return "unknown_name";
        case IssueCode::Duplicate: return "duplicate";
        case IssueCode::OutOfRange: return "out_of_range";
        case IssueCode::NotAvailable: return "not_available";
        case IssueCode::BadTrigger: return "bad_trigger";
        case IssueCode::TooManyKeys: return "too_many_keys";
        case IssueCode::Conflict: return "conflict";
        case IssueCode::NeedsNumpad: return "needs_numpad";
        case IssueCode::WheelCannotHold: return "wheel_cannot_hold";
        case IssueCode::LayerUnreachable: return "layer_unreachable";
        case IssueCode::EssentialUnbound: return "essential_unbound";
    }
    return "syntax";
}
std::string write_issues(const std::vector<Issue>& issues) {
    return "\"issues\":[" + join(issues, [](const Issue& i) {
        std::string out = "{\"severity\":" + quote(i.severity == Severity::Error ? "error" : "warning") +
                          ",\"code\":" + quote(code_id(i.code)) + ",\"message\":" + quote(i.message);
        if (!i.setting.empty()) out += ",\"setting\":" + quote(i.setting);
        if (i.context) out += ",\"context\":" + quote(scope_id(*i.context));
        if (i.action) out += ",\"action\":" + quote(action_id(*i.action));
        if (i.key) out += ",\"key\":" + quote(key_name(*i.key));
        if (!i.actions.empty())
            out += ",\"actions\":[" + join(i.actions, [](Action a) { return quote(action_id(a)); }) + "]";
        return out + "}";
    }) + "]";
}

std::string describe() {
    const auto defaults = default_config();
    std::string layouts, settings, contexts, layers, triggers, keys;
    for (std::size_t i = 0; i < layout_count; ++i) {
        const auto layout = static_cast<KeyboardLayout>(i);
        layouts += (i ? ",{\"id\":" : "{\"id\":") + quote(layout_id(layout)) + ",\"label\":" + quote(layout_label(layout)) + "}";
    }
    settings = R"({"id":"aim.backend","label":"Aiming method","type":"choice","choices":["auto","stick","native"],"default":)" +
               quote(aim_backend_id(defaults.aim.backend)) + "}";
    each_setting(defaults, [&](const char* s, const char* n, const auto& v, double low, double high, const char* label) {
        using V = std::remove_cvref_t<decltype(v)>;
        settings += ",{\"id\":" + quote(std::string(s) + "." + n) + ",\"label\":" + quote(label);
        if constexpr (std::is_same_v<V, bool>) settings += ",\"type\":\"boolean\"";
        else settings += std::string(",\"type\":") + (std::is_same_v<V, int> ? "\"integer\"" : "\"number\"") +
                         ",\"min\":" + write_number(low) + ",\"max\":" + write_number(high);
        settings += ",\"default\":" + value_text(v) + "}";
    });
    for (std::size_t c = 0; c < scope_count; ++c) {
        const auto scope = Scope::at(c);
        std::string actions;
        each_action(scope, [&](Action a) {
            actions += (actions.empty() ? "{\"id\":" : ",{\"id\":") + quote(action_id(a)) + ",\"label\":" + quote(action_label(a)) +
                       ",\"essential\":" + flag(action_essential(a, scope)) + "}";
        });
        auto& list = scope.is_layer() ? layers : contexts;
        list += (list.empty() ? "{\"id\":" : ",{\"id\":") + quote(scope_id(scope)) + ",\"label\":" + quote(scope_label(scope));
        if (scope.is_layer()) {
            std::string where;
            for (std::size_t i = 0; i < context_count; ++i)
                if (layer_contexts(scope.layer()) & in(Scope::at(i))) where += (where.empty() ? "" : ",") + quote(scope_id(Scope::at(i)));
            const auto opener = layer_opener(scope.layer());
            list += ",\"contexts\":[" + where + "],\"opener\":" + (opener ? quote(action_id(*opener)) : "null");
        }
        list += ",\"actions\":[" + actions + "]}";
    }
    for (std::size_t t = 0; t < trigger_count; ++t) {
        const auto trigger = static_cast<Trigger>(t);
        const bool pointer = trigger == Trigger::Click || trigger == Trigger::Drag;
        triggers += (t ? ",{\"id\":" : "{\"id\":") + quote(trigger_id(trigger)) + ",\"label\":" + quote(trigger_label(trigger)) +
                    ",\"wheel\":" + flag(trigger == Trigger::Press || trigger == Trigger::Toggle) + ",\"pointer_only\":" + flag(pointer) + "}";
    }
    for (std::size_t k = 0; k < key_count; ++k) {
        const auto key = static_cast<Key>(k);
        keys += (k ? ",{\"name\":" : "{\"name\":") + quote(key_name(key)) + ",\"glyph\":" + quote(key_glyph(key)) +
                ",\"capturable\":" + flag(key != Key::Escape) + ",\"can_hold\":" + flag(!is_wheel(key)) + "}";
    }
    return "\"max_keys_per_action\":" + std::to_string(max_bindings_per_action) + ",\"layouts\":[" + layouts + "],\"settings\":[" + settings +
           "],\"contexts\":[" + contexts + "],\"layers\":[" + layers + "],\"triggers\":[" + triggers + "],\"keys\":[" + keys + "]";
}

bool only(const Json& object, std::initializer_list<std::string_view> allowed) {
    return std::all_of(object.names.begin(), object.names.end(), [&](const auto& name) {
        return std::find(allowed.begin(), allowed.end(), name) != allowed.end();
    });
}
// Written as plain digits, and small enough for a double to hold exactly.
std::optional<std::uint64_t> whole(const Json* j) {
    if (!j || !j->is(T::Number) || !j->digits || j->number > 9007199254740991.)
        return std::nullopt;
    return static_cast<std::uint64_t>(j->number);
}

struct Draft {
    Config config;
    std::string malformed;      // the shape is wrong: a mistake in the client
    std::vector<Issue> issues;  // the shape is right, but a value is not usable
    bool complete = true;       // false: config lacks a value that could not be read
};
Draft read_config(const Json* json) {
    Draft d;
    const auto bad = [&](std::string why) { if (d.malformed.empty()) d.malformed = std::move(why); };
    const auto* settings = json && json->is(T::Object) ? json->find("settings") : nullptr;
    const auto* bindings = json && json->is(T::Object) ? json->find("bindings") : nullptr;
    const auto* layout = json && json->is(T::Object) ? json->find("layout") : nullptr;
    const auto* own = json && json->is(T::Object) ? json->find("own") : nullptr;
    if (!layout || !settings || !bindings || !own || !own->is(T::Object) || !layout->is(T::String) || !settings->is(T::Object) || !bindings->is(T::Object) ||
        json->items.size() != 4) {
        bad("config needs exactly layout, settings, bindings and own");
        return d;
    }
    if (const auto known_layout = parse_layout(layout->text)) d.config.layout = *known_layout;
    else {
        Issue issue{Severity::Error, IssueCode::UnknownName, "unknown keyboard layout"};
        issue.setting = "keyboard.layout";
        d.issues.push_back(std::move(issue));
        d.complete = false;
    }
    const auto* backend = settings->find("aim.backend");
    if (!backend || !backend->is(T::String)) {
        bad("aim.backend is missing or has the wrong type");
        return d;
    }
    if (const auto preference = parse_aim_backend(backend->text)) d.config.aim.backend = *preference;
    else {
        Issue issue{Severity::Error, IssueCode::UnknownName, "unknown aim backend"};
        issue.setting = "aim.backend";
        d.issues.push_back(std::move(issue));
        d.complete = false;
    }
    std::size_t known = 1;
    each_setting(d.config, [&](const char* s, const char* n, auto& target, double, double, const char*) {
        using V = std::remove_reference_t<decltype(target)>;
        const auto id = std::string(s) + "." + n;
        const auto* v = settings->find(id);
        if (!v || !v->is(std::is_same_v<V, bool> ? T::Boolean : T::Number)) return bad(id + " is missing or has the wrong type");
        ++known;
        if constexpr (std::is_same_v<V, bool>) target = v->boolean;
        else if constexpr (std::is_same_v<V, double>) target = v->number;
        else if (v->number == std::floor(v->number) && std::abs(v->number) <= std::numeric_limits<int>::max())
            target = static_cast<int>(v->number);
        else {
            Issue issue{Severity::Error, IssueCode::OutOfRange, id + " must be a whole number in range"};
            issue.setting = id;
            d.issues.push_back(std::move(issue));
            d.complete = false;
        }
    });
    if (known != settings->items.size()) bad("config has an unknown setting");
    if (bindings->items.size() != scope_count || own->items.size() != scope_count) bad("config needs every context and layer exactly once");
    const auto defaults = default_config(d.config.layout);
    for (std::size_t c = 0; c < scope_count; ++c) {
        const auto context = Scope::at(c);
        const auto where = std::string(scope_id(context));
        const auto* actions = bindings->find(where);
        if (!actions || !actions->is(T::Object)) { bad("bindings." + where + " is missing"); continue; }
        std::size_t found = 0;
        each_action(context, [&](Action a) {
            const auto name = where + "." + std::string(action_id(a));
            const auto* keys = actions->find(action_id(a));
            if (!keys || !keys->is(T::Array)) return bad("bindings." + name + " is missing or not a list");
            ++found;
            // Also bounds the reply: every key can cause an issue.
            if (keys->items.size() > max_bindings_per_action) return bad("bindings." + name + " has too many keys");
            for (const auto& k : keys->items) {
                if (!k.is(T::String)) return bad("bindings." + name + " must list keys as text");
                if (const auto key = parse_binding(k.text)) { d.config.bindings[c][index(a)].push_back(*key); continue; }
                Issue issue{Severity::Error, IssueCode::UnknownName, name + ": unknown key"};
                issue.context = context;
                issue.action = a;
                d.issues.push_back(std::move(issue));
                d.complete = false;
            }
        });
        if (found != actions->items.size()) bad("bindings." + where + " has an unknown action");
        // Keys that differ from the default are the player's, whether or not the client says so.
        for (std::size_t a = 0; a < action_count; ++a) d.config.own[c][a] = d.config.bindings[c][a] != defaults.bindings[c][a];
        const auto* set = own->find(where);
        if (!set || !set->is(T::Array)) { bad("own." + where + " is missing or not a list"); continue; }
        for (const auto& name : set->items) {
            const auto action = name.is(T::String) ? parse_action(name.text) : std::nullopt;
            if (!action || !action_available(*action, context)) { bad("own." + where + " has an unknown action"); continue; }
            d.config.own[c].set(index(*action));
        }
    }
    if (!d.malformed.empty()) return d;
    auto more = validate(d.config);
    d.issues.insert(d.issues.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    return d;
}

std::string reply(const std::string& id, const std::string& rest) {
    return "{\"id\":" + id + ",\"ok\":true" + (rest.empty() ? "" : ",") + rest + "}";
}
std::string refuse(const std::string& id, std::string_view error, const std::string& rest = {}) {
    return "{\"id\":" + id + ",\"ok\":false,\"error\":" + quote(error) + (rest.empty() ? "" : ",") + rest + "}";
}
std::string message(std::string_view text) { return "\"message\":" + quote(text); }
}  // namespace

std::vector<SettingsMessage> SettingsService::poll(Time now) {
    if (!waiting_) return {};
    auto s = input_.snapshot(now);
    std::string rest = "\"waiting\":false,\"result\":";
    // Keys arrive on another thread, so the capture may end between these calls. Only the
    // call that really ended it may say so.
    if (s.capture.started == waiting_->capture && s.capture.waiting) {
        if (s.config_revision == waiting_->revision) return {};
        if (input_.cancel_capture(now, waiting_->capture)) rest += quote("superseded");
        else s = input_.snapshot(now);
    }
    if (rest.ends_with(':')) {
        if (s.capture.started != waiting_->capture) rest += quote("superseded");
        else {
            rest += quote(capture_end_id(s.capture.end));
            if (s.capture.end == CaptureEnd::Captured) rest += ",\"key\":" + quote(key_name(s.capture.key));
        }
    }
    const auto done = *std::exchange(waiting_, std::nullopt);
    return {{done.client, reply(done.id, rest)}};
}

void SettingsService::disconnected(std::uint64_t client, Time now) {
    seen_.erase(client);
    asked_.erase(client);
    if (!waiting_ || waiting_->client != client) return;
    input_.cancel_capture(now, waiting_->capture);
    waiting_.reset();
}

std::vector<SettingsMessage> SettingsService::handle(std::uint64_t client, std::string_view text, Time now) {
    auto out = poll(now);  // a capture that has already ended is reported first
    const auto send = [&](std::string json) { out.push_back({client, std::move(json)}); return out; };

    if (text.size() > max_request) return send(refuse("null", "bad_request", message("the request is too large")));
    const auto parsed = parse_json(text);
    if (!parsed || !parsed->is(T::Object)) return send(refuse("null", "bad_request", message("not a JSON object")));
    const auto& q = *parsed;
    const auto number = whole(q.find("id"));
    if (!number) return send(refuse("null", "bad_request", message("id must be a whole number")));
    const auto id = std::to_string(*number);
    const auto bad = [&](std::string_view why) { return send(refuse(id, "bad_request", message(why))); };
    if (whole(q.find("api")) != 2u) return send(refuse(id, "unsupported_api", "\"api\":2"));
    if (waiting_ && waiting_->client == client && waiting_->id == id) return bad("this id is waiting for a key");
    const auto* op_field = q.find("op");
    if (!op_field || !op_field->is(T::String)) return bad("op is missing");
    const auto& op = op_field->text;

    const auto view = input_.view(now);
    const auto revision = view.snapshot.config_revision;
    const auto stale = [&] { return whole(q.find("revision")) != revision; };
    const auto send_stale = [&] {
        if (!whole(q.find("revision"))) return bad("revision must be a whole number");
        return send(refuse(id, "stale", "\"applied_revision\":" + std::to_string(revision)));
    };

    if (op == "describe") {
        if (!only(q, {"api", "id", "op"})) return bad("unknown field");
        return send(reply(id, describe()));
    }
    if (op == "read") {
        if (!only(q, {"api", "id", "op"})) return bad("unknown field");
        const auto file = load_config_file(path_);
        if (file.ok()) seen_.insert_or_assign(client, file.config);
        else seen_.erase(client);
        asked_.erase(client);
        std::string saved = "null", saved_revision = "null", state = "ok";
        if (file.ok()) {
            saved = write_config(file.config);
            if (file.config == *view.config) saved_revision = std::to_string(revision);
            else if (saved_ && saved_->config == file.config) saved_revision = std::to_string(saved_->revision);
        } else {
            state = config_file_exists(path_) ? "invalid" : "missing";
        }
        return send(reply(id, "\"applied_revision\":" + std::to_string(revision) + ",\"saved_revision\":" + saved_revision +
                                  ",\"file\":" + quote(state) + ",\"config\":" + write_config(*view.config) +
                                  ",\"saved_config\":" + saved));
    }
    if (op == "validate") {
        if (!only(q, {"api", "id", "op", "config"})) return bad("unknown field");
        const auto draft = read_config(q.find("config"));
        if (!draft.malformed.empty()) return bad(draft.malformed);
        return send(reply(id, "\"valid\":" + flag(!has_errors(draft.issues)) + "," + write_issues(draft.issues)));
    }
    if (op == "rebind") {
        if (!only(q, {"api", "id", "op", "config", "context", "action", "slot", "key", "on", "with"})) return bad("unknown field");
        const auto draft = read_config(q.find("config"));
        if (!draft.malformed.empty()) return bad(draft.malformed);
        const auto name = [&](const char* field) {
            const auto* j = q.find(field);
            return j && j->is(T::String) ? std::string_view(j->text) : std::string_view{};
        };
        const auto context = parse_scope(name("context"));
        const auto action = parse_action(name("action"));
        const auto slot = whole(q.find("slot"));
        const auto key_name = parse_key(name("key"));
        const auto trigger = q.find("on") ? parse_trigger(name("on")) : Trigger::Press;
        const auto* with_field = q.find("with");
        const auto with = parse_key(name("with"));
        const auto* key_field = q.find("key");
        if (!context || !action || !action_available(*action, *context)) return bad("unknown context or action");
        if (!slot || *slot > max_bindings_per_action) return bad("slot is not usable");
        if (!key_name && (!key_field || !key_field->is(T::Null))) return bad("unknown key");
        if (!trigger) return bad("unknown trigger");
        if (!with && with_field && !with_field->is(T::Null)) return bad("unknown key in with");
        std::optional<Binding> key;
        if (key_name) key = Binding{*key_name, *trigger, with.value_or(Key::Count)};
        if (!draft.complete) return send(refuse(id, "invalid", write_issues(draft.issues)));
        // An unfinished number elsewhere in the draft must not block editing a key.
        auto bindings = draft.config;
        bindings.mouse = {};
        bindings.device = {};
        bindings.gestures = {};
        bindings.analog = {};
        bindings.stick_aim = {};
        bindings.native_aim = {};
        auto edited = rebind(bindings, *context, *action, static_cast<std::size_t>(*slot), key);
        if (!edited.ok()) return send(refuse(id, "invalid", write_issues(edited.issues)));
        edited.config.mouse = draft.config.mouse;
        edited.config.device = draft.config.device;
        edited.config.gestures = draft.config.gestures;
        edited.config.analog = draft.config.analog;
        edited.config.stick_aim = draft.config.stick_aim;
        edited.config.native_aim = draft.config.native_aim;
        return send(reply(id, "\"config\":" + write_config(edited.config) + "," + write_issues(validate(edited.config))));
    }
    if (op == "reset") {
        if (!only(q, {"api", "id", "op", "config", "context", "action"})) return bad("unknown field");
        const auto draft = read_config(q.find("config"));
        if (!draft.malformed.empty()) return bad(draft.malformed);
        const auto* c = q.find("context");
        const auto* a = q.find("action");
        const auto scope = c && c->is(T::String) ? parse_scope(c->text) : std::nullopt;
        const auto action = a && a->is(T::String) ? parse_action(a->text) : std::nullopt;
        if ((c && !scope) || (a && (!action || !scope || !action_available(*action, *scope)))) return bad("unknown context or action");
        if (!draft.complete) return send(refuse(id, "invalid", write_issues(draft.issues)));
        auto edited = draft.config;
        if (scope) edited = reset_bindings(edited, *scope, action);
        else for (std::size_t s = 0; s < scope_count; ++s) edited = reset_bindings(edited, Scope::at(s));
        return send(reply(id, "\"config\":" + write_config(edited) + "," + write_issues(validate(edited))));
    }
    if (op == "set_layout") {
        if (!only(q, {"api", "id", "op", "config", "layout"})) return bad("unknown field");
        const auto draft = read_config(q.find("config"));
        if (!draft.malformed.empty()) return bad(draft.malformed);
        const auto* to = q.find("layout");
        const auto layout = to && to->is(T::String) ? parse_layout(to->text) : std::nullopt;
        if (!layout) return bad("unknown layout");
        if (!draft.complete) return send(refuse(id, "invalid", write_issues(draft.issues)));
        const auto edited = switch_layout(draft.config, *layout);
        return send(reply(id, "\"config\":" + write_config(edited) + "," + write_issues(validate(edited))));
    }
    if (op == "apply") {
        if (!only(q, {"api", "id", "op", "config", "revision"})) return bad("unknown field");
        if (stale()) return send_stale();
        const auto draft = read_config(q.find("config"));
        if (!draft.malformed.empty()) return bad(draft.malformed);
        if (has_errors(draft.issues)) return send(refuse(id, "invalid", write_issues(draft.issues)));
        const auto done = input_.replace_config(draft.config, revision, now);  // checks once more, in one step
        if (!done.revision) return send(refuse(id, "stale", "\"applied_revision\":" + std::to_string(input_.snapshot(now).config_revision)));
        send(reply(id, "\"applied_revision\":" + std::to_string(*done.revision) + "," + write_issues(draft.issues)));
        for (auto& ended : poll(now)) out.push_back(std::move(ended));  // superseded
        return out;
    }
    if (op == "save") {
        if (!only(q, {"api", "id", "op", "revision", "replace_invalid", "replace_changed"})) return bad("unknown field");
        const auto* invalid = q.find("replace_invalid");
        const auto* changed = q.find("replace_changed");
        if (invalid && !invalid->is(T::Boolean)) return bad("replace_invalid must be true or false");
        if (changed && !changed->is(T::Boolean)) return bad("replace_changed must be true or false");
        if (stale()) return send_stale();
        // The player may have edited the file by hand, with or without a mistake. Do not lose that silently.
        if (config_file_exists(path_)) {
            const auto file = load_config_file(path_);
            if (!file.ok() && !(invalid && invalid->boolean)) return send(refuse(id, "file_invalid"));
            const auto is = [&](const auto& known) {
                const auto at = known.find(client);
                return at != known.end() && at->second == file.config;
            };
            if (file.ok() && file.config != *view.config && !is(seen_) && !(saved_ && saved_->config == file.config) &&
                !(changed && changed->boolean && is(asked_))) {
                asked_.insert_or_assign(client, file.config);  // permission covers this edit, not a later one
                return send(refuse(id, "file_changed"));
            }
        }
        if (const auto issues = save_config_file(*view.config, path_); has_errors(issues))
            return send(refuse(id, "io", message("the file could not be written")));
        saved_ = Saved{revision, *view.config};
        asked_.erase(client);
        return send(reply(id, "\"saved_revision\":" + std::to_string(revision)));
    }
    if (op == "capture_start") {
        if (!only(q, {"api", "id", "op", "revision"})) return bad("unknown field");
        if (stale()) return send_stale();
        // A capture that has just ended still owes its client a result.
        if (waiting_) return send(refuse(id, "busy"));
        const auto capture = input_.start_capture(now, capture_timeout);
        if (!capture) return send(refuse(id, input_.snapshot(now).capture.waiting ? "busy" : "unfocused"));
        waiting_ = Waiting{client, id, capture, revision};
        return send(reply(id, "\"waiting\":true"));
    }
    if (op == "capture_cancel") {
        if (!only(q, {"api", "id", "op", "capture"})) return bad("unknown field");
        const auto capture = whole(q.find("capture"));
        if (!capture) return bad("capture must be the id of a capture_start");
        if (!waiting_ || waiting_->client != client || waiting_->id != std::to_string(*capture))
            return send(refuse(id, "not_capturing"));
        // If a key came first, the client gets that result instead.
        if (input_.cancel_capture(now, waiting_->capture)) send(reply(id, "\"cancelled\":true"));
        else send(refuse(id, "not_capturing"));
        for (auto& ended : poll(now)) out.push_back(std::move(ended));
        return out;
    }
    return send(refuse(id, "unknown_op"));
}
}  // namespace kbm
