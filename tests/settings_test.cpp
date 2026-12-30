// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/json.hpp"
#include "kbm/replay.hpp"
#include "kbm/settings.hpp"
#include "test.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <thread>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Rig {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / ("kbm-settings-" + std::to_string(std::random_device{}()));
    std::string path = (dir / "kbm.cfg").string();
    Input input;
    SettingsService service{input, path};
    Time t{0};
    std::vector<SettingsMessage> last;
    Rig() { std::filesystem::create_directory(dir); }
    ~Rig() { std::error_code e; std::filesystem::remove_all(dir, e); }
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    Time tick(Time by = 1ms) { return t += by; }
    // The first reply; all of them are in `last`.
    Json ask(const std::string& request, std::uint64_t client = 1) {
        last = service.handle(client, request, tick());
        CHECK(!last.empty());
        return *parse_json(last.front().json);
    }
    void poll() { last = service.poll(tick()); }
    std::string config() {  // the applied configuration, as text
        ask(R"({"api":2,"id":900,"op":"read"})");
        const auto& s = last.back().json;
        const auto from = s.find("\"config\":") + 9;
        return s.substr(from, s.find(",\"saved_config\":") - from);
    }
    void write(const std::string& text) { std::ofstream(path) << text; }
};
std::string text(const Json& j, std::string_view name) {
    const auto* v = j.find(name);
    return v ? v->text : "(absent)";
}
bool ok(const Json& j) { return j.find("ok")->boolean; }
double number(const Json& j, std::string_view name) { const auto* v = j.find(name); return v ? v->number : -1; }
std::string with(std::string s, const std::string& from, const std::string& to) {
    const auto at = s.find(from);
    CHECK(at != std::string::npos);
    return s.replace(at, from.size(), to);
}
std::string request(int id, const std::string& op, const std::string& rest) {
    return "{\"api\":2,\"id\":" + std::to_string(id) + ",\"op\":\"" + op + "\"," + rest + "}";
}
// Enough to send a parsed fixture back. Names and texts in them need no escaping.
std::string write(const Json& j) {
    std::string out;
    switch (j.type) {
        case Json::Type::Null: return "null";
        case Json::Type::Boolean: return j.boolean ? "true" : "false";
        case Json::Type::Number: { std::ostringstream n; n.precision(17); n << j.number; return n.str(); }
        case Json::Type::String: return '"' + j.text + '"';
        case Json::Type::Array:
            for (const auto& i : j.items) out += (out.empty() ? "" : ",") + write(i);
            return '[' + out + ']';
        case Json::Type::Object:
            for (std::size_t i = 0; i < j.items.size(); ++i) out += (i ? ",\"" : "\"") + j.names[i] + "\":" + write(j.items[i]);
            return '{' + out + '}';
    }
    return out;
}
const std::string start = R"({"api":2,"id":8,"op":"capture_start","revision":0})";
}  // namespace

TEST(json_reader_is_strict) {
    for (const auto* good : {"{}", "[]", " [1, -0.5e2 ,true,null,\"a\\n\\u0041\"] ", "{\"a\":{\"b\":[]}}"}) CHECK(parse_json(good));
    for (const auto* bad : {"", "{", "[1,]", "{\"a\":1,}", "{\"a\":1,\"a\":2}", "01", "+1", "1.", ".5", "1e", "1e999", "nul",
                            "\"a", "\"\\x\"", "\"\\u12\"", "{} {}", "{a:1}", "[1 2]", "'a'", "NaN", "\"\n\""}) CHECK(!parse_json(bad));
    CHECK(parse_json("\"\\u0041\\\\\"")->text == "A\\");
    CHECK(!parse_json(std::string(100000, '[')));  // must not exhaust the stack
}

