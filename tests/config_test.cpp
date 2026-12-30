// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/config.hpp"
#include "test.hpp"
#include <unistd.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <iterator>
#include <set>
using namespace kbm;

namespace {
bool has(const std::vector<Issue>& issues, IssueCode code, Severity severity) {
    return std::any_of(issues.begin(), issues.end(),
                       [&](const Issue& i) { return i.code == code && i.severity == severity; });
}
bool error(std::string_view text, IssueCode code) {
    const auto r = parse_config(text);
    return !r.ok() && has(r.issues, code, Severity::Error) && r.config == default_config();
}
}  // namespace

constexpr std::array layouts{KeyboardLayout::Standard, KeyboardLayout::Compact};

TEST(defaults_are_valid_and_free_of_conflicts) {
    for (const auto layout : layouts) CHECK(validate(default_config(layout)).empty());
}
TEST(aim_preferences_round_trip_without_changing_shared_or_stick_scales) {
    const auto legacy = parse_config("version = 2\n[mouse]\nsensitivity = 1.2\nvertical_scale = 0.9\n"
                                     "ads_sensitivity = 0.5\ninvert_y = true\n[stick_aim]\nsmoothing_ms = 25\n");
    CHECK(legacy.ok() && legacy.issues.empty());
    CHECK(legacy.config.aim.backend == AimBackend::Auto && legacy.config.native_aim == NativeAimSettings{});
    CHECK(legacy.config.native_aim.smoothing_ms == 0 && legacy.config.native_aim.acceleration == 0);
    CHECK(legacy.config.stick_aim.smoothing_ms == 25 && legacy.config.stick_aim.carry_ms == 100);
    for (auto backend : {AimBackend::Auto, AimBackend::Stick, AimBackend::Native}) {
        auto config = legacy.config;
        config.aim.backend = backend;
        config.native_aim = {100, 2};
        const auto text = serialize_config(config);
        CHECK(text.find("\n[aim]\nbackend = " + std::string(aim_backend_id(backend)) + "\n") != std::string::npos);
        const auto parsed = parse_config(text);
        CHECK(parsed.ok() && parsed.issues.empty() && parsed.config == config);
        const auto compact = switch_layout(config, KeyboardLayout::Compact);
        CHECK(compact.aim == config.aim && compact.native_aim == config.native_aim);
    }
}
TEST(aim_preferences_reject_bad_names_and_out_of_range_filters) {
    CHECK(error("version = 2\n[aim]\nbackend = direct\n", IssueCode::Syntax));
    CHECK(error("version = 2\n[aim]\nbackend = 1\n", IssueCode::Syntax));
    for (auto setting : {"acceleration = -0.01", "acceleration = 2.01", "smoothing_ms = -1", "smoothing_ms = 100.1"})
        CHECK(error(std::string("version = 2\n[native_aim]\n") + setting + "\n", IssueCode::OutOfRange));
    auto invalid = default_config();
    invalid.aim.backend = static_cast<AimBackend>(99);
    invalid.native_aim.acceleration = std::numeric_limits<double>::quiet_NaN();
    invalid.native_aim.smoothing_ms = std::numeric_limits<double>::infinity();
    const auto issues = validate(invalid);
    for (auto field : {"aim.backend", "native_aim.acceleration", "native_aim.smoothing_ms"})
        CHECK(std::any_of(issues.begin(), issues.end(), [&](const Issue& i) { return i.setting == field && i.severity == Severity::Error; }));
}
TEST(every_action_has_a_default_in_every_context_it_exists_in) {
    // Vertical flight mode stays without a key until someone has seen how the game handles it.
    for (const auto layout : layouts) {
        const auto c = default_config(layout);
        for (std::size_t x = 0; x < scope_count; ++x)
            for (std::size_t a = 0; a < action_count; ++a) {
                const auto action = static_cast<Action>(a);
                const bool expected = action_available(action, Scope::at(x)) && action != Action::FlightMode && action != Action::Nothing &&
                                      (!is_raw(action) || (action == Action::TapCross && (in(Scope::at(x)) & ctx::Air))) &&
                                      !(action == Action::Aim && (in(Scope::at(x)) & ctx::Drive));  // a drawn weapon aims by itself
                CHECK(expected == !c.bindings[x][a].empty());
            }
    }
}
TEST(compact_defaults_never_use_the_number_pad_and_differ_only_where_standard_does) {
    const auto standard = default_config(), compact = default_config(KeyboardLayout::Compact);
    const auto numpad = [](const std::vector<Binding>& keys) { return std::any_of(keys.begin(), keys.end(), [](const Binding& b) { return is_numpad(b.key); }); };
    int differ = 0;
    for (std::size_t x = 0; x < scope_count; ++x)
        for (std::size_t a = 0; a < action_count; ++a) {
            CHECK(!numpad(compact.bindings[x][a]));
            const bool same = standard.bindings[x][a] == compact.bindings[x][a];
            CHECK(same == !numpad(standard.bindings[x][a]));
            differ += !same;
        }
    CHECK(differ == 18);  // car 2, motorcycle 2, bicycle 2, helicopter 6, plane 6
    CHECK(is_numpad(Key::Kp0) && is_numpad(Key::KpEnter) && !is_numpad(Key::Enter) && !is_numpad(Key::Num0));
}
TEST(defaults_follow_the_approved_audit) {
    using C = Context;
    using A = Action;
    for (const auto layout : layouts) {
        const auto c = default_config(layout);
        const auto is = [&](C x, A a, std::vector<Binding> keys) { return c.keys(x, a) == keys; };
        for (const auto x : {C::Gameplay, C::Vehicle, C::Motorcycle, C::Boat, C::Helicopter, C::Plane})
            CHECK(is(x, A::Phone, {Key::N}) && is(x, A::Pause, {Key::Escape, Key::P}));
        for (const auto x : {C::Vehicle, C::Motorcycle, C::Boat}) CHECK(is(x, A::Horn, {Key::G}));
        CHECK(is(C::Gameplay, A::Melee, {Key::Mouse4}));
        CHECK(is(C::Map, A::SetWaypoint, {{Key::MouseLeft, Trigger::Click}}) && is(C::Map, A::Select, {Key::Enter, Key::Space}));
        CHECK(is(C::Map, A::Map, {Key::M}));
        for (const auto x : {C::Menu, C::Map})
            CHECK(is(x, A::BackMenu, {Key::Escape, Key::MouseRight, Key::Backspace, Key::LCtrl}));
        CHECK(is(C::Menu, A::Select, {Key::MouseLeft, Key::Enter, Key::Space}));
        CHECK(is(C::Minigame, A::MinigameExit, {Key::LCtrl, Key::Backspace}));
    }
}
TEST(switching_layout_changes_defaults_and_keeps_what_the_player_changed) {
    CHECK(switch_layout(default_config(), KeyboardLayout::Compact) == default_config(KeyboardLayout::Compact));
    CHECK(switch_layout(default_config(KeyboardLayout::Compact), KeyboardLayout::Standard) == default_config());
    auto c = default_config();
    c.mouse.sensitivity = 2;
    c.edit(Context::Gameplay, Action::Jump) = {Key::J};
    c.edit(Context::Helicopter, Action::PitchUp).clear();
    c.edit(Context::Helicopter, Action::RollLeft) = {Key::Kp1, Key::Y};
    c.edit(Context::Helicopter, Action::RollRight) = {Key::Kp3};
    const auto to = switch_layout(c, KeyboardLayout::Compact);
    CHECK(to.layout == KeyboardLayout::Compact && to.mouse == c.mouse);
    CHECK(to.keys(Context::Gameplay, Action::Jump) == std::vector<Binding>{Key::J});
    CHECK(to.keys(Context::Helicopter, Action::PitchUp).empty());
    CHECK(to.keys(Context::Helicopter, Action::PitchDown) == std::vector<Binding>{Key::W});
    // Kept, but reported: once with another key behind it, once as the only key.
    std::vector<Action> reported;
    for (const auto& i : validate(to)) {
        CHECK(i.code == IssueCode::NeedsNumpad && i.severity == Severity::Warning && i.context == Context::Helicopter);
        reported.push_back(*i.action);
    }
    CHECK(reported == (std::vector{Action::RollLeft, Action::RollRight}));
    CHECK(!has(validate(c), IssueCode::NeedsNumpad, Severity::Warning));  // no complaint with a number pad
}
TEST(an_action_added_later_does_not_take_a_key_the_file_already_uses) {
    // Files from before M had an action of its own in the map use it to go back.
    const auto old = parse_config("version = 1\n[bindings.map]\nback = Esc, M\n");
    CHECK(old.ok() && old.issues.size() == 1 && old.issues[0].code == IssueCode::Version && old.config.keys(Context::Map, Action::Map).empty());
    CHECK(parse_config("version = 1\n[bindings.map]\nback = Esc\n").config.keys(Context::Map, Action::Map) == std::vector<Binding>{Key::M});
    // Written on purpose, it stays, with a warning.
    CHECK(has(parse_config("version = 1\n[bindings.map]\nback = Esc, M\nmap = M\n").issues, IssueCode::Conflict, Severity::Warning));
}
TEST(number_pad_warning_says_whether_another_key_works) {
    auto c = default_config(KeyboardLayout::Compact);
    const auto message = [&](std::vector<Binding> keys) {
        c.edit(Context::Helicopter, Action::RollLeft) = std::move(keys);
        const auto issues = validate(c);
        CHECK(issues.size() == 1 && issues[0].code == IssueCode::NeedsNumpad);
        return issues[0].message;
    };
    CHECK(message({Key::Kp1, Key::Kp2}).find("no key outside it") != std::string::npos);
    CHECK(message({Key::Kp1, Key::Y}).find("before the other keys") != std::string::npos);
}
TEST(layout_in_the_file_decides_the_missing_keys) {
    const auto pitch = [](std::string_view text) { return parse_config(text).config.keys(Context::Helicopter, Action::PitchUp); };
    CHECK(pitch("version = 1\n") == std::vector<Binding>{Key::S, Key::Kp5});
    CHECK(pitch("version = 1\n[keyboard]\nlayout = compact\n") == std::vector<Binding>{Key::S});
    // Also when the layout comes last. A key that was removed stays removed.
    const auto r = parse_config("version = 1\n[bindings.aircraft]\npitch_up = none\n[keyboard]\nlayout = compact\n");
    CHECK(r.ok() && r.config.keys(Context::Helicopter, Action::PitchUp).empty());
    CHECK(r.config.keys(Context::Helicopter, Action::PitchDown) == std::vector<Binding>{Key::W});
    CHECK(error("version = 1\n[keyboard]\nlayout = huge\n", IssueCode::Syntax));
    CHECK(error("version = 1\n[keyboard]\nlayout = compact\nlayout = standard\n", IssueCode::Duplicate));
    const auto compact = default_config(KeyboardLayout::Compact);
    CHECK(parse_config(serialize_config(compact)).config == compact);
}
TEST(names_are_unique_and_round_trip) {
    std::set<std::string_view> names;
    for (std::size_t i = 0; i < key_count; ++i) {
        const auto k = static_cast<Key>(i);
        CHECK(names.insert(key_name(k)).second && parse_key(key_name(k)) == k);
    }
    names.clear();
    for (std::size_t i = 0; i < action_count; ++i) {
        const auto a = static_cast<Action>(i);
        CHECK(names.insert(action_id(a)).second && parse_action(action_id(a)) == a);
    }
    CHECK(parse_key("Shift") == Key::LShift && !parse_key("") && !parse_key("w"));
}
TEST(config_round_trips_through_text) {
    auto c = default_config();
    c.mouse.sensitivity = 0.1 + 0.2;  // needs all 17 digits
    c.mouse.invert_y = true;
    c.device.cooldown_ms = 0;
    c.edit(Context::Gameplay, Action::Jump) = {Key::Mouse5, Key::WheelUp, Key::Slash};
    c.edit(Context::Gameplay, Action::PreviousWeapon).clear();
    const auto r = parse_config(serialize_config(c));
    CHECK(r.ok() && r.issues.empty() && r.config == c);
}
TEST(partial_config_keeps_defaults) {
    const auto r = parse_config("version = 1\r\n# comment\n[mouse]\nsensitivity=2.5\n[bindings.gameplay]\n"
                                "jump = Space , Mouse5\nphone = none\n");
    CHECK(r.ok() && r.config.mouse.sensitivity == 2.5 && r.config.mouse.ads_sensitivity == 1);
    CHECK(r.config.keys(Context::Gameplay, Action::Jump) == std::vector<Binding>{Key::Space, Key::Mouse5});
    CHECK(r.config.keys(Context::Gameplay, Action::Phone).empty());
    CHECK(r.config.keys(Context::Gameplay, Action::Reload) == std::vector<Binding>{Key::R});
}
TEST(version_is_required_and_checked) {
    CHECK(error("", IssueCode::Version));
    CHECK(error("[mouse]\nsensitivity = 1\n", IssueCode::Version));
    CHECK(error("version = 3\n", IssueCode::Version));
    CHECK(error("version = one\n", IssueCode::Version));
}
TEST(malformed_values_are_errors_with_line_numbers) {
    const auto r = parse_config("version = 1\n[mouse]\nsensitivity = fast\n");
    CHECK(!r.ok() && r.issues.size() == 1 && r.issues[0].line == 3 && r.issues[0].code == IssueCode::Syntax);
    CHECK(error("version = 1\n[mouse]\ninvert_y = yes\n", IssueCode::Syntax));
    CHECK(error("version = 1\n[mouse]\nsensitivity = 1.5x\n", IssueCode::Syntax));
    CHECK(error("version = 1\n[device]\ncooldown_ms = 1.5\n", IssueCode::Syntax));
    CHECK(error("version = 1\n[mouse\n", IssueCode::Syntax));
    CHECK(error("version = 1\n[mouse]\nnonsense\n", IssueCode::Syntax));
    CHECK(error("version = 1\n[bindings.gameplay]\njump = Spacebar\n", IssueCode::UnknownName));
    CHECK(error("version = 1\n[bindings.gameplay]\njump = \n", IssueCode::UnknownName));
    CHECK(error("version = 1\n[bindings.gameplay]\njump = J\njump = K\n", IssueCode::Duplicate));
}
TEST(out_of_range_values_are_errors) {
    CHECK(error("version = 1\n[mouse]\nsensitivity = 0\n", IssueCode::OutOfRange));
    CHECK(error("version = 1\n[device]\nstick_release = 0.5\n", IssueCode::OutOfRange));
    auto c = default_config();
    c.mouse.degrees_per_count = std::numeric_limits<double>::quiet_NaN();
    CHECK(has(validate(c), IssueCode::OutOfRange, Severity::Error));
}
TEST(unknown_names_from_newer_builds_are_warnings) {
    const auto r = parse_config("version = 2\n[mouse]\nturbo = 1\n[future]\nx = 1\n[bindings.gameplay]\nfly = J\n");
    CHECK(r.ok() && r.issues.size() == 3 && has(r.issues, IssueCode::UnknownName, Severity::Warning));
}
TEST(conflicts_are_reported_per_context) {
    auto c = default_config();
    c.edit(Context::Gameplay, Action::Interact) = {Key::R};
    const auto conflicts = find_conflicts(c);
    CHECK(conflicts.size() == 1 && conflicts[0].context == Context::Gameplay && conflicts[0].key == Key::R);
    CHECK(conflicts[0].actions == std::vector{Action::Interact, Action::Reload});
    const auto issues = validate(c);
    CHECK(!has_errors(issues) && has(issues, IssueCode::Conflict, Severity::Warning));
}
TEST(invalid_bindings_are_errors) {
    auto c = default_config();
    c.edit(Context::Menu, Action::Fire) = {Key::X_};
    CHECK(has(validate(c), IssueCode::NotAvailable, Severity::Error));
    c = default_config();
    c.edit(Context::Gameplay, Action::Jump) = {Key::J, Key::J};
    CHECK(has(validate(c), IssueCode::Duplicate, Severity::Error));
    c = default_config();
    c.edit(Context::Gameplay, Action::Jump) = {Key::I, Key::J, Key::K, Key::L, Key::O};
    CHECK(has(validate(c), IssueCode::TooManyKeys, Severity::Error));
    c = default_config();
    c.edit(Context::Gameplay, Action::Jump) = {Key::Count};
    CHECK(has(validate(c), IssueCode::UnknownName, Severity::Error));
    c = default_config();
    c.edit(Context::Menu, Action::BackMenu).clear();
    CHECK(has(validate(c), IssueCode::EssentialUnbound, Severity::Error));
    c = default_config();
    c.edit(Context::Gameplay, Action::MoveForward) = {Key::WheelUp};
    CHECK(has(validate(c), IssueCode::WheelCannotHold, Severity::Warning));
}
TEST(config_files_save_atomically_and_reload) {
    // A private directory name, so parallel test processes cannot collide.
    std::string pattern = (std::filesystem::temp_directory_path() / "kbm-config-test-").string();
    std::filesystem::path dir;
    for (int i = 0; dir.empty(); ++i)
        if (std::filesystem::create_directory(pattern + std::to_string(i))) dir = pattern + std::to_string(i);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code e; std::filesystem::remove_all(p, e); } } cleanup{dir};

    const auto path = (dir / "kbm.cfg").string();
    CHECK(has(load_config_file(path).issues, IssueCode::Io, Severity::Error));
    auto c = default_config();
    c.mouse.sensitivity = 3;
    CHECK(save_config_file(c, path).empty() && load_config_file(path).config == c);
    auto bad = c;
    bad.mouse.sensitivity = -1;
    CHECK(has_errors(save_config_file(bad, path)) && load_config_file(path).config == c);
    CHECK(has(save_config_file(c, (dir / "missing" / "kbm.cfg").string()), IssueCode::Io, Severity::Error));
    CHECK(std::distance(std::filesystem::directory_iterator(dir), {}) == 1);  // no leftovers
}
TEST(saving_leaves_the_temporary_files_of_others_alone) {
    const auto dir = std::filesystem::temp_directory_path() / ("kbm-config-tmp-" + std::to_string(std::random_device{}()));
    std::filesystem::create_directory(dir);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code e; std::filesystem::remove_all(p, e); } } cleanup{dir};
    const auto path = (dir / "kbm.cfg").string();
    std::ofstream(path + ".tmp") << "someone else's";
    CHECK(save_config_file(default_config(), path).empty() && load_config_file(path).ok());
    std::ifstream other(path + ".tmp");
    CHECK(std::string(std::istreambuf_iterator<char>(other), {}) == "someone else's");
}
TEST(a_huge_file_is_refused_instead_of_read) {
    const auto dir = std::filesystem::temp_directory_path() / ("kbm-config-big-" + std::to_string(std::random_device{}()));
    std::filesystem::create_directory(dir);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code e; std::filesystem::remove_all(p, e); } } cleanup{dir};
    const auto path = (dir / "kbm.cfg").string();
    std::ofstream(path) << "version = 1\n" << std::string(max_config_file, '#') << "\n";
    CHECK(has(load_config_file(path).issues, IssueCode::Io, Severity::Error));
}
TEST(default_config_fixture_is_current) {
    std::ifstream in(std::string(KBM_SOURCE_DIR) + "/fixtures/default.cfg", std::ios::binary);
    const std::string text(std::istreambuf_iterator<char>(in), {});
    CHECK(text == serialize_config(default_config(), true));  // kbm_probe --print-default-config
    std::ifstream compact(std::string(KBM_SOURCE_DIR) + "/fixtures/compact.cfg", std::ios::binary);
    CHECK(std::string(std::istreambuf_iterator<char>(compact), {}) == serialize_config(default_config(KeyboardLayout::Compact), true));
}

