// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// How the mod tells the program for the button prompts (prompt_keys_main.cpp) which key each button
// has now, without the PC. Single messages to a port of the console itself, which cannot be reached
// from outside. Sending never waits and nobody has to be there; each message says everything, and
// is repeated, so a lost one does no harm. Silence means that the mod is gone.
#include "../../src/json.hpp"
#include "kbm/game.hpp"
#include "kbm/layouts.hpp"
#include "kbm/types.hpp"
#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <fcntl.h>
#include <netinet/in.h>
#include <optional>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

namespace kbm::diag {
inline constexpr std::uint16_t prompt_port = 48654;  // next to the mark in only_one.hpp
inline constexpr Time prompt_every = std::chrono::milliseconds(500);
inline constexpr Time prompt_silence = std::chrono::seconds(10);  // taking a USB device can hold the mod up for some seconds

// The one open layer that counts, if it is certain what the buttons do. What two at once do to a button is not.
struct PromptLayer { bool certain = true; std::optional<Layer> layer; };
inline PromptLayer prompt_layer(LayerSet open) {
    open.reset(index(Layer::NoGun));  // no button means something else then, only a key
    if (open.none()) return {};
    if (open.count() == 1)
        for (const auto l : {Layer::Aim, Layer::Talk, Layer::WeaponWheel, Layer::Radio}) if (open[index(l)]) return {true, l};
    return {false, {}};
}
inline constexpr const char* prompt_stop = "{\"prompts\":1,\"op\":\"stop\"}\n";
// And back: whether the game shows the prompts of its map, and its phone. Repeated as well.
inline constexpr const char* prompt_map_open = "{\"prompts\":1,\"op\":\"map\",\"open\":true}\n";
inline constexpr const char* prompt_map_closed = "{\"prompts\":1,\"op\":\"map\",\"open\":false}\n";
inline constexpr const char* prompt_phone_open = "{\"prompts\":1,\"op\":\"phone\",\"open\":true}\n";
// The page on it has something to scroll. The others are lists to choose from.
inline constexpr const char* prompt_phone_scrolls = "{\"prompts\":1,\"op\":\"phone\",\"open\":true,\"scrolls\":true}\n";
inline constexpr const char* prompt_phone_closed = "{\"prompts\":1,\"op\":\"phone\",\"open\":false}\n";
// Whether the prompt for the D-pad to the left and right is there. While aiming, that means a scope or binoculars: of 195 times
// in the owner's logs it was there in 3, and in the two where the D-pad was used, it was up and down.
inline constexpr const char* prompt_scope_there = "{\"prompts\":1,\"op\":\"scope\",\"there\":true}\n";
inline constexpr const char* prompt_scope_gone = "{\"prompts\":1,\"op\":\"scope\",\"there\":false}\n";
// A minigame for both triggers, which have to be let go slowly.
inline constexpr const char* prompt_triggers_both = "{\"prompts\":1,\"op\":\"triggers\",\"both\":true}\n";
inline constexpr const char* prompt_triggers_gone = "{\"prompts\":1,\"op\":\"triggers\",\"both\":false}\n";
inline constexpr const char* prompt_list_open = "{\"prompts\":1,\"op\":\"list\",\"open\":true}\n";  // see PromptHost::list
inline constexpr const char* prompt_list_closed = "{\"prompts\":1,\"op\":\"list\",\"open\":false}\n";
// Whether a menu with pages or lists is there that opened later: while the player sits in a car, that is a shop for it. With L1 and
// R1 above its pages it is one on foot too: a wardrobe, a barber, a counter. In the owner's logs nothing else on foot had those.
inline constexpr const char* prompt_shop_tabs = "{\"prompts\":1,\"op\":\"shop\",\"open\":true,\"tabs\":true}\n";
inline constexpr const char* prompt_shop_open = "{\"prompts\":1,\"op\":\"shop\",\"open\":true}\n";
inline constexpr const char* prompt_shop_closed = "{\"prompts\":1,\"op\":\"shop\",\"open\":false}\n";
// The mouse pointer in the game's menus, while the player is in one: where it is on a screen of 1920 by 1080, and whether
// it is to be seen. `layer` counts how often the player asked for it in another menu, as one may cover it.
// `click`: the player clicked at x and y. While the mod goes there row by row, it asks after each press where to go now.
struct MenuClick { unsigned id = 0, step = 0; int x = 0, y = 0; bool operator==(const MenuClick&) const = default; };
struct MenuPointer { int x = 0, y = 0; bool shown = false; unsigned layer = 0; std::optional<MenuClick> click{}; bool operator==(const MenuPointer&) const = default; };
inline constexpr unsigned most_clicks = 1u << 20;  // then their numbers begin again
inline constexpr int pointer_width = 1920, pointer_height = 1080;
inline constexpr Time pointer_silence = std::chrono::milliseconds(1200);
inline std::string prompt_pointer(const std::optional<MenuPointer>& p) {  // empty: the player is in no menu
    if (!p) return "{\"prompts\":1,\"op\":\"pointer\"}\n";
    return "{\"prompts\":1,\"op\":\"pointer\",\"x\":" + std::to_string(p->x) + ",\"y\":" + std::to_string(p->y) + ",\"shown\":" + (p->shown ? "true" : "false") +
           ",\"layer\":" + std::to_string(p->layer) +
           (p->click ? ",\"click\":[" + std::to_string(p->click->id) + "," + std::to_string(p->click->step) + "," + std::to_string(p->click->x) + "," + std::to_string(p->click->y) + "]" : "") + "}\n";
}
// And back, repeated as well: whether that pointer is on the screen. Only then the mouse stops doing what it did in menus.
inline constexpr const char* prompt_pointer_drawn = "{\"prompts\":1,\"op\":\"pointer\",\"drawn\":true}\n";
inline constexpr const char* prompt_pointer_away = "{\"prompts\":1,\"op\":\"pointer\",\"drawn\":false}\n";
// The answer to a click. `way`: the button that leads there from the row the game has chosen; Here: it is chosen;
// None: it cannot be reached, or nothing is there. `chosen` is another number when another row is.
struct RowAnswer { enum class Way : std::uint8_t { Wait, Up, Down, Left, Right, Here, None }; unsigned id = 0, step = 0; Way way = Way::Wait; std::uint32_t chosen = 0; };
inline constexpr std::array<std::string_view, 7> row_ways{"wait", "up", "down", "left", "right", "here", "none"};
inline std::string prompt_row(const RowAnswer& a) {
    return "{\"prompts\":1,\"op\":\"row\",\"click\":" + std::to_string(a.id) + ",\"step\":" + std::to_string(a.step) + ",\"way\":\"" + std::string(row_ways[static_cast<std::size_t>(a.way)]) +
           "\",\"chosen\":" + std::to_string(a.chosen) + "}\n";
}
// The mouse sensitivities. The mod says what it uses, repeated, and after each question. The other side asks for another
// value when the player set one in the game's Settings, for that one only, so it cannot bring back an old one of the other.
// Aiming is a number of its own here.
struct Sensitivity {
    static constexpr double low = 0.1, high = 5;  // what the player can set, as on the web page
    static constexpr double usual_normal = 1.7, usual_aim = 1.2;  // the owner's choice from playing, 2026-12-26
    double normal = 1, aim = 1;
    bool operator==(const Sensitivity&) const = default;
};
struct SensitivityWish { std::optional<double> normal, aim; };
inline std::string prompt_sensitivity(const SensitivityWish& s) {
    std::string text = "{\"prompts\":1,\"op\":\"sensitivity\"";
    const auto add = [&](const char* name, const std::optional<double>& v) {
        std::array<char, 40> field{};
        if (v) std::snprintf(field.data(), field.size(), ",\"%s\":%.4f", name, *v);
        text += field.data();
    };
    add("normal", s.normal);
    add("aim", s.aim);
    return text + "}\n";
}
inline std::string prompt_sensitivity(const Sensitivity& s) { return prompt_sensitivity(SensitivityWish{s.normal, s.aim}); }
inline std::optional<SensitivityWish> read_sensitivity(const std::string& message) {
    using T = Json::Type;
    if (message.find("\"sensitivity\"") == std::string::npos) return {};
    const auto j = parse_json(message.substr(0, message.find('\n')));
    const auto *version = j ? j->find("prompts") : nullptr, *op = j ? j->find("op") : nullptr;
    if (!version || !version->is(T::Number) || version->number != 1 || !op || !op->is(T::String) || op->text != "sensitivity") return {};
    SensitivityWish out;
    for (auto [name, into] : {std::pair{"normal", &out.normal}, std::pair{"aim", &out.aim}})
        if (const auto* v = j->find(name)) {
            if (!v->is(T::Number) || !(v->number > 0 && v->number <= 10000)) return {};
            *into = v->number;
        }
    return out.normal || out.aim ? std::optional(out) : std::nullopt;
}
// Besides the keys: `map` for the page of the map in the pause menu, which the game's side knows before we do;
// `mouse` for the stick the mouse moves, `wheel` for the one the wheel pushes up and down; `zoom` for the keys in the picture of the D-pad to the left and right, where it is up and down: a scope, and the weapon wheel; `soon` when all this is for what is about to open.
template <class Keys> struct PromptMore { const Keys* map = nullptr; std::optional<PadLayout::Stick> mouse{}; bool soon = false; std::optional<PadLayout::Stick> wheel{}; std::optional<std::array<Key, 2>> zoom{}; std::optional<Key> pair{}; };  // pair: for L3 and R3 at once
template <class Keys> std::string prompt_show(const Keys* keys, const PromptMore<Keys>& more = {}) {  // null: not certain, so the game shows its own pictures
    const auto quoted = [](const auto& key) {
        std::string text = "\"";
        for (const char c : key_name(key)) text += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
        return text + '"';
    };
    const auto list_of = [&](const Keys* all) {
        std::string list;
        for (std::size_t i = 0; all && i < all->size(); ++i)
            if (const auto& key = (*all)[i]) {
                list += (list.empty() ? "\"" : ",\"") + std::string(pad_output_id(static_cast<PadOutput>(i))) + "\":" + quoted(key->key);
            }
        return list;
    };
    return "{\"prompts\":1,\"op\":\"show\",\"keys\":{" + list_of(keys) + "}" + (more.map ? ",\"map\":{" + list_of(more.map) + "}" : "") +
           (more.mouse ? std::string(",\"mouse\":\"") + (*more.mouse == PadLayout::Stick::Left ? "left" : "right") + "\"" : "") +
           (more.wheel ? std::string(",\"wheel\":\"") + (*more.wheel == PadLayout::Stick::Left ? "left" : "right") + "\"" : "") + (more.zoom ? ",\"zoom\":[" + quoted((*more.zoom)[0]) + "," + quoted((*more.zoom)[1]) + "]" : "") + (more.pair ? ",\"pair\":" + quoted(*more.pair) : "") + (more.soon ? ",\"soon\":true" : "") + "}\n";
}

class PromptLink {
public:
    PromptLink() = default;
    ~PromptLink() { if (socket_ >= 0) close(socket_); }
    PromptLink(const PromptLink&) = delete;
    PromptLink& operator=(const PromptLink&) = delete;
    // False: no link. The mod then goes on without it.
    bool send_to(std::uint16_t port = prompt_port) { return open() && connect(socket_, address(port), sizeof address_) == 0; }
    bool listen_on(std::uint16_t port = prompt_port) { return open() && bind(socket_, address(port), sizeof address_) == 0; }
    // Whether it was sent, not whether anybody read it.
    bool send(const std::string& message) const {
        // After a message nobody was there for, the next one only reports that.
        for (int i = 0; i < 2; ++i) if (::send(socket_, message.data(), message.size(), 0) == static_cast<ssize_t>(message.size())) return true;
        return false;
    }
    // One message; empty: none has arrived.
    std::string read() {
        char data[8192];
        sockaddr_in from{};
        socklen_t size = sizeof from;
        const auto n = recvfrom(socket_, data, sizeof data, 0, reinterpret_cast<sockaddr*>(&from), &size);
        if (n > 0 && size == sizeof from) from_ = from;
        return n > 0 ? std::string(data, static_cast<std::size_t>(n)) : std::string{};
    }
    // To whoever sent the last message.
    bool answer(const std::string& message) const {
        return from_ && sendto(socket_, message.data(), message.size(), 0, reinterpret_cast<const sockaddr*>(&*from_), sizeof *from_) == static_cast<ssize_t>(message.size());
    }
private:
    bool open() {
        if (socket_ >= 0) return false;
        socket_ = socket(AF_INET, SOCK_DGRAM, 0);
        const int f = socket_ < 0 ? -1 : fcntl(socket_, F_GETFL);
        return f >= 0 && fcntl(socket_, F_SETFL, f | O_NONBLOCK) == 0 && fcntl(socket_, F_SETFD, FD_CLOEXEC) == 0;
    }
    const sockaddr* address(std::uint16_t port) {
        address_ = {};
        address_.sin_family = AF_INET;
        address_.sin_port = htons(port);
        address_.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        return reinterpret_cast<const sockaddr*>(&address_);
    }
    int socket_ = -1;
    sockaddr_in address_{};
    std::optional<sockaddr_in> from_;
};
}  // namespace kbm::diag
