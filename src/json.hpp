// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Private to the core: a small strict JSON reader for settings messages.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kbm {
struct Json {
    enum class Type : std::uint8_t { Null, Boolean, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0;
    bool digits = false;  // the number was written with digits only
    std::string text;
    std::vector<std::string> names;  // of an object's items, in order
    std::vector<Json> items;

    [[nodiscard]] bool is(Type t) const { return type == t; }
    [[nodiscard]] const Json* find(std::string_view name) const;
    bool operator==(const Json&) const = default;
};
// Every name in the messages is ASCII, so anything else is rejected. Also rejects trailing text, repeated names, more than 16 levels and numbers out of range.
std::optional<Json> parse_json(std::string_view text);
}  // namespace kbm