TEST(version_1_files_convert_without_losing_what_the_player_chose) {
    for (const auto layout : layouts) {
        const auto name = std::string(KBM_SOURCE_DIR) + "/fixtures/version1-" + std::string(layout_id(layout)) + ".cfg";
        std::ifstream in(name, std::ios::binary);
        std::string text(std::istreambuf_iterator<char>(in), {});
        const auto plain = parse_config(text);
        CHECK(plain.ok() && plain.config == default_config(layout));  // nothing counts as the player's
        // The player used B for jumping and unbound the phone. Ping arrived later and steps back.
        const auto put = [&](const std::string& from, const std::string& to) {
            const auto at = text.find(from, text.find("[bindings.gameplay]"));
            CHECK(at != std::string::npos);
            text.replace(at, from.size(), to);
        };
        put("jump = Space", "jump = B");
        put("phone = N", "phone = none");
        const auto mine = parse_config(text);
        CHECK(mine.ok() && find_conflicts(mine.config).empty());
        CHECK(mine.config.keys(Context::Gameplay, Action::Jump) == std::vector<Binding>{Key::B});
        CHECK(mine.config.keys(Context::Gameplay, Action::Phone).empty() && mine.config.keys(Context::Gameplay, Action::Ping).empty());
        CHECK(mine.config.own[index(Context::Gameplay)].count() == 3);
        CHECK(parse_config(serialize_config(mine.config)).config == mine.config);
    }
}
TEST(version_1_aircraft_keys_reach_helicopter_and_plane) {
    const auto r = parse_config("version = 1\n[bindings.aircraft]\nyaw_left = Z\n");
    for (const auto c : {Context::Helicopter, Context::Plane}) CHECK(r.config.keys(c, Action::YawLeft) == std::vector<Binding>{Key::Z});
}
TEST(saving_over_a_version_1_file_keeps_it) {
    const auto dir = std::filesystem::temp_directory_path() / ("kbm-config-v1-" + std::to_string(std::random_device{}()));
    std::filesystem::create_directory(dir);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code e; std::filesystem::remove_all(p, e); } } cleanup{dir};
    const auto path = (dir / "kbm.cfg").string();
    std::ofstream(path) << "# mine\nversion = 1\n";
    CHECK(save_config_file(default_config(), path).empty() && save_config_file(default_config(), path).empty());
    std::ifstream old(path + ".v1");
    CHECK(std::string(std::istreambuf_iterator<char>(old), {}) == "# mine\nversion = 1\n");
    CHECK(parse_config("version = 2\n").issues.empty() && load_config_file(path).issues.empty());
}
TEST(the_file_holds_only_what_the_player_set) {
    auto c = default_config();
    CHECK(serialize_config(c).find("[bindings") == std::string::npos);
    // The same as the default, yet set on purpose: the other layout must not change it.
    c.edit(Context::Helicopter, Action::PitchUp) = {Key::Kp5};
    const auto back = parse_config(serialize_config(c));
    CHECK(back.ok() && back.config == c);
    CHECK(switch_layout(c, KeyboardLayout::Compact).keys(Context::Helicopter, Action::PitchUp) == std::vector<Binding>{Key::Kp5});
    CHECK(reset_bindings(c, Context::Helicopter, Action::PitchUp) == default_config());
    CHECK(reset_bindings(c, Context::Plane) == c && reset_bindings(c, Context::Helicopter) == default_config());
}
TEST(bindings_round_trip_through_text) {
    for (std::size_t t = 0; t < trigger_count; ++t)
        for (const auto with : {Key::Count, Key::LCtrl}) {
            const Binding b{Key::E, static_cast<Trigger>(t), with};
            CHECK(parse_binding(binding_text(b)) == b);
        }
    CHECK(binding_text({Key::E, Trigger::Hold, Key::LCtrl}) == "LCtrl+E:hold");
    for (const auto* bad : {"", "E:", ":hold", "E:long", "+E", "LCtrl+", "A+B+C", "E:hold:hold", "E "}) CHECK(!parse_binding(bad));
    const auto r = parse_config("version = 2\n[bindings.radio]\nnothing = Tab, LCtrl+R\nradio_power = X:toggle\n");
    CHECK(r.ok() && r.issues.empty() && r.config.keys(Layer::Radio, Action::Nothing).size() == 2);
}
TEST(triggers_that_cannot_work_are_errors) {
    const auto bad = [](Scope s, Action a, Binding b) {
        auto c = default_config();
        c.edit(s, a) = {b};
        return has(validate(c), IssueCode::BadTrigger, Severity::Error);
    };
    using T = Trigger;
    CHECK(bad(Context::Gameplay, Action::Jump, {Key::WheelUp, T::Hold}) && bad(Context::Gameplay, Action::Jump, {Key::WheelUp, T::Short}));
    CHECK(!bad(Context::Gameplay, Action::Jump, {Key::WheelUp, T::Toggle}));
    CHECK(bad(Context::Gameplay, Action::Jump, {Key::MouseLeft, T::Click}) && bad(Context::Map, Action::SetWaypoint, {Key::J, T::Click}));
    CHECK(bad(Context::Gameplay, Action::Jump, {Key::J, T::Press, Key::J}) && bad(Context::Gameplay, Action::Jump, {Key::J, T::Press, Key::WheelUp}));
}
TEST(only_real_clashes_are_conflicts) {
    const auto clash = [](Binding a, Binding b) {
        auto c = default_config();
        c.edit(Context::Gameplay, Action::Jump) = {a};
        c.edit(Context::Gameplay, Action::Reload) = {b};
        return !find_conflicts(c).empty();
    };
    using T = Trigger;
    CHECK(clash(Key::J, Key::J) && clash({Key::J, T::Hold}, Key::J) && !clash({Key::J, T::Hold}, {Key::J, T::Short}));
    CHECK(!clash({Key::J, T::Press, Key::LAlt}, Key::J) && clash({Key::J, T::Press, Key::LAlt}, {Key::J, T::Press, Key::LAlt}));
}
TEST(removing_the_key_that_opens_a_layer_is_reported) {
    auto c = default_config();
    c.edit(Context::Vehicle, Action::RadioMenu).clear();
    const auto issues = validate(c);
    CHECK(!has_errors(issues) && issues.size() == 1 && issues[0].code == IssueCode::LayerUnreachable && issues[0].context == Context::Vehicle);
}
TEST(a_version_1_file_is_kept_however_it_is_spaced) {
    const auto path = (std::filesystem::temp_directory_path() / ("kbm-spacing-" + std::to_string(::getpid()) + ".cfg")).string();
    for (const std::string line : {"version = 1", "version=1", "version =1", "version= 1", "  version\t=\t1  ", "# first\n\nversion=1"}) {
        const auto text = line + "\n[bindings.aircraft]\nroll_left = Kp7\n";
        std::ofstream(path) << text;
        const auto old = load_config_file(path);
        CHECK(old.ok() && old.version == 1);
        CHECK(!has_errors(save_config_file(old.config, path)));
        std::ifstream copy(path + ".v1");
        CHECK(copy && std::string(std::istreambuf_iterator<char>(copy), {}) == text);
        CHECK(load_config_file(path).version == config_version);
        std::filesystem::remove(path + ".v1");
    }
    std::filesystem::remove(path);
}
TEST(regression_each_different_version_1_file_keeps_its_own_copy) {
    const auto dir = std::filesystem::temp_directory_path() / ("kbm-copies-" + std::to_string(::getpid()));
    std::filesystem::create_directory(dir);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code e; std::filesystem::remove_all(p, e); } } cleanup{dir};
    const auto path = (dir / "kbm.cfg").string();
    const auto read = [](const std::string& file) { std::ifstream in(file, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); };
    const auto old = [](const char* key) { return std::string("version = 1\n[bindings.gameplay]\njump = ") + key + "\n"; };
    const auto migrate = [&](const std::string& text) {
        std::ofstream(path, std::ios::binary) << text;
        return save_config_file(load_config_file(path).config, path);
    };
    CHECK(!has_errors(migrate(old("B"))) && !has_errors(migrate(old("J"))) && !has_errors(migrate(old("K"))));
    CHECK(read(path + ".v1") == old("B") && read(path + ".v1.2") == old("J") && read(path + ".v1.3") == old("K"));
    CHECK(load_config_file(path).config.keys(Context::Gameplay, Action::Jump) == std::vector<Binding>{Key::K});
    // The same file again needs no second copy.
    CHECK(!has_errors(migrate(old("J"))) && !std::filesystem::exists(path + ".v1.4"));
    // Names taken by something that is not a file are left alone.
    std::filesystem::create_directory(path + ".v1.4");
    std::filesystem::create_symlink(dir / "nowhere", path + ".v1.5");
    CHECK(!has_errors(migrate(old("L"))) && read(path + ".v1.6") == old("L") && std::filesystem::is_symlink(path + ".v1.5"));
    CHECK(!std::filesystem::exists(dir / "nowhere"));
}
TEST(regression_a_version_1_file_stays_if_no_copy_can_be_made) {
    const auto dir = std::filesystem::temp_directory_path() / ("kbm-nocopy-" + std::to_string(::getpid()));
    std::filesystem::create_directory(dir);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code e; std::filesystem::remove_all(p, e); } } cleanup{dir};
    // The name of the copy is too long for the file system, the name of the file is not.
    const auto path = (dir / std::string(253, 'k')).string();
    std::ofstream(path) << "version = 1\n";
    CHECK(has_errors(save_config_file(default_config(), path)));
    CHECK(load_config_file(path).version == 1);
}
TEST(regression_a_link_to_the_settings_file_is_no_copy_of_it) {
    const auto dir = std::filesystem::temp_directory_path() / ("kbm-link-" + std::to_string(::getpid()));
    std::filesystem::create_directory(dir);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code e; std::filesystem::remove_all(p, e); } } cleanup{dir};
    const auto path = (dir / "kbm.cfg").string();
    const std::string text = "version = 1\n[bindings.gameplay]\njump = B\n";
    std::ofstream(path, std::ios::binary) << text;
    std::filesystem::create_symlink("kbm.cfg", path + ".v1");
    CHECK(!has_errors(save_config_file(load_config_file(path).config, path)));
    std::ifstream copy(path + ".v1.2", std::ios::binary);
    CHECK(std::string(std::istreambuf_iterator<char>(copy), {}) == text && load_config_file(path).version == config_version);
}
TEST(each_vehicle_marks_new_files_and_only_unmarked_keys_spread_to_other_vehicles_and_parachute) {
    const std::string edits = "[bindings.vehicle]\nfire = F8\nlook_behind = none\n[bindings.bicycle]\nfire = F9\n"
                              "[bindings.gameplay]\nphone = J\nlook_behind = K\n";
    for (const auto* mark : {"", "each_vehicle = false\n", "each_vehicle = true\n"}) {
        const auto result = parse_config(std::string("version = 2\n[keyboard]\n") + mark + edits);
        CHECK(result.ok() && result.issues.empty());
        const auto& c = result.config;
        const bool spreads = std::string_view(mark) != "each_vehicle = true\n";
        const auto usual = default_config();
        for (auto context : {Context::Motorcycle, Context::Bicycle, Context::Boat, Context::Plane, Context::Helicopter}) {
            CHECK(c.keys(context, Action::Fire) == std::vector<Binding>{context == Context::Bicycle ? Key::F9 : spreads ? Key::F8 : Key::MouseLeft});
            CHECK(c.keys(context, Action::LookBehind) == (spreads ? std::vector<Binding>{} : usual.keys(context, Action::LookBehind)));
            CHECK(c.own[index(context)][index(Action::LookBehind)] == spreads);
        }
        CHECK(c.keys(Context::Parachute, Action::Phone) == std::vector<Binding>{spreads ? Key::J : Key::N});
        CHECK(c.keys(Context::Parachute, Action::LookBehind) == (spreads ? std::vector<Binding>{Key::K} : usual.keys(Context::Parachute, Action::LookBehind)));
        const auto text = serialize_config(c);
        CHECK(text.find("\neach_vehicle = true\n") != std::string::npos);
        CHECK(parse_config(text).config == c);
    }
    CHECK(error("version = 2\n[keyboard]\neach_vehicle = sometimes\n", IssueCode::Syntax));
}

