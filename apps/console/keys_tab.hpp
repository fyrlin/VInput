// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The keys in our tab of the game's Settings: a page for each group, below it pages of actions, each with its keys next to it,
// and one page with the keys of the action the player chose. The game has only one page of actions and one of keys. They
// are made ready here for what was chosen, and then shown by the game with its next picture.
// The mod changes the keys (key_editor.hpp): it has the keyboard while a key is waited for.
#include "prompt_listener.hpp"
#include "tab_reset.hpp"
#include "kbm/gfx/settings_tab.hpp"
#include <functional>
#include <utility>

namespace kbm::diag {
class KeysTab {
public:
    using Tell = std::function<void(const std::string&, const std::string&)>;
    using Ask = std::function<void(const std::string&)>;
    static constexpr std::size_t names_at_once = 4;
    static constexpr Time again = std::chrono::milliseconds(100), answers_within = std::chrono::seconds(1), note_stays = std::chrono::milliseconds(2500);
    KeysTab(gfx::SettingsTab& tab, const Tell& tell, const Ask& ask) : tab_(tab), tell_(tell), ask_(ask) {}
    // Behind the rows that are there already.
    void add_to(gfx::TabPage& page) {
        std::size_t row = 0;
        for (const auto& g : page.groups) row += g.rows.size();
        const auto& pages = tab_keys();
        // The list leads to the sections, and "Vehicles" to a page with more of them.
        struct Section { std::string label, about; bool vehicle = false; };
        static const std::vector<Section> sections{{"On foot", "Movement, combat, interactions and the parachute."},
                                                   {"Cars and boats", "Set driving, combat and menu keys.", true},
                                                   {"Motorcycles and bicycles", "Separate riding keys. Shared combat and menus.", true},
                                                   {"Planes and helicopters", "Set flight, combat and menu keys.", true},
                                                   {"Wheels", "Change keys for the weapon wheel and radio."}};
        const auto vehicles = static_cast<unsigned>(sections.size() + 1);
        gfx::TabGroup list{"Keys", {}}, kinds{"Vehicles", {}, vehicles};
        for (std::size_t g = 0; g < sections.size(); ++g) {
            if (sections[g].vehicle && kinds.rows.empty()) list.rows.push_back({.label = "Vehicles", .about = "Choose keys for driving, riding and flying.", .opens = vehicles});
            (sections[g].vehicle ? kinds : list).rows.push_back({.label = sections[g].label, .about = sections[g].about, .opens = static_cast<unsigned>(g + 1)});
        }
        kinds.rows.push_back({.label = "Back", .about = "Return to the previous page.", .goes_back = true});
        row += list.rows.size() + kinds.rows.size();
        page.groups.push_back(std::move(list));
        page.groups.push_back(std::move(kinds));
        page_rows_.clear();
        resets_.clear();
        for (std::size_t g = 0, p = 0; g < sections.size(); ++g) {
            gfx::TabGroup of{sections[g].label, {}, static_cast<unsigned>(g + 1)};
            const auto first = p;
            for (; p < pages.size() && sections[g].label == pages[p].group; ++p) {
                page_rows_.push_back(row++);
                of.rows.push_back({.label = pages[p].title, .about = pages[p].about});
            }
            resets_.push_back({row++, "Reset this section", "Press Enter again to reset this section", "Section keys reset", first});
            of.rows.push_back({.label = resets_.back().label, .about = "Restore the default keys on all pages of this section.", .changes = true});
            of.rows.push_back({.label = "Back", .about = "Return to the previous page.", .goes_back = true});
            ++row;
            page.groups.push_back(std::move(of));
        }
        list_page_ = vehicles + 1;
        key_page_ = list_page_ + 1;
        list_title_ = page.groups.size();
        list_first_ = row;
        gfx::TabGroup actions{"Actions", {}, list_page_, true};
        for (std::size_t i = 0; i < tab_most_actions; ++i, ++row) {
            list_has_[i] = {"Action " + std::to_string(i + 1), true};
            actions.rows.push_back({.label = list_has_[i].label, .about = "Open to view or change these keys.", .changes = true});
        }
        resets_.push_back({row++, "Reset this page", "Press Enter again to reset this page", "Page keys reset", {}});
        actions.rows.push_back({.label = resets_.back().label, .about = "Restore the default keys on this page.", .changes = true});
        actions.rows.push_back({.label = "Back", .about = "Return to the previous page.", .goes_back = true});
        ++row;
        page.groups.push_back(std::move(actions));
        title_ = page.groups.size();
        first_ = row;
        // They wait on a page that is never shown, but for the way back.
        gfx::TabGroup keys{"Keys of an action", {}, key_page_, true};
        for (std::size_t i = 0; i < rows; ++i) {
            has_[i] = {i == add_row ? add_words : i == default_row ? default_words : i == back_row ? "Back" : (i < other_row ? "Key " : "Other key ") + std::to_string(i + 1), true};
            gfx::TabRow r{.label = has_[i].label, .about = i < other_row ? "Backspace or Delete removes this key. Press Enter to replace it. While waiting, Esc cancels and Backspace becomes the new key." :
                                                          i < add_row ? "This key presses the same button. It belongs to the action in brackets: change it there." :
                                                          i == add_row ? "Press Enter to add a key, mouse button or wheel direction. Up to four per action. Shared keys can trigger several actions at once." :
                                                          i == default_row ? "Restore the default keys for this action only." : "Return to the action list."};
            r.goes_back = i == back_row;
            r.changes = i != back_row;
            keys.rows.push_back(std::move(r));
        }
        page.groups.push_back(std::move(keys));
        ready_ = true;
    }
    // `news`: of the tab, as the game has it.
    void tend(const gfx::SettingsTab::News& news, const std::optional<TabKeyState>& mod, Time now) {
        if (!ready_) return;
        if (!hidden_) hidden_ = settle_rows();
        const auto presses = std::exchange(presses_, news.presses);
        const bool pressed = presses && *presses != news.presses;
        if (!mod) return;
        const bool shown = news.view == key_page_;
        if (stage_ == Stage::Shown && !shown) close("left");  // back to the actions, or out of the menu
        if (stage_ == Stage::Closed && shown) {  // the game was slower than we waited: it is there after all
            stage_ = Stage::Shown;
            typed_ = mod->typed;
            typed_at_.reset();
            ask(TabAsk::What::At, tab_no_slot, 0, now);
        }
        if (pressed && !shown && news.view != 0) {
            const auto it = std::find(page_rows_.begin(), page_rows_.end(), news.pressed);
            if (it != page_rows_.end()) want_ = Want{static_cast<std::uint32_t>(it - page_rows_.begin()), news.view, now};
            else if (news.view == list_page_ && news.pressed >= list_first_ && news.pressed < list_first_ + tab_keys()[list_].keys.size())
                open(static_cast<std::uint32_t>(tab_first_key(list_) + news.pressed - list_first_), news.view, now);
        }
        tend_resets(news, *mod, pressed, now);
        tend_list(news, *mod, now);
        pictures_ = has_pictures(tab_keys()[want_ ? want_->page : list_]) && (want_ || news.view == list_page_);
        const auto answered = [&] { return stage_ != Stage::Closed && mod->asked == question_.number && mod->row == question_.row; };
        if (stage_ == Stage::Asked) {
            if (news.view != from_ || now - since_ >= answers_within) close(news.view != from_ ? "left" : "no_answer");
            else if (answered()) {
                events_ = mod->events;
                typed_ = mod->typed;
                typed_at_.reset();
                seen_ = mod->revision;
                note_.clear();
                if (!news.waits && fill(*mod, now) && tab_.title(title_, tab_key_label(*tab_key(question_.row))) && tab_.opened_from(key_page_, list_first_ + question_.row - tab_first_key(list_)) &&
                    tab_.send(gfx::SettingsTab::Rows{from_, key_page_, first_ + (mod->keys.empty() ? std::size_t{add_row} : 0)})) {
                    labels_ = moved_ = false;
                    stage_ = Stage::Opening;
                    since_ = now;
                }
            }
        } else if (stage_ == Stage::Opening) {
            if (shown) stage_ = Stage::Shown, told_ = "shown";
            else if (news.view != from_ || (now - since_ >= answers_within && !news.waits)) close("not_shown");
        }
        if (pressed && stage_ == Stage::Shown && shown && !mod->waiting && news.pressed >= first_ && news.pressed < first_ + back_row) press(news.pressed - first_, now);
        if (stage_ == Stage::Shown && shown) show(news, *mod, answered(), now);
        else if (labels_ && !news.waits && stage_ != Stage::Opening && !want_ && tab_.send()) labels_ = false;
        if (stage_ != Stage::Closed && now >= repeat_) say(now);
    }
    // A page with the game's pictures of buttons is there or about to open: our keys must not cover them.
    [[nodiscard]] bool pictures() const { return pictures_; }
    // This program ends: the mod must not go on waiting for a key.
    void stop() { if (stage_ != Stage::Closed) close("end"); }
private:
    enum class Stage { Closed, Asked, Opening, Shown };
    enum : std::size_t { other_row = max_bindings_per_action, add_row = other_row + tab_most_others, default_row, back_row, rows };
    static constexpr const char *add_words = "Add a key", *default_words = "Reset to default";
    // What can have a place for a text at once: the rows of both pages, their titles, the resets, and once more all of a page that is about to open.
    static_assert(2 * (tab_most_actions + rows + names_at_once) + 2 + 5 <= gfx::TabBox::most_names);
    struct Row { std::string label; bool there = true; };
    static std::string words(const std::string& how) {
        static constexpr std::pair<const char*, const char*> all[]{
            {"reserved", "Reserved. Try another key or Esc"}, {"same", "Already on this action. Try another or Esc"}, {"crowded", "Used by too many actions. Try another or Esc"}, {"full", "Four keys already. Replace or remove one"},
            {"needed", "Pause needs a key. Replace it instead"}, {"timeout", "Timed out. No change"}, {"changed", "Keys changed. Check this row again"}, {"refused", "That key can't be used here"},
            {"busy", "The web page is waiting for a key"}, {"no_menu", "The mod isn't in menu mode. Press F6, then F1"}};
        for (const auto& [is, text] : all) if (how == is) return text;
        return {};
    }
    bool put(Row& has, std::size_t row, unsigned page, const std::string& label, bool there, bool& moved) {
        if (has.label != label) {
            if (!tab_.label(row, label)) return false;
            has.label = label;
            labels_ = true;
        }
        if (has.there != there) {
            if (!tab_.move(row, there ? page : gfx::tab_nowhere)) return false;
            has.there = there;
            moved = true;
        }
        return true;
    }
    bool put(std::size_t i, const std::string& label, bool there) { return put(has_[i], first_ + i, key_page_, label, there, moved_); }
    bool settle_rows() {
        bool ok = true;
        for (std::size_t i = 0; i < back_row; ++i) ok = put(i, has_[i].label, false) && ok;
        return ok;
    }
    // The page of actions: made ready for the one that was chosen, and its names kept up to date.
    void tend_list(const gfx::SettingsTab::News& news, const TabKeyState& mod, Time now) {
        if (want_) {
            if (news.view != want_->from) want_.reset();
            else if (now - want_->since >= answers_within && !news.waits) {
                want_.reset();
                tell_("tab_page", ",\"row\":0,\"how\":\"no_answer\"");
            }
        }
        const auto page = want_ ? want_->page : list_;
        if (mod.page != page || resets_.asks()) {
            if (now >= next_page_) {
                next_page_ = now + again;
                ask_(tab_page_ask(resets_.ask(page)));
            }
            if (mod.page != page) return;
        }
        if (want_ && !want_->sent && !news.waits) {
            const auto& of = tab_keys()[page];
            bool ok = true, moved = false;
            for (std::size_t i = 0; i < tab_most_actions; ++i)
                ok = put(list_has_[i], list_first_ + i, list_page_, i < mod.names.size() ? mod.names[i] : list_has_[i].label, i < mod.names.size(), moved) && ok;
            if (ok && tab_.title(list_title_, std::string(of.brief) + ": " + of.title) && tab_.opened_from(list_page_, page_rows_[page]) && tab_.send(gfx::SettingsTab::Rows{want_->from, list_page_, list_first_})) {
                labels_ = false;
                list_ = page;
                want_->sent = true;
            }
            return;
        }
        // A few at a time: what the game still shows must not lose its place for a text, and few are free.
        bool moved = false;
        for (std::size_t i = 0, most = news.waits || want_ ? 0 : names_at_once; i < mod.names.size() && most; ++i)
            if (list_has_[i].there && list_has_[i].label != mod.names[i] && most--) put(list_has_[i], list_first_ + i, list_page_, mod.names[i], true, moved);
    }
    void tend_resets(const gfx::SettingsTab::News& news, const TabKeyState& mod, bool pressed, Time now) {
        const auto at = news.view == list_page_ || (news.view && news.view < list_page_) ? news.selected : std::nullopt;
        resets_.tend(news.view, at, pressed ? std::optional<std::size_t>(news.pressed) : std::nullopt, list_, mod.revision,
                     mod.reset == resets_.number() ? std::optional(mod.reset_how) : std::nullopt, now);
        if (news.waits) return;
        for (auto& r : resets_.all())
            if (r.shown != resets_.words(r) && tab_.label(r.row, resets_.words(r))) {
                r.shown = resets_.words(r);
                labels_ = true;
            }
    }
    // What the rows have to show now.
    bool fill(const TabKeyState& mod, Time now) {
        if (!note_.empty() && !mod.waiting && now >= note_until_) note_.clear();
        bool ok = true;
        for (std::size_t i = 0; i < back_row; ++i) {
            const bool there = i < other_row ? i < mod.keys.size() : i < add_row ? i - other_row < mod.others.size() : i == add_row ? mod.keys.size() < max_bindings_per_action : mod.own;
            auto label = i < add_row ? (!there ? has_[i].label : i < other_row ? mod.keys[i] : mod.others[i - other_row]) : i == add_row ? add_words : default_words;
            if (there && i == noted_) {
                if (!note_.empty()) label = note_;
                else if (mod.waiting) label = "Press a key, click or scroll (Esc cancels)";
            }
            ok = put(i, label, there) && ok;
        }
        return ok;
    }
    void show(const gfx::SettingsTab::News& news, const TabKeyState& mod, bool answered, Time now) {
        const auto at = news.selected && *news.selected >= first_ && *news.selected < first_ + rows ? std::optional(*news.selected - first_) : std::nullopt;
        if (mod.row != question_.row) return;
        // Something was typed. If the player had just gone to another row, that has to show first; the mod keeps the keyboard.
        // Should it move until then, or the keys change, nobody knows which one was meant: nothing happens.
        if (std::exchange(typed_, mod.typed) != mod.typed) {
            typed_at_ = now + (mod.calm ? Time{0} : tab_settles);
            typed_from_ = at;
            typed_seen_ = seen_;
        }
        if (std::exchange(events_, mod.events) != mod.events) {
            const auto there = mod.slot < mod.keys.size() ? std::size_t{mod.slot} : add_row;
            const bool done = mod.how == "added" || mod.how == "replaced" || mod.how == "removed" || mod.how == "default";
            if (done) go_ = there;
            note_ = words(mod.how);
            noted_ = mod.waiting ? noted_ : mod.how == "needed" ? there : at.value_or(noted_);
            note_until_ = now + note_stays;
            told_ = mod.how;
            tell("tab_key");
        }
        if (news.waits || !fill(mod, now)) return;  // the game has not taken over the last one yet
        if (moved_) {
            auto to = go_.value_or(at.value_or(back_row));
            if (!has_[to].there) to = has_[0].there ? 0 : std::size_t{add_row};
            if (tab_.send(gfx::SettingsTab::Rows{key_page_, key_page_, first_ + to})) {
                labels_ = moved_ = false;
                go_.reset();
            }
            return;  // where the player is then, the next look says
        }
        go_.reset();  // the same rows: the player is there already
        if (labels_) {
            if (tab_.send()) labels_ = false;
            return;
        }
        seen_ = mod.revision;
        const bool here = at && *at == noted_;
        if (typed_at_) {
            if (now < *typed_at_) return;
            typed_at_.reset();
            if (mod.waiting) return ask(here ? TabAsk::What::Take : TabAsk::What::At, question_.slot, typed_seen_, now);
            if (!at || at != typed_from_ || *at >= mod.keys.size()) return ask(TabAsk::What::At, tab_no_slot, 0, now);  // nothing to remove there
            noted_ = *at;
            note_.clear();
            return ask(TabAsk::What::Take, static_cast<std::uint32_t>(*at), typed_seen_, now);
        }
        // Done, or the player went elsewhere while a key was waited for
        if (question_.what != TabAsk::What::At && answered && !(mod.waiting && (here || !at))) ask(TabAsk::What::At, tab_no_slot, 0, now);
    }
    void open(std::uint32_t action, unsigned from, Time now) {
        question_.row = action;
        go_.reset();
        from_ = from;
        stage_ = Stage::Asked;
        since_ = now;
        ask(TabAsk::What::At, tab_no_slot, 0, now);
    }
    void press(std::size_t i, Time now) {
        if (!has_[i].there) return;
        noted_ = i;
        note_.clear();
        if (i >= other_row && i < add_row) {
            note_ = "Change this key under the other action";
            note_until_ = now + note_stays;
            return;
        }
        ask(i == default_row ? TabAsk::What::Default : TabAsk::What::Key, i < add_row ? static_cast<std::uint32_t>(i) : tab_no_slot, seen_, now);
    }
    void close(const char* why) {
        told_ = why;
        tell("tab_page");
        stage_ = Stage::Closed;
        question_ = {TabAsk::What::Leave, next(), question_.row, tab_no_slot, 0, 0};
        for (int i = 0; i < 3; ++i) ask_(tab_ask(question_));  // nobody repeats it; without it the mod gives up a little later
        note_.clear();
    }
    std::uint32_t next() const { return question_.number + 1 ? question_.number + 1 : 1; }
    void ask(TabAsk::What what, std::uint32_t slot, std::uint64_t seen, Time now) {
        // Not from 1: the mod may still know the number of an earlier run.
        if (!question_.number) question_.number = static_cast<std::uint32_t>(now / std::chrono::milliseconds(1));
        question_ = {what, next(), question_.row, slot, seen, typed_};
        say(now);
    }
    void say(Time now) {
        repeat_ = now + again;
        ask_(tab_ask(question_));
    }
    void tell(const char* type) { tell_(type, ",\"row\":" + std::to_string(question_.row) + ",\"how\":\"" + told_ + "\""); }
    gfx::SettingsTab& tab_;
    const Tell& tell_;
    const Ask& ask_;
    bool ready_ = false;
    std::vector<std::size_t> page_rows_;     // the row that leads to each page of tab_keys()
    std::array<Row, tab_most_actions> list_has_;  // of the page with the actions
    std::size_t list_first_ = 0, list_title_ = 0;
    unsigned list_page_ = 0;
    std::uint32_t list_ = 0;                 // which page of tab_keys() it is now
    struct Want { std::uint32_t page; unsigned from; Time since; bool sent = false; };
    std::optional<Want> want_;               // the one about to open
    Time next_page_{0};
    TabResets resets_;
    std::array<Row, rows> has_;              // of the page with the keys
    std::size_t first_ = 0, title_ = 0;      // its first row, and its group
    unsigned key_page_ = 0, from_ = 0;
    bool pictures_ = false;
    bool hidden_ = false, labels_ = false, moved_ = false;  // something has to be sent
    Stage stage_ = Stage::Closed;
    std::optional<std::uint32_t> presses_;
    TabAsk question_;
    std::uint32_t events_ = 0;
    std::uint64_t seen_ = 0;                 // the settings that are on the screen
    std::uint32_t typed_ = 0;
    std::uint64_t typed_seen_ = 0;           // the settings that were on the screen then
    std::optional<Time> typed_at_;           // then the row the player is at is sure
    std::optional<std::size_t> typed_from_;  // where the player was when it was heard of
    std::optional<std::size_t> go_;          // the row the player goes on at, with the next rows
    std::size_t noted_ = 0;                  // the row that shows the note, or that a key is waited for
    std::string note_, told_;
    Time since_{0}, repeat_{0}, note_until_{0};
};
}  // namespace kbm::diag