// Every example a UI may rely on is replayed against the real service.
TEST(settings_fixtures_match_the_service) {
    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(KBM_SOURCE_DIR "/fixtures/settings")) {
        ++files;
        std::ifstream in(entry.path());
        const auto fixture = parse_json(std::string(std::istreambuf_iterator<char>(in), {}));
        CHECK(fixture);
        Rig r;
        if (text(*fixture, "file") == "default") std::filesystem::copy_file(KBM_SOURCE_DIR "/fixtures/default.cfg", r.path);
        if (text(*fixture, "file") == "compact") std::filesystem::copy_file(KBM_SOURCE_DIR "/fixtures/compact.cfg", r.path);
        std::vector<SettingsMessage> replies;
        const auto take = [&](std::vector<SettingsMessage> more) { for (auto& m : more) replies.push_back(std::move(m)); };
        for (const auto& step : fixture->find("exchange")->items) {
            CHECK(step.items.size() == 1);
            const auto& kind = step.names[0];
            const auto& what = step.items[0];
            if (kind == "reply") {
                CHECK(!replies.empty());
                if (*parse_json(replies.front().json) != what) fail_check(entry.path().c_str(), 0, replies.front().json.substr(0, 300));
                replies.erase(replies.begin());
                continue;
            }
            CHECK(replies.empty());
            if (kind == "write") {
                r.write(what.text);
            } else if (kind == "request") {
                take(r.service.handle(1, write(what), r.tick()));
            } else {
                r.input.snapshot(r.tick());
                for (const auto& e : parse_replay(what.text).events) e.apply(r.input);
                take(r.service.poll(r.tick()));
            }
        }
        CHECK(replies.empty());
    }
    // Named, so that a lost example is a failure and not a shorter test.
    for (const char* name : {"apply_and_save", "apply_invalid", "apply_stale", "capture", "capture_cancel", "capture_superseded",
                             "describe", "read", "read_compact", "read_no_file", "rebind_conflict", "rebind_essential",
                             "rebind_bad_trigger", "rebind_combination", "rebind_hold", "reset", "save_file_changed", "set_layout"}) {
        CHECK(std::filesystem::exists(std::string(KBM_SOURCE_DIR "/fixtures/settings/") + name + ".json"));
        --files;
    }
    CHECK(files == 0);
}