TEST(carry_over_skips_different_defaults_collisions_and_modifiers_that_drive_another_control) {
    const auto old = parse_config("version = 2\n[bindings.vehicle]\nfire = LShift+J\nphone = G\nradio_menu = F8\n"
                                  "[bindings.gameplay]\nphone = Q\n");
    CHECK(old.ok());
    const auto& c = old.config;
    for (auto air : {Context::Plane, Context::Helicopter}) {
        CHECK(c.keys(air, Action::RadioMenu) == std::vector<Binding>{Key::R, Key::Left});
        CHECK(c.keys(air, Action::Fire) == std::vector<Binding>{Key::MouseLeft});  // Shift already throttles up
        CHECK(c.keys(air, Action::Phone) == std::vector<Binding>{Key::N});  // G lowers the gear
    }
    CHECK(c.keys(Context::Boat, Action::Fire) == std::vector<Binding>{{Key::J, Trigger::Press, Key::LShift}});
    CHECK(c.keys(Context::Motorcycle, Action::RadioMenu) == std::vector<Binding>{Key::F8});
    CHECK(c.keys(Context::Parachute, Action::Phone) == std::vector<Binding>{Key::N});  // Q turns left
    CHECK(c.keys(Context::Bicycle, Action::Phone) == std::vector<Binding>{Key::N});  // G rings the bell
}

