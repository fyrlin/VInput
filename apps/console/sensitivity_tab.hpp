// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Our tab of the game's Settings: the two mouse sensitivities, and behind them the keys (keys_tab.hpp). The mod keeps and uses them (prompt_link.hpp); this
// shows what it has, and asks it to take what the player set in the game.
#include "prompt_listener.hpp"
#include "keys_tab.hpp"
#include "kbm/gfx/settings_tab.hpp"
#include <algorithm>
#include <cmath>
#include <functional>

namespace kbm::diag {
class SensitivityTab {
public:
    static constexpr Time look = std::chrono::milliseconds(100), again = std::chrono::milliseconds(300), patience = std::chrono::seconds(5);
    // `tell`: type and fields of a line for the log. `ask`: a message to the mod.
    SensitivityTab(gfx::SettingsTab& tab, std::function<void(const std::string&, const std::string&)> tell, std::function<void(const std::string&)> ask)
        : tab_(tab), tell_(std::move(tell)), ask_(std::move(ask)), keys_(tab_, tell_, ask_) {}
    // As often as you like. `mod`: what the mod last said it uses; `keys`: the same of the keys.
    void tend(const std::optional<PromptListener::Used>& last_mod, const std::optional<TabKeyState>& last_keys, Time now) {
        if (!last_mod || state_ == State::Off || now < next_) return;
        const auto mod = last_mod;  // own copies: new messages are read between any two accesses to the game, and replace these
        const auto keys = last_keys;
        next_ = now + look;
        if (state_ == State::New) {
            if (!began_) began_ = now;
            if (keys || now - *began_ >= patience) begin(mod->is, keys);  // an older mod says nothing about keys
            return;
        }
        const auto news = tab_.news();
        if (!news || news->values.size() < wishes_.size()) return;
        const auto presses = std::exchange(presses_, news->presses);
        const bool pressed = presses && *presses != news->presses;
        // Which row the player is at is not known in the list. But who moves a slider has left it.
        const auto elsewhere = std::exchange(changes_, news->changes) != news->changes ? std::optional<std::size_t>(0) : std::nullopt;
        const bool used_now = !wishes_[0].open && !wishes_[1].open, moved = wishes_[0].shown != Sensitivity::usual_normal || wishes_[1].shown != Sensitivity::usual_aim;
        reset_.tend(news->view, elsewhere, pressed ? std::optional<std::size_t>(news->pressed) : std::nullopt, 0, 0,
                    reset_.asks() && set_for_ == reset_.number() && (used_now || !set_ || moved) ? std::optional<std::string>(!set_ ? "refused" : moved ? "left" : "done") : std::nullopt, now);
        if (reset_.asks() && std::exchange(set_for_, reset_.number()) != reset_.number()) {
            const std::array<double, 2> usual{Sensitivity::usual_normal, Sensitivity::usual_aim}, before{wishes_[0].shown, wishes_[1].shown};
            set_ = tab_.set(0, usual[0]) && tab_.set(1, usual[1]);
            for (std::size_t i = 0; i < wishes_.size(); ++i) {
                if (set_) wishes_[i] = {usual[i], true, false, now, now, 0};  // as if the player had moved it
                else tab_.set(i, before[i]);
            }
            again_ = true;
            next_ = now + std::chrono::milliseconds(15);
            return;  // the values that were read above are the old ones
        }
        if (auto& row = reset_.all().front(); !news->waits && (again_ || row.shown != reset_.words(row)) && tab_.label(row.row, reset_.words(row)) &&
                                              tab_.send(again_ && !news->view ? std::optional(gfx::SettingsTab::Rows{0, 0, row.row}) : std::nullopt)) {
            row.shown = reset_.words(row);
            again_ = false;
        }
        keys_.tend(*news, keys, now);
        // Quickly once the page was open: the player waits for the page with the keys, and the mod for the next one.
        const bool sliders = now >= next_sliders_;
        if (sliders) next_sliders_ = now + look;
        if (news->pages_made) next_ = std::min(now + std::chrono::milliseconds(15), next_sliders_);
        if (!sliders) return;
        const std::array<double, 2> used{mod->is.normal, mod->is.aim};
        SensitivityWish ask;
        std::array<bool, 2> asked{};
        for (std::size_t i = 0; i < wishes_.size(); ++i) {
            auto& w = wishes_[i];
            if (const auto seen = hundredths(news->values[i]); seen != w.shown) w = {seen, true, false, now, now, 0};  // the player moved it
            if (w.open && w.asked && mod->times != w.heard && std::abs(w.shown - used[i]) < 0.001) w.open = false;  // only an answer after the question counts
            if (w.open && now - w.since >= patience) {  // the mod does not take it: then the tab shows what is used
                tell_("tab_refused", numbers());
                w.open = false;
            }
            if (w.open && now >= w.next) {
                (i ? ask.aim : ask.normal) = w.shown;
                w.asked = true;
                asked[i] = true;
                w.next = now + again;
            }
            if (!w.open) if (const auto is = in_range(used[i]); is != w.shown && tab_.set(i, is)) w.shown = is;
        }
        // Counted now and not above: an answer that came in between is still about what was before.
        for (std::size_t i = 0; i < wishes_.size(); ++i) if (asked[i]) wishes_[i].heard = last_mod ? last_mod->times : mod->times;
        if (ask.normal || ask.aim) ask_(prompt_sensitivity(ask));
        const auto fields = ",\"tabs\":" + std::to_string(news->tabs_made) + ",\"pages\":" + std::to_string(news->pages_made) + ",\"changes\":" + std::to_string(news->changes) +
                            ",\"refused\":" + std::to_string(news->refused) + ",\"page\":" + std::to_string(news->view) + (news->settled ? ",\"lines\":[" + std::to_string(news->first) + "," + std::to_string(news->end) + "," + std::to_string(news->lines) + "]" : "") + numbers();
        if (fields != told_ && now >= next_tell_) { tell_("tab_news", fields); told_ = fields; next_tell_ = now + std::chrono::milliseconds(500); }
    }
    // While the game still runs. The tab is gone the next time Settings opens.
    [[nodiscard]] bool pictures() const { return keys_.pictures(); }
    void end() {
        if (state_ == State::On) keys_.stop();
        if (state_ == State::On) tell_("tab_end", std::string(",\"back\":") + (tab_.uninstall() ? "true" : "false"));
        state_ = State::Off;
    }
private:
    enum class State { New, On, Off };
    static double hundredths(double v) { return std::round(v * 100) / 100; }
    static double in_range(double v) { return hundredths(std::clamp(v, Sensitivity::low, Sensitivity::high)); }
    std::string numbers() const {
        std::array<char, 80> text{};
        std::snprintf(text.data(), text.size(), ",\"normal\":%.2f,\"aim\":%.2f", wishes_[0].shown, wishes_[1].shown);
        return text.data();
    }
    void begin(const Sensitivity& mod, const std::optional<TabKeyState>& keys) {
        wishes_[0].shown = in_range(mod.normal);
        wishes_[1].shown = in_range(mod.aim);
        const gfx::TabRange range{Sensitivity::low, Sensitivity::high, 0.05};
        gfx::TabPage page{"VInput", {{"Mouse sensitivity", {
            {"Normal", "How fast you look around on foot and in vehicles.", wishes_[0].shown, range},
            {"Aiming", "How fast you look around while aiming on foot. Changing Normal won't affect this.", wishes_[1].shown, range},
            {.label = reset_words, .about = "Restore the default for both.", .changes = true}}}}};
        std::array<char, 48> done{};
        std::snprintf(done.data(), done.size(), "Normal %.2f and Aiming %.2f restored", Sensitivity::usual_normal, Sensitivity::usual_aim);
        reset_.push_back({wishes_.size(), reset_words, "Press Enter again to reset sensitivity", done.data(), {}});
        if (keys) keys_.add_to(page);
        tell_("tab_begin", std::string(",\"keys\":") + (keys ? "true" : "false"));  // if this is the last line, it stopped in here
        const auto why = tab_.install(page);
        state_ = why.empty() ? State::On : State::Off;
        tell_("tab", std::string(",\"ok\":") + (why.empty() ? "true" : "false") + ",\"why\":\"" + why + "\",\"keys\":" + (keys ? "true" : "false") + numbers());
    }
    gfx::SettingsTab& tab_;
    std::function<void(const std::string&, const std::string&)> tell_;
    std::function<void(const std::string&)> ask_;
    State state_ = State::New;
    // Of normal and aiming: what the tab shows, and whether the mod still has to take it.
    struct Wish { double shown = 0; bool open = false, asked = false; Time since{0}, next{0}; unsigned heard = 0; };
    std::array<Wish, 2> wishes_;
    static constexpr const char* reset_words = "Reset mouse sensitivity";
    TabResets reset_;
    bool again_ = false;  // the list has to be shown anew: the game reads the value of a slider only then
    std::optional<std::uint32_t> presses_;
    std::uint32_t changes_ = 0, set_for_ = 0;  // set_for_: the reset the sliders were set for, and whether they could be
    bool set_ = false;
    KeysTab keys_;
    std::optional<Time> began_;
    Time next_{0}, next_sliders_{0}, next_tell_{0};
    std::string told_;
};
}  // namespace kbm::diag
