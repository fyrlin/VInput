// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/input.hpp"
#include "test.hpp"
using namespace kbm;
using namespace std::chrono_literals;

namespace {
UiPrompt only(const UiState& ui) {
    CHECK(ui.prompts.size() == 1);
    return ui.prompts[0];
}
}  // namespace

TEST(hold_prompt_reports_progress_and_completes_once) {
    Input input;
    input.key(Key::W, true, 0us);
    CHECK(input.show_prompt(Action::Interact, 400ms, true, 0us));
    auto p = only(input.ui_state(10ms));
    CHECK(p.visible && p.state == PromptState::Idle && p.progress == 0 && p.path == std::vector<PromptStep>{{Key::E}});
    input.key(Key::E, true, 100ms);
    p = only(input.ui_state(200ms));
    CHECK(p.state == PromptState::Holding);
    CHECK_NEAR(p.progress, 0.25);
    p = only(input.ui_state(600ms));
    CHECK(p.state == PromptState::Completed && p.progress == 1 && p.completions == 1);
    CHECK(only(input.ui_state(5s)).completions == 1);
    input.key(Key::E, false, 6s);
    p = only(input.ui_state(6s));
    CHECK(p.state == PromptState::Idle && p.progress == 0 && p.completions == 1);
}
TEST(hold_completes_between_frames_but_not_when_released_early) {
    Input input;
    input.show_prompt(Action::Interact, 100ms, true, 0us);
    input.key(Key::E, true, 0us);
    input.key(Key::E, false, 99ms);
    CHECK(input.snapshot(200ms).completions[index(Action::Interact)] == 0);
    input.key(Key::E, true, 300ms);
    input.key(Key::E, false, 401ms);  // no snapshot was taken while it was held
    CHECK(input.snapshot(500ms).completions[index(Action::Interact)] == 1);
}
TEST(key_held_before_the_prompt_does_not_count) {
    Input input;
    input.key(Key::E, true, 0us);
    input.show_prompt(Action::Interact, 100ms, true, 10ms);
    CHECK(only(input.ui_state(1s)).state == PromptState::Idle);
}
TEST(tap_prompt_completes_on_press) {
    Input input;
    input.show_prompt(Action::Interact, 0us, true, 0us);
    input.key(Key::E, true, 1ms);
    input.key(Key::E, false, 2ms);
    CHECK(only(input.ui_state(3ms)).completions == 1);
}
TEST(disabled_prompt_ignores_presses) {
    Input input;
    input.show_prompt(Action::Interact, 0us, false, 0us);
    input.key(Key::E, true, 1ms);
    const auto p = only(input.ui_state(2ms));
    CHECK(p.state == PromptState::Disabled && p.completions == 0 && p.visible);
}
TEST(prompts_hide_for_the_controller_and_clear_with_the_context) {
    Input input;
    CHECK(!input.show_prompt(Action::Select, 0us, true, 0us));  // not a gameplay action
    input.show_prompt(Action::Interact, 0us, true, 0us);
    CHECK(!only(input.ui_state(1ms)).visible);
    input.key(Key::W, true, 2ms);
    CHECK(only(input.ui_state(3ms)).visible);
    input.controller_button(4ms);
    CHECK(!only(input.ui_state(5ms)).visible);
    input.set_context(Context::Menu, 6ms);
    CHECK(input.ui_state(7ms).prompts.empty());
}
TEST(controller_handoff_cancels_a_hold) {
    Input input;
    input.show_prompt(Action::Interact, 100ms, true, 0us);
    input.key(Key::E, true, 1ms);
    input.controller_button(50ms);
    CHECK(only(input.ui_state(1s)).completions == 0);
}
TEST(prompt_count_is_bounded) {
    Input input;
    std::size_t shown = 0;
    for (std::size_t i = 0; i < action_count; ++i)
        shown += input.show_prompt(static_cast<Action>(i), 0us, true, 0us);
    CHECK(shown == max_prompts);
    input.hide_prompt(Action::MoveForward, 1ms);
    CHECK(input.snapshot(2ms).prompt_count == max_prompts - 1);
}
TEST(ui_state_lists_bindings_of_the_current_context) {
    Input input;
    input.set_context(Context::Map, 0us);
    input.key(Key::Enter, true, 1ms);
    const auto ui = input.ui_state(2ms);
    bool select = false;
    for (const auto& b : ui.bindings) {
        CHECK(action_available(b.action, Context::Map));
        if (b.action == Action::Select) select = b.held && b.keys == std::vector<Binding>{Key::Enter, Key::Space};
    }
    CHECK(select && ui.cursor.visible);
}
TEST(ui_json_matches_the_documented_shape) {
    Input input;
    input.key(Key::W, true, 0us);
    input.show_prompt(Action::Interact, 400ms, true, 0us);
    input.key(Key::E, true, 100ms);
    const auto json = to_json(input.ui_state(200ms));
    for (const char* part :
         {"{\"schema\":2,", "\"time_us\":200000", "\"device\":\"keyboard_mouse\"", "\"context\":\"gameplay\"",
          "\"cursor\":{\"x\":960,\"y\":540,\"viewport_width\":1920,\"viewport_height\":1080,\"visible\":false}",
          "{\"action\":\"move_forward\",\"label\":\"Move forward\",\"scope\":\"gameplay\",\"keys\":[{\"name\":\"W\",\"glyph\":\"w\",\"on\":\"press\",\"with\":null}],\"held\":true,\"toggled\":false,\"usable\":true}",
          "\"prompts\":[{\"action\":\"interact\",\"label\":\"Interact\",\"key\":{\"name\":\"E\",\"glyph\":\"e\"},\"path\":[{\"name\":\"E\",\"glyph\":\"e\",\"on\":\"press\",\"with\":null,\"keep\":false}],"
          "\"visible\":true,\"state\":\"holding\",\"hold_ms\":400,\"progress\":0.25,\"completions\":0}]}"})
        CHECK(json.find(part) != std::string::npos);
}
TEST(ui_strings_never_need_json_escaping) {
    const auto safe = [](std::string_view s) {
        for (const char c : s) if (c < ' ' || c == '"' || c == '\\' || c > '~') return false;
        return !s.empty();
    };
    for (std::size_t i = 0; i < key_count; ++i)
        CHECK(safe(key_name(static_cast<Key>(i))) && safe(key_glyph(static_cast<Key>(i))));
    for (std::size_t i = 0; i < action_count; ++i)
        CHECK(safe(action_id(static_cast<Action>(i))) && safe(action_label(static_cast<Action>(i))));
}

