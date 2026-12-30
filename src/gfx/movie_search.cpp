// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/movie_search.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>

namespace kbm::gfx {
namespace {
constexpr std::uint64_t present = 1, writable = 2, user = 4, write_through = 8, uncached = 16, large = 0x80, no_execute = std::uint64_t{1} << 63;
constexpr std::uint64_t frame = 0x000ffffffffff000;
constexpr std::size_t most_regions = 1 << 20;

struct Walker {
    const ReadPhysical& read;
    Regions out;
    void add(std::vector<Region>& to, std::uint64_t address, std::uint64_t physical, std::uint64_t size) {
        if (!to.empty() && to.back().address + to.back().size == address && to.back().physical + to.back().size == physical) {
            to.back().size += size;
            return;
        }
        if (to.size() >= most_regions) { out.complete = false; return; }
        to.push_back({address, physical, size});
    }
    void table(std::uint64_t physical, std::uint64_t address, int shift, bool can_write, bool can_run) {
        std::array<std::uint8_t, 4096> raw;
        if (!read(physical, raw)) { out.complete = false; return; }
        const std::size_t entries = shift == 39 ? 256 : 512;  // the upper half belongs to the kernel
        for (std::size_t i = 0; i < entries; ++i) {
            std::uint64_t e;
            std::memcpy(&e, raw.data() + i * 8, 8);
            if (!(e & present) || !(e & user)) continue;
            const auto here = address | static_cast<std::uint64_t>(i) << shift;
            const bool w = can_write && (e & writable), x = can_run && !(e & no_execute);
            const bool page = shift == 12 || (shift < 39 && (e & large));
            if (!page) { table(e & frame, here, shift - 9, w, x); continue; }
            const auto size = std::uint64_t{1} << shift;
            const auto attribute = shift == 12 ? large : std::uint64_t{1} << 12;  // the third bit of the kind of caching
            if (e & (write_through | uncached | attribute)) out.device += size;
            else if (x) out.code += size;
            else add(w ? out.data : out.read_only, here, e & frame & ~(size - 1), size);
        }
    }
};
}  // namespace

Regions user_regions(std::uint64_t top_table, const ReadPhysical& read) {
    Walker w{read, {}};
    w.table(top_table & frame, 0, 39, true, true);
    return std::move(w.out);
}

namespace {
bool in_name(std::uint8_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-' || c == ':' || c == '/'; }
}  // namespace

void NameSearch::look(Bytes all, std::size_t lead, std::size_t size, std::uint64_t address) {
    const auto end = std::min(lead + size, all.size());
    const auto each = [&](char what, auto f) {
        for (std::size_t i = lead; i < end;) {
            const auto* const p = static_cast<const std::uint8_t*>(std::memchr(all.data() + i, what, end - i));
            if (!p) break;
            i = static_cast<std::size_t>(p - all.data());
            f(i++);
        }
    };
    const auto before = [&](std::size_t at) {  // the part of the name before `at`
        auto from = at;
        while (from > 0 && at - from < around - 4 && in_name(all[from - 1])) --from;
        return std::string(all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(at));
    };
    each('_', [&](std::size_t i) {
        unsigned n = 0;
        std::size_t digits = 0;
        while (digits < 3 && i + 1 + digits < all.size() && all[i + 1 + digits] >= '0' && all[i + 1 + digits] <= '9') n = n * 10 + all[i + 1 + digits++] - '0';
        if (!digits || digits > 2 || i + 1 + digits >= all.size() || all[i + 1 + digits] || n < 4 || n > 59) return;
        const auto prefix = before(i);
        if (prefix.size() < 2) return;
        auto it = series_.find(prefix);
        if (it == series_.end()) {
            if (series_.size() >= 200000) { full_ = true; return; }
            it = series_.emplace(prefix, Series{prefix, 0, address + i - lead - prefix.size()}).first;
        }
        it->second.numbers |= std::uint64_t{1} << n;
    });
    each('.', [&](std::size_t i) {
        if (i + 4 > all.size() || (all[i + 1] | 32) != 'g' || (all[i + 2] | 32) != 'f' || (all[i + 3] | 32) != 'x') return;
        const auto name = before(i);
        if (name.size() < 2) return;
        auto it = files_.find(name);
        if (it == files_.end()) {
            if (files_.size() >= 20000) { full_ = true; return; }
            it = files_.emplace(name, Text{name, address + i - lead - name.size(), 0}).first;
        }
        ++it->second.times;
    });
    each('S', [&](std::size_t i) {
        constexpr std::string_view word = "Scaleform";
        if (i + word.size() > all.size() || std::memcmp(all.data() + i, word.data(), word.size()) != 0 || library_.size() >= 40) return;
        std::string text;
        for (auto at = i; at < all.size() && text.size() < 48 && all[at] >= 32 && all[at] < 127; ++at) text += static_cast<char>(all[at]);
        if (std::none_of(library_.begin(), library_.end(), [&](const Text& t) { return t.text == text; })) library_.push_back({text, address + i - lead, 1});
    });
}
std::vector<NameSearch::Series> NameSearch::series() const {
    constexpr std::uint64_t face = std::uint64_t{15} << 30;
    std::vector<Series> out;
    for (const auto& [_, s] : series_)
        if ((s.numbers & face) == face && std::popcount(s.numbers) >= 20) out.push_back(s);
    std::stable_sort(out.begin(), out.end(), [](const Series& a, const Series& b) { return std::popcount(a.numbers) > std::popcount(b.numbers); });
    return out;
}
std::vector<NameSearch::Text> NameSearch::files() const {
    const auto likely = [](std::string s) {
        for (auto& c : s) c = static_cast<char>(c | 32);
        for (const char* w : {"icon", "button", "control", "prompt", "pad", "input", "help"}) if (s.find(w) != std::string::npos) return true;
        return false;
    };
    std::vector<Text> out;
    for (const auto& [_, t] : files_) out.push_back(t);
    std::stable_partition(out.begin(), out.end(), [&](const Text& t) { return likely(t.text); });
    return out;
}

MovieSearch::MovieSearch(std::vector<Region> regions, ReadPhysical read, NameSearch* names) : regions_(std::move(regions)), read_(std::move(read)), names_(names) {
    std::sort(regions_.begin(), regions_.end(), [](const Region& a, const Region& b) { return a.address < b.address; });
    for (const auto& r : regions_) total_ += r.size;
}
bool MovieSearch::read(std::uint64_t address, std::span<std::uint8_t> into) const {
    while (!into.empty()) {
        auto it = std::upper_bound(regions_.begin(), regions_.end(), address, [](std::uint64_t a, const Region& r) { return a < r.address; });
        if (it == regions_.begin()) return false;
        --it;
        const auto inside = address - it->address;
        if (inside >= it->size) return false;
        const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(into.size(), it->size - inside));
        if (!read_(it->physical + inside, into.first(n))) return false;
        address += n;
        into = into.subspan(n);
    }
    return true;
}
bool MovieSearch::step(const std::function<void(const Found&)>& found) {
    if (region_ >= regions_.size()) return false;
    const auto& r = regions_[region_];
    const auto here = r.address + at_;
    const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(piece, r.size - at_));
    // A header may lie across two pieces, also where the next one is elsewhere in physical memory.
    constexpr auto around = NameSearch::around;
    const std::size_t lead = at_ ? around : 0;
    buffer_.resize(lead + n + around);
    std::size_t have = 0;
    if (!read(here - lead, std::span(buffer_).first(lead + n))) failed_ += n;
    else have = read(here + n, std::span(buffer_).subspan(lead + n)) ? n + around : n;
    const Bytes all(buffer_.data() + lead, have);
    if (names_ && have) names_->look({buffer_.data(), lead + have}, lead, n, here);
    for (std::size_t i = 0; i < std::min(n, have);) {
        const auto* const f = static_cast<const std::uint8_t*>(std::memchr(all.data() + i, 'F', std::min(n + 1, have) - i));
        if (!f) break;
        const auto at = static_cast<std::size_t>(f - all.data());
        i = at + 1;
        if (!at || at - 1 >= n || have - (at - 1) < header_bytes) continue;
        const auto head = all.subspan(at - 1, header_bytes);
        if (head[0] == 'C' && head[2] == 'X' && head[3] >= 6 && head[3] <= 20) {
            if (head[7] == 0) ++compressed_;  // under 16 MB; by chance about one in 70 GB
            continue;
        }
        const auto size = movie_length(head);
        if (!size) continue;
        movie_.resize(*size);
        if (!read(here + at - 1, movie_)) continue;
        if (auto report = inspect(movie_); report.verdict != Verdict::NotAMovie) found({here + at - 1, *size, std::move(report)});
    }
    at_ += n;
    done_ += n;
    if (at_ >= r.size) { at_ = 0; ++region_; }
    return region_ < regions_.size();
}
}  // namespace kbm::gfx
