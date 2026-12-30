// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The rows in our tab that bring back the usual keys of a whole page or group. They want Enter twice: one press would
// throw away what took the player long to choose. The label of the row is the question, and then the result.
#include "tab_keys.hpp"

namespace kbm::diag {
class TabResets {
public:
    static constexpr Time asks_for = std::chrono::seconds(5), answers_within = std::chrono::seconds(1), note_stays = std::chrono::milliseconds(2500);
    struct Row {
        std::size_t row = 0;
        std::string label, question, done;
        std::optional<std::size_t> first;  // a page of the group; none: the page that is open
        std::string shown = label;
    };
    void clear() { all_.clear(); stage_ = Stage::Rests; }
    void push_back(Row row) { all_.push_back(std::move(row)); }
    [[nodiscard]] const Row& back() const { return all_.back(); }
    [[nodiscard]] std::vector<Row>& all() { return all_; }
    [[nodiscard]] const std::string& words(const Row& r) const { return stage_ == Stage::Rests || &r != &all_[at_] ? r.label : stage_ == Stage::Noted ? note_ : r.question; }
    // `selected`: the row the player is at, if that is known. `page`: the page of actions that is open.
    // `answer`: what came of the wish number(), if that is known.
    void tend(unsigned view, std::optional<std::size_t> selected, std::optional<std::size_t> pressed, std::uint32_t page, std::uint64_t revision, const std::optional<std::string>& answer, Time now) {
        const auto it = pressed ? std::find_if(all_.begin(), all_.end(), [&](const Row& r) { return r.row == *pressed; }) : all_.end();
        if (stage_ == Stage::Sent) {
            if (answer && *answer == "left") stage_ = Stage::Rests;  // the player has set something else since
            else if (answer) note(*answer == "done" ? all_[at_].done : *answer == "changed" ? "Keys changed. Check them and try again" : *answer == "no_menu" ? "The mod isn't in menu mode. Press F6, then F1" : "That didn't work. Nothing was changed", now);
            else if (now >= until_) note("No answer. Try again", now);
            return;
        }
        const bool away = view != view_ || (selected && *selected != all_[at_].row) || (pressed && it == all_.end());
        if (stage_ != Stage::Rests && (away || now >= until_)) stage_ = Stage::Rests;
        if (it == all_.end()) return;
        if (stage_ == Stage::Asks && it->row == all_[at_].row) {
            stage_ = Stage::Sent;
            until_ = now + answers_within;
            const auto last = number_ ? number_ : static_cast<std::uint32_t>(now / std::chrono::milliseconds(1));  // not from 1: the mod may still know those of an earlier run
            number_ = last + 1 ? last + 1 : 1;
            return;
        }
        at_ = static_cast<std::size_t>(it - all_.begin());
        view_ = view;
        page_ = it->first ? static_cast<std::uint32_t>(*it->first) : page;
        seen_ = revision;
        stage_ = Stage::Asks;
        until_ = now + asks_for;
    }
    [[nodiscard]] bool asks() const { return stage_ == Stage::Sent; }
    [[nodiscard]] std::uint32_t number() const { return number_; }
    [[nodiscard]] TabPageAsk ask(std::uint32_t page) const {
        return asks() ? TabPageAsk{page_, number_, all_[at_].first.has_value(), seen_} : TabPageAsk{page, 0, false, 0};
    }
private:
    enum class Stage { Rests, Asks, Sent, Noted };
    void note(std::string words, Time now) {
        note_ = std::move(words);
        stage_ = Stage::Noted;
        until_ = now + note_stays;
    }
    std::vector<Row> all_;
    Stage stage_ = Stage::Rests;
    std::size_t at_ = 0;
    unsigned view_ = 0;
    std::uint32_t page_ = 0, number_ = 0;
    std::uint64_t seen_ = 0;
    std::string note_;
    Time until_{0};
};
}  // namespace kbm::diag
