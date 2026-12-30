// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Keeps the texts on the game's page "Control Scheme" those of our keys (scheme_keys.hpp), and beside each the picture of the key it is
// about. And says for the log what the game does there.
#include "kbm/gfx/settings_tab.hpp"
#include "scheme_keys.hpp"
#include <functional>

namespace kbm::diag {
class SchemePage {
public:
    using Tell = std::function<void(const std::string& type, const std::string& fields)>;
    SchemePage(gfx::SettingsTab& tab, Tell tell) : tab_(tab), tell_(std::move(tell)) {}
    // As often as you like, once the tab is there. `last`: what the mod said.
    void tend(const std::optional<std::vector<SchemeText>>& last, Time now) {
        if (!last || now < next_) return;
        const auto texts = *last;  // an own copy: new messages are read between any two accesses to the game
        next_ = now + std::chrono::milliseconds(100);
        if (written_ != texts) {
            std::vector<gfx::SettingsTab::Caption> all;
            for (const auto& t : texts) if (!t.words.empty()) all.push_back({t.situation, t.place, t.held, t.words});
            written_.reset();  // after a failure nobody knows which are there
            if (tab_.captions(all)) {
                written_ = texts;
                tell_("scheme", ",\"texts\":" + std::to_string(texts.size()));
            }
        }
        if (now < look_) return;
        look_ = now + std::chrono::milliseconds(500);
        const auto is = tab_.scheme();
        if (!is || is->fills == fills_) return;
        fills_ = is->fills;
        std::string game;
        for (const auto& g : is->game) game += (game.empty() ? "[" : ",[") + std::to_string(g[0]) + "," + std::to_string(g[1]) + "]";
        std::string there;
        for (const auto& t : is->there) {
            there += there.empty() ? "[" : ",[";
            for (std::size_t k = 0; k < t.size(); ++k) there += (k ? "," : "") + std::to_string(t[k]);
            there += "]";
        }
        tell_("scheme_page", ",\"scheme\":" + std::to_string(is->scheme) + ",\"situation\":" + std::to_string(is->situation) + ",\"fills\":" + std::to_string(is->fills) + ",\"game\":[" + game + "],\"there\":[" + there + "]");
    }
    // The pictures of the keys for the texts that are on that page now. They are ready before it opens, for what it shows first then.
    // Outside of Settings there are none: other pages of the game with that many buttons are not this one. Each time round.
    // True: they are others than before.
    bool look(Time now) {
        if (now < next_look_ && !shown_.page) return false;
        next_look_ = now + std::chrono::milliseconds(20);
        const auto is = tab_.controller();
        if (is && is->page) situation_ = is->situation, scheme_ = is->scheme;  // the game keeps them for the next time
        shown_ = is.value_or(gfx::SettingsTab::Controller{});
        std::vector<Picture> all;
        // Only for the texts that are really there: with others a picture would be beside the wrong one.
        if (is && written_ && scheme_ == 0) for (std::uint32_t place = 0; place < scheme_places; ++place) {
            const SchemeText *own = nullptr, *rest = nullptr;
            std::uint32_t k = 0;
            for (const auto& t : *written_) {
                if (t.situation != situation_ || t.place != place) continue;
                if (t.words.empty()) rest = &t;
                else if (k++ == is->text[place].value_or(0)) own = &t;
            }
            if (const auto* t = own ? own : rest; t && (!t->keys.empty() || place == scheme_right_stick)) all.push_back({place, t->keys});
        }
        if (all == pictures_) return false;
        pictures_ = std::move(all);
        return true;
    }
    [[nodiscard]] std::vector<gfx::ButtonPicture> pictures() const {
        // The game's pictures at each place: Main_Button_N.
        static constexpr std::array<unsigned, scheme_places> number{39, 38, 35, 37, 34, 36, 4, 5, 6, 7, 33, 30, 32, 31, 17, 16, 26, 25};
        std::vector<gfx::ButtonPicture> out;
        for (const auto& p : pictures_)
            if (p.place == scheme_right_stick) out.push_back(gfx::mouse_picture(number[p.place]));
            else if (auto picture = gfx::keys_picture(number[p.place], p.keys)) out.push_back(std::move(*picture));
        return out;
    }
private:
    struct Picture { std::uint32_t place = 0; std::vector<Key> keys; bool operator==(const Picture&) const = default; };
    std::vector<Picture> pictures_;
    gfx::SettingsTab::Controller shown_;
    std::uint32_t situation_ = 0, scheme_ = 0;
    Time next_look_{0};
    gfx::SettingsTab& tab_;
    Tell tell_;
    std::optional<std::vector<SchemeText>> written_;
    Time next_{0}, look_{0};
    std::uint32_t fills_ = 0;
};
}  // namespace kbm::diag