TEST(regression_hold_prompt_offers_a_key_that_can_be_held) {
    Input input;
    auto c = input.config();
    c.edit(Context::Gameplay, Action::Interact) = {Key::WheelUp, Key::E};
    input.set_config(c, 0us);
    input.key(Key::F12, true, 0us);
    input.show_prompt(Action::Interact, 400ms, true, 0us);
    auto ui = input.ui_state(1ms);
    CHECK(ui.prompts.at(0).key == Key::E);
    CHECK(to_json(ui).find("\"key\":{\"name\":\"E\",\"glyph\":\"e\"}") != std::string::npos);
    input.show_prompt(Action::Interact, 0ms, true, 2ms);  // a tap may use the wheel
    CHECK(input.ui_state(3ms).prompts.at(0).key == Key::WheelUp);
    c.edit(Context::Gameplay, Action::Interact) = {Key::WheelUp};
    input.set_config(c, 4ms);
    input.show_prompt(Action::Interact, 400ms, true, 5ms);
    ui = input.ui_state(6ms);
    CHECK(!ui.prompts.at(0).key && to_json(ui).find("\"key\":null,\"path\":[]") != std::string::npos);
}
TEST(changing_a_finished_hold_does_not_rewind_it) {
    Input input;
    input.show_prompt(Action::Interact, 100ms, true, 0us);
    input.key(Key::E, true, 1ms);
    CHECK(input.snapshot(150ms).prompts[0].state == PromptState::Completed);
    input.show_prompt(Action::Interact, 500ms, true, 160ms);
    const auto p = input.snapshot(170ms).prompts[0];
    CHECK(p.state == PromptState::Completed && p.progress == 1);
}