TEST(leave_chosen_vehicle_keys_alone_removes_only_the_new_defaults_that_would_take_them) {
    for (auto layout : layouts) {
        const auto old = parse_config("version = 2\n[keyboard]\nlayout = " + std::string(layout_id(layout)) +
            "\n[bindings.plane]\nfire = W\nlook_behind = R\n[bindings.helicopter]\nphone = LShift+K\n"
            "[bindings.bicycle]\nfire = G\n[bindings.motorcycle]\nphone = Backspace\n[bindings.parachute]\nchute_deploy = LMB\n");
        CHECK(old.ok() && find_conflicts(old.config).empty());
        const auto& c = old.config;
        CHECK(c.keys(Context::Plane, Action::Fire) == std::vector<Binding>{Key::W});
        CHECK(c.keys(Context::Plane, Action::PitchDown) == (layout == KeyboardLayout::Standard ? std::vector<Binding>{Key::Kp8} : std::vector<Binding>{}));
        CHECK(c.keys(Context::Plane, Action::RadioMenu) == std::vector<Binding>{Key::Left});
        CHECK(c.keys(Context::Helicopter, Action::ThrottleUp).empty());
        CHECK(c.keys(Context::Bicycle, Action::BicycleBell).empty());
        CHECK(c.keys(Context::Motorcycle, Action::ClosePhone).empty());
        CHECK(c.keys(Context::Parachute, Action::Fire).empty());
        CHECK(parse_config(serialize_config(c)).config == c);
    }
}