TEST(saving_does_not_silently_replace_a_valid_edit_made_by_hand) {
    Rig r;
    r.write("version = 1\n");
    r.ask(R"({"api":2,"id":1,"op":"read"})");
    const auto draft = with(r.config(), "\"mouse.sensitivity\":1", "\"mouse.sensitivity\":2");
    CHECK(ok(r.ask(request(2, "apply", "\"revision\":0,\"config\":" + draft))));
    r.write("version = 1\n[bindings.gameplay]\njump = J\n");
    CHECK(text(r.ask(R"({"api":2,"id":3,"op":"save","revision":1})"), "error") == "file_changed");
    CHECK(load_config_file(r.path).config.keys(Context::Gameplay, Action::Jump) == std::vector<Binding>{Key::J});
    // A permission for one problem is not one for the other.
    CHECK(text(r.ask(R"({"api":2,"id":4,"op":"save","revision":1,"replace_invalid":true})"), "error") == "file_changed");
    CHECK(ok(r.ask(R"({"api":2,"id":5,"op":"save","revision":1,"replace_changed":true})")));
    CHECK(ok(r.ask(R"({"api":2,"id":6,"op":"save","revision":1})")));  // our own write is no edit
    r.write("version = 1\n[bindings.gameplay]\njump = K\n");
    r.ask(R"({"api":2,"id":7,"op":"read"})");  // now the client has seen it
    CHECK(ok(r.ask(R"({"api":2,"id":8,"op":"save","revision":1})")));
    // What another client read says nothing about this one, and a permission covers one edit only.
    r.write("version = 1\n[bindings.gameplay]\njump = L\n");
    r.ask(R"({"api":2,"id":20,"op":"read"})", 2);
    CHECK(text(r.ask(R"({"api":2,"id":21,"op":"save","revision":1})"), "error") == "file_changed");
    r.write("version = 1\n[bindings.gameplay]\njump = O\n");
    CHECK(text(r.ask(R"({"api":2,"id":22,"op":"save","revision":1,"replace_changed":true})"), "error") == "file_changed");
    CHECK(ok(r.ask(R"({"api":2,"id":23,"op":"save","revision":1,"replace_changed":true})")));
    r.write("version = 9\n");
    CHECK(text(r.ask(R"({"api":2,"id":9,"op":"save","revision":1,"replace_changed":true})"), "error") == "file_invalid");
}
TEST(applied_draft_takes_effect_and_survives_saving) {
    Rig r;
    CHECK(text(r.ask(R"({"api":2,"id":1,"op":"read"})"), "file") == "missing");
    const auto draft = with(r.config(), "\"mouse.sensitivity\":1", "\"mouse.sensitivity\":2.5");
    CHECK(number(r.ask(request(2, "apply", "\"revision\":0,\"config\":" + draft)), "applied_revision") == 1);
    CHECK(r.input.config().mouse.sensitivity == 2.5 && !std::filesystem::exists(r.path));
    CHECK(ok(r.ask(R"({"api":2,"id":3,"op":"save","revision":1})")));
    CHECK(load_config_file(r.path).config == r.input.config());
    const auto read = r.ask(R"({"api":2,"id":4,"op":"read"})");
    CHECK(text(read, "file") == "ok" && number(read, "saved_revision") == 1 && *read.find("config") == *read.find("saved_config"));
}
TEST(stale_requests_change_nothing) {
    Rig r;
    const auto draft = with(r.config(), "\"mouse.sensitivity\":1", "\"mouse.sensitivity\":2");
    CHECK(ok(r.ask(request(1, "apply", "\"revision\":0,\"config\":" + draft))));
    const auto before = r.input.config();
    for (const auto& q : {request(2, "apply", "\"revision\":0,\"config\":" + draft), request(3, "save", "\"revision\":0"),
                          request(4, "capture_start", "\"revision\":0")}) {
        const auto a = r.ask(q);
        CHECK(text(a, "error") == "stale" && number(a, "applied_revision") == 1);
    }
    CHECK(r.input.config() == before && !std::filesystem::exists(r.path) && !r.input.snapshot(r.t).capture.waiting);
}
TEST(malformed_requests_are_refused) {
    Rig r;
    const auto config = r.config();
    const auto error = [&](const std::string& q) { const auto a = r.ask(q); CHECK(!ok(a)); return text(a, "error"); };
    CHECK(error("nonsense") == "bad_request");
    CHECK(error("[]") == "bad_request");
    CHECK(error(R"({"api":2,"op":"read"})") == "bad_request");
    CHECK(error(R"({"api":2,"id":1.5,"op":"read"})") == "bad_request");
    CHECK(error(R"({"api":1,"id":1,"op":"read"})") == "unsupported_api");
    CHECK(error(R"({"api":2,"id":1,"op":"erase"})") == "unknown_op");
    CHECK(error(R"({"api":2,"id":1,"op":"read","extra":1})") == "bad_request");
    CHECK(error(std::string(SettingsService::max_request + 1, ' ')) == "bad_request");
    const auto validate = [&](const std::string& c) { return error(request(1, "validate", "\"config\":" + c)); };
    CHECK(validate("{}") == "bad_request");
    CHECK(validate(with(config, "\"mouse.sensitivity\":1,", "")) == "bad_request");
    CHECK(validate(with(config, "\"mouse.sensitivity\":1", "\"mouse.sensitivity\":\"1\"")) == "bad_request");
    CHECK(validate(with(config, "\"mouse.sensitivity\":1", "\"typo\":1,\"mouse.sensitivity\":1")) == "bad_request");
    CHECK(validate(with(config, "\"move_forward\":[\"W\"]", "\"move_forward\":[\"W\"],\"typo\":[]")) == "bad_request");
    CHECK(validate(with(config, "\"move_forward\":[\"W\"]", "\"move_forward\":[7]")) == "bad_request");
    CHECK(error(request(1, "rebind", "\"config\":" + config + R"(,"context":"gameplay","action":"interact","slot":0)")) == "bad_request");
    CHECK(r.input.snapshot(r.t).config_revision == 0);
}
TEST(validate_says_where_the_problem_is) {
    Rig r;
    auto draft = with(r.config(), "\"mouse.sensitivity\":1", "\"mouse.sensitivity\":0");
    draft = with(draft, "\"device.cooldown_ms\":250", "\"device.cooldown_ms\":2.5");
    draft = with(draft, "\"interact\":[\"E\"]", "\"interact\":[\"Banana\"]");
    draft = with(draft, "\"reload\":[\"R\"]", "\"reload\":[\"Q\"]");
    const auto a = r.ask(request(1, "validate", "\"config\":" + draft));
    CHECK(ok(a) && !a.find("valid")->boolean);
    bool range = false, whole = false, key = false, conflict = false;
    for (const auto& i : a.find("issues")->items) {
        const auto setting = text(i, "setting");
        range = range || setting == "mouse.sensitivity";
        whole = whole || setting == "device.cooldown_ms";
        key = key || (text(i, "code") == "unknown_name" && text(i, "context") == "gameplay" && text(i, "action") == "interact");
        conflict = conflict || (text(i, "code") == "conflict" && text(i, "key") == "Q" && i.find("actions")->items.size() == 2 &&
                                text(i, "severity") == "warning");
    }
    CHECK(range && whole && key && conflict);
}
TEST(rebind_edits_the_draft_only) {
    Rig r;
    // Sensitivity 0 is an unfinished edit elsewhere: it stays, is reported, and does not block.
    const auto draft = with(r.config(), "\"mouse.sensitivity\":1", "\"mouse.sensitivity\":0");
    const auto edit = [&](const std::string& c, const std::string& rest) { return r.ask(request(1, "rebind", "\"config\":" + c + "," + rest)); };
    const auto a = edit(draft, R"("context":"gameplay","action":"interact","slot":0,"key":"Mouse5")");
    CHECK(ok(a) && a.find("config")->find("settings")->find("mouse.sensitivity")->number == 0);
    CHECK(a.find("config")->find("bindings")->find("gameplay")->find("interact")->items[0].text == "Mouse5");
    CHECK(!a.find("issues")->items.empty());
    CHECK(r.input.config() == default_config());
    // Pause must keep a key: one of the two can go, not both.
    CHECK(ok(edit(draft, R"("context":"gameplay","action":"pause","slot":0,"key":null)")));
    CHECK(text(edit(with(draft, "\"pause\":[\"Esc\",\"P\"]", "\"pause\":[\"Esc\"]"),
                    R"("context":"gameplay","action":"pause","slot":0,"key":null)"), "error") == "invalid");
    // A value that cannot be kept must not be replaced silently.
    CHECK(text(edit(with(draft, "\"device.cooldown_ms\":250", "\"device.cooldown_ms\":2.5"),
                    R"("context":"gameplay","action":"interact","slot":0,"key":"Z")"), "error") == "invalid");
}
TEST(layout_switch_edits_the_draft_only_and_reports_kept_number_pad_keys) {
    Rig r;
    const auto standard = r.config();
    const auto go = [&](const std::string& c, const std::string& to) {
        return r.ask(request(1, "set_layout", "\"config\":" + c + ",\"layout\":" + to));
    };
    const auto keys = [](const Json& j, const char* context, const char* action) {
        return j.find("config")->find("bindings")->find(context)->find(action)->items;
    };
    auto a = go(standard, "\"compact\"");
    CHECK(ok(a) && text(*a.find("config"), "layout") == "compact" && a.find("issues")->items.empty());
    CHECK(keys(a, "helicopter", "pitch_down").at(0).text == "W" && r.input.config() == default_config());
    // Switching back restores the draft exactly.
    a = go(write(*a.find("config")), "\"standard\"");
    CHECK(*a.find("config") == *parse_json(standard));
    // The player's own number pad key survives and is reported, also by validate.
    const auto own = with(standard, "\"roll_left\":[\"A\",\"Kp4\"]", "\"roll_left\":[\"Kp1\",\"Y\"]");
    a = go(own, "\"compact\"");
    CHECK(keys(a, "helicopter", "roll_left").size() == 2 && a.find("issues")->items.size() == 1);
    const auto& issue = a.find("issues")->items[0];
    CHECK(text(issue, "code") == "needs_numpad" && text(issue, "severity") == "warning");
    CHECK(text(issue, "context") == "helicopter" && text(issue, "action") == "roll_left" && text(issue, "key") == "Kp1");
    a = r.ask(request(2, "validate", "\"config\":" + write(*a.find("config"))));
    CHECK(a.find("valid")->boolean && a.find("issues")->items.size() == 1);
    // An unfinished number stays as it is.
    a = go(with(standard, "\"mouse.sensitivity\":1", "\"mouse.sensitivity\":0"), "\"compact\"");
    CHECK(ok(a) && a.find("config")->find("settings")->find("mouse.sensitivity")->number == 0);
    CHECK(text(go(standard, "\"azerty\""), "error") == "bad_request" && text(go(standard, "7"), "error") == "bad_request");
    a = r.ask(request(3, "validate", "\"config\":" + with(standard, "\"standard\"", "\"azerty\"")));
    CHECK(ok(a) && !a.find("valid")->boolean && text(a.find("issues")->items[0], "setting") == "keyboard.layout");
}
TEST(save_does_not_silently_replace_a_broken_file) {
    Rig r;
    const std::string mine = "version = 1\n[mouse]\nsensitivity = lots\n";
    r.write(mine);
    const auto read = r.ask(R"({"api":2,"id":1,"op":"read"})");
    CHECK(text(read, "file") == "invalid" && read.find("saved_config")->is(Json::Type::Null));
    CHECK(text(r.ask(R"({"api":2,"id":2,"op":"save","revision":0})"), "error") == "file_invalid");
    std::ifstream in(r.path);
    CHECK(std::string(std::istreambuf_iterator<char>(in), {}) == mine);
    CHECK(ok(r.ask(R"({"api":2,"id":3,"op":"save","revision":0,"replace_invalid":true})")) && load_config_file(r.path).ok());
}
TEST(capture_reports_exactly_one_result) {
    const auto result = [](auto act) {
        Rig r;
        CHECK(r.ask(start).find("waiting")->boolean && r.last.size() == 1);
        r.poll();
        CHECK(r.last.empty());
        act(r);
        if (r.last.empty()) r.poll();
        CHECK(!r.last.empty() && r.last.back().client == 1);
        const auto a = *parse_json(r.last.back().json);
        CHECK(number(a, "id") == 8 && !a.find("waiting")->boolean && !r.input.snapshot(r.t).capture.waiting);
        r.poll();
        CHECK(r.last.empty());
        return text(a, "result");
    };
    CHECK(result([](Rig& r) { r.input.key(Key::Mouse4, true, r.tick()); }) == "captured");
    CHECK(result([](Rig& r) { r.input.key(Key::Escape, true, r.tick()); }) == "cancelled");
    CHECK(result([](Rig& r) { r.input.controller_button(r.tick()); }) == "controller");
    CHECK(result([](Rig& r) { r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick()); }) == "unfocused");
    CHECK(result([](Rig& r) { r.tick(SettingsService::capture_timeout); }) == "timeout");
    CHECK(result([](Rig& r) { CHECK(ok(r.ask(R"({"api":2,"id":9,"op":"capture_cancel","capture":8})")) && r.last.size() == 2); }) == "cancelled");
    CHECK(result([](Rig& r) { r.ask(request(9, "apply", "\"revision\":0,\"config\":" + r.config())); CHECK(r.last.size() == 2); }) == "superseded");
    CHECK(result([](Rig& r) { r.input.cancel_capture(r.tick()); r.input.start_capture(r.tick()); r.poll(); r.input.cancel_capture(r.tick()); }) == "superseded");
}
TEST(captures_of_two_clients_stay_apart) {
    Rig r;
    r.ask(start, 1);
    CHECK(text(r.ask(start, 2), "error") == "busy");
    CHECK(text(r.ask(R"({"api":2,"id":9,"op":"capture_cancel","capture":8})", 2), "error") == "not_capturing");
    CHECK(text(r.ask(R"({"api":2,"id":8,"op":"read"})", 1), "error") == "bad_request");  // the id is in use
    CHECK(ok(r.ask(R"({"api":2,"id":8,"op":"describe"})", 2)));                          // but only for client 1
    r.input.key(Key::Z, true, r.tick());
    r.service.disconnected(2, r.tick());  // must not lose the result of client 1
    r.poll();
    CHECK(r.last.size() == 1 && r.last[0].client == 1 && text(*parse_json(r.last[0].json), "key") == "Z");
    r.ask(start, 1);
    r.service.disconnected(1, r.tick());
    CHECK(!r.input.snapshot(r.t).capture.waiting);
    r.poll();
    CHECK(r.last.empty());
    r.input.focus_lost(r.tick());
    CHECK(text(r.ask(start, 2), "error") == "unfocused" && r.last.size() == 1);
}

