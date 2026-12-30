// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "json.hpp"
#include "settings_list.hpp"
#include <algorithm>
#include <cmath>

namespace kbm {
const Json* Json::find(std::string_view name) const {
    const auto it = std::find(names.begin(), names.end(), name);
    return it == names.end() ? nullptr : &items[static_cast<std::size_t>(it - names.begin())];
}

namespace {
class Reader {
public:
    explicit Reader(std::string_view text) : rest_(text) {}
    bool document(Json& out) {
        if (!value(out, 0)) return false;
        space();
        return rest_.empty();
    }

private:
    static constexpr int max_depth = 16;
    static constexpr std::size_t max_names = 512;
    std::string_view rest_;

    void space() {
        const auto n = rest_.find_first_not_of(" \t\r\n");
        rest_.remove_prefix(n == std::string_view::npos ? rest_.size() : n);
    }
    bool take(std::string_view word) {
        if (!rest_.starts_with(word)) return false;
        rest_.remove_prefix(word.size());
        return true;
    }
    bool next(char c) { space(); return take({&c, 1}); }

    bool value(Json& out, int depth) {
        if (depth > max_depth) return false;
        space();
        if (rest_.empty()) return false;
        switch (rest_.front()) {
            case '{': return object(out, depth);
            case '[': return array(out, depth);
            case '"': out.type = Json::Type::String; return string(out.text);
            case 'n': return take("null");
            case 't': out.type = Json::Type::Boolean; out.boolean = true; return take("true");
            case 'f': out.type = Json::Type::Boolean; return take("false");
            default: return number(out);
        }
    }
    bool object(Json& out, int depth) {
        out.type = Json::Type::Object;
        take("{");
        if (next('}')) return true;
        do {
            std::string name;
            space();
            if (!string(name) || !next(':') || out.names.size() >= max_names || out.find(name)) return false;
            Json item;
            if (!value(item, depth + 1)) return false;
            out.names.push_back(std::move(name));
            out.items.push_back(std::move(item));
        } while (next(','));
        return next('}');
    }
    bool array(Json& out, int depth) {
        out.type = Json::Type::Array;
        take("[");
        if (next(']')) return true;
        do {
            Json item;
            if (!value(item, depth + 1)) return false;
            out.items.push_back(std::move(item));
        } while (next(','));
        return next(']');
    }
    bool string(std::string& out) {
        if (!take("\"")) return false;
        while (!rest_.empty()) {
            const char c = rest_.front();
            rest_.remove_prefix(1);
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) >= 0x80) return false;
            if (c != '\\') { out += c; continue; }
            if (rest_.empty()) return false;
            const char e = rest_.front();
            rest_.remove_prefix(1);
            constexpr std::string_view codes = "\"\\/bfnrt", chars = "\"\\/\b\f\n\r\t";
            if (const auto i = codes.find(e); i != std::string_view::npos) out += chars[i];
            else if (e != 'u' || !unicode(out)) return false;
        }
        return false;
    }
    bool unicode(std::string& out) {
        if (rest_.size() < 4) return false;
        unsigned code = 0;
        for (const char c : rest_.substr(0, 4)) {
            const auto digit = std::string_view("0123456789abcdef").find(c >= 'A' && c <= 'F' ? static_cast<char>(c + 32) : c);
            if (digit == std::string_view::npos) return false;
            code = code * 16 + static_cast<unsigned>(digit);
        }
        rest_.remove_prefix(4);
        if (code >= 0x80) return false;
        out += static_cast<char>(code);
        return true;
    }
    bool digits() {
        const auto n = std::min(rest_.find_first_not_of("0123456789"), rest_.size());
        rest_.remove_prefix(n);
        return n > 0;
    }
    bool number(Json& out) {
        out.type = Json::Type::Number;
        const auto start = rest_;
        take("-");
        if (!take("0") && !digits()) return false;
        if (take(".") && !digits()) return false;
        if (take("e") || take("E")) {
            if (!take("+")) take("-");
            if (!digits()) return false;
        }
        const auto text = start.substr(0, start.size() - rest_.size());
        out.digits = text.find_first_not_of("0123456789") == std::string_view::npos;
        return read_number(text, out.number) && std::isfinite(out.number);
    }
};
}  // namespace

std::optional<Json> parse_json(std::string_view text) {
    Json out;
    if (!Reader(text).document(out)) return std::nullopt;
    return out;
}
}  // namespace kbm