TEST(eating_on_a_tap_of_q_never_takes_a_key_from_an_older_profile) {
    const auto profile = [](const std::string& keys) { return parse_config("version = 2\n[bindings.vehicle]\n" + keys); };
    const std::vector<Binding> tap{{Key::Q, Trigger::Short}};
    for (const auto* taken : {"horn = Q\n", "horn = Q:short\n", "radio_menu = Q\n", "horn = Q+G\n", "horn = LAlt+Q:hold\n"}) {
        const auto older = profile(taken);
        CHECK(older.config.keys(Context::Vehicle, Action::Consume).empty());
        // The horn already met the radio on Q. That assignment carries to bike and boat.
        if (std::string(taken) == "horn = Q\n") {
            CHECK(older.issues.size() == 3);
            for (const auto context : {Context::Vehicle, Context::Motorcycle, Context::Boat})
                CHECK(std::any_of(older.issues.begin(), older.issues.end(), [&](const auto& issue) {
                    return issue.context == context && issue.code == IssueCode::Conflict && issue.key == Key::Q;
                }));
        } else CHECK(older.issues.empty());
        for (const auto& issue : older.issues) CHECK(issue.message.find("consume") == std::string::npos);
        CHECK(parse_config(serialize_config(older.config)).config == older.config);
    }
    // A hold leaves the tap free, and everyone else gets it too.
    for (const auto* free : {"radio_menu = Q:hold\n", "horn = J\n"})
        CHECK(profile(free).issues.empty() && profile(free).config.keys(Context::Vehicle, Action::Consume) == tap);
}
TEST(closing_the_phone_never_takes_a_key_from_an_older_profile) {
    for (const std::string layout : {"standard", "compact"}) {
        const auto profile = [&](const std::string& keys) { return parse_config("version = 2\n[keyboard]\nlayout = " + layout + "\n[bindings.vehicle]\n" + keys); };
        const auto older = profile("horn = LCtrl\n");
        CHECK(older.issues.empty() && older.config.keys(Context::Vehicle, Action::ClosePhone).empty());
        const auto saved = parse_config(serialize_config(older.config));
        CHECK(saved.config == older.config && saved.issues.empty());
        const auto other = switch_layout(older.config, layout == "compact" ? KeyboardLayout::Standard : KeyboardLayout::Compact);
        CHECK(other.keys(Context::Vehicle, Action::ClosePhone).empty());
        CHECK(profile("horn = LCtrl+G\n").config.keys(Context::Vehicle, Action::ClosePhone).empty());
        // Everyone else gets the new key.
        const auto plain = profile("horn = J\n");
        CHECK(plain.config.keys(Context::Vehicle, Action::ClosePhone) == std::vector<Binding>{Key::LCtrl});
        CHECK(!plain.config.own[index(Context::Vehicle)][index(Action::ClosePhone)]);
        // Both on purpose stays, also after saving.
        CHECK(profile("horn = LCtrl\nclose_phone = LCtrl\n").config.keys(Context::Vehicle, Action::ClosePhone) == std::vector<Binding>{Key::LCtrl});
        auto chosen = plain.config;
        chosen.edit(Context::Vehicle, Action::Horn) = {Key::LCtrl};
        CHECK(parse_config(serialize_config(chosen)).config.bindings == chosen.bindings);
    }
}