// ---- Regressions from the review of 782dfe5 -------------------------------------

TEST(every_capture_gets_one_result_while_keys_arrive_on_another_thread) {
    Rig r;
    std::atomic<bool> stop = false;
    std::thread player([&] {
        while (!stop) { r.input.key(Key::Z, true, 0ms); r.input.key(Key::Z, false, 0ms); std::this_thread::sleep_for(1us); }
    });
    std::array<int, 3> started{}, ended{};
    const auto count = [&](const std::vector<SettingsMessage>& replies) {
        for (const auto& m : replies) {
            if (m.json.find("\"waiting\":true") != std::string::npos) ++started[m.client];
            if (m.json.find("\"waiting\":false") != std::string::npos) ++ended[m.client];
        }
    };
    for (int i = 0; i < 3000; ++i) {
        const auto client = static_cast<std::uint64_t>(1 + i % 2);
        count(r.service.handle(client, request(i, "capture_start", "\"revision\":0"), 0ms));
    }
    stop = true;
    player.join();
    r.input.cancel_capture(0ms);
    count(r.service.poll(0ms));
    CHECK(started[1] > 0 && started[2] > 0);
    CHECK(started == ended);
}
TEST(key_pressed_after_the_time_limit_is_not_captured) {
    Rig r;
    r.ask(start);
    r.input.key(Key::Z, true, r.tick(SettingsService::capture_timeout));
    r.poll();
    CHECK(text(*parse_json(r.last.at(0).json), "result") == "timeout");
}
TEST(cancel_after_the_key_arrived_does_not_claim_success) {
    Input input;
    const auto first = input.start_capture(1ms);
    input.key(Key::Z, true, 2ms);
    CHECK(!input.cancel_capture(3ms, first));
    const auto second = input.start_capture(4ms);
    CHECK(!input.cancel_capture(5ms, first) && input.snapshot(5ms).capture.waiting);  // not ours any more
    CHECK(input.cancel_capture(6ms, second) && !input.snapshot(6ms).capture.waiting);
}
TEST(hostile_requests_cannot_cause_huge_replies) {
    Rig r;
    std::string keys = "\"E\"";
    while (keys.size() < 50000) keys += ",\"\"";
    CHECK(text(r.ask(request(1, "validate", "\"config\":" + with(r.config(), "\"interact\":[\"E\"]", "\"interact\":[" + keys + "]"))), "error") == "bad_request");
    CHECK(r.last.front().json.size() < 1000);
}
TEST(only_ascii_and_exact_integers_are_accepted) {
    for (const auto* bad : {"\"\xff\"", "\"\xc3\xa9\"", "\"\\u00e9\"", "\"\\ud800\""}) CHECK(!parse_json(bad));
    Rig r;
    for (const auto* id : {"1.00000000000000000001", "1.0", "1e0", "9007199254740993", "-1", "-0"})
        CHECK(text(r.ask(std::string("{\"api\":2,\"op\":\"read\",\"id\":") + id + "}"), "error") == "bad_request");
}

TEST(a_configuration_never_replaces_one_it_has_not_seen) {
    Input input;
    const auto seen = input.snapshot(1ms).config_revision;
    auto a = input.config(), b = a;
    a.mouse.sensitivity = 2;
    b.mouse.sensitivity = 3;
    const auto first = input.replace_config(a, seen, 2ms);
    CHECK(first.revision && *first.revision != seen);
    CHECK(!input.replace_config(b, seen, 3ms).revision && input.config().mouse.sensitivity == 2);
    CHECK(input.replace_config(b, first.revision, 4ms).revision && input.config().mouse.sensitivity == 3);
    b.mouse.sensitivity = -1;
    const auto bad = input.replace_config(b, {}, 5ms);
    CHECK(!bad.revision && has_errors(bad.issues));
}
