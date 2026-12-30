// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/search_report.hpp"
#include <algorithm>

namespace kbm::gfx {
namespace {
std::string number(std::uint64_t n) { return std::to_string(n); }
std::string quoted(const std::string& text) {  // names come from the game's memory
    std::string out = "\"";
    for (const char c : text.substr(0, 48)) out += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-' || c == ':' ? c : '?';
    return out + "\"";
}
std::string describe(const Found& f) {
    const auto& r = f.report;
    std::string line = "{\"icons\":1,\"type\":\"movie\",\"verdict\":\"" + std::string(verdict_id(r.verdict)) + "\",\"address\":" + number(f.address) +
                       ",\"size\":" + number(f.size) + ",\"version\":" + number(r.version) + ",\"shapes\":" + number(r.shapes) +
                       ",\"sprites\":" + number(r.sprites) + ",\"names\":" + number(r.names.size()) + ",\"first_names\":[";
    for (std::size_t i = 0; i < std::min<std::size_t>(r.names.size(), 6); ++i) line += (i ? "," : "") + quoted(r.names[i]);
    line += "],\"icon_list\":[";
    for (std::size_t i = 0; i < r.icons.size(); ++i)
        line += (i ? "," : "") + ("{\"number\":" + number(r.icons[i].number)) + ",\"shapes\":" + number(r.icons[i].shapes.size()) +
                ",\"replaceable\":" + (r.icons[i].replaceable ? "true}" : "false}");
    return line + "]}\n";
}
}  // namespace

void search_and_report(std::uint64_t top_table, const ReadPhysical& read, const std::function<bool()>& go_on, const WriteLine& write) {
    constexpr std::size_t most_told = 400;  // icon movies are always told
    auto regions = user_regions(top_table, read);
    const auto sum = [](const std::vector<Region>& rs) { std::uint64_t n = 0; for (const auto& r : rs) n += r.size; return n; };
    write("{\"icons\":1,\"type\":\"memory\",\"data\":" + number(sum(regions.data)) + ",\"read_only\":" + number(sum(regions.read_only)) +
          ",\"code\":" + number(regions.code) + ",\"device\":" + number(regions.device) + ",\"complete\":" + (regions.complete ? "true" : "false") + "}\n");
    std::uint64_t done = 0, failed = 0, compressed = 0, movies = 0, icons = 0, told = 0;
    const auto total = sum(regions.data) + sum(regions.read_only);
    bool ended = true;
    NameSearch names;
    for (auto* const part : {&regions.data, &regions.read_only}) {
        if (part->empty() || !ended) continue;
        MovieSearch search(std::move(*part), read, &names);
        const auto found = [&](const Found& f) {
            ++movies;
            const bool of_interest = f.report.verdict != Verdict::OtherMovie;
            icons += f.report.verdict == Verdict::Icons;
            if (of_interest || told++ < most_told) write(describe(f));
        };
        std::uint64_t last = 0;
        for (bool more = true; more;) {
            if (!go_on()) { ended = false; break; }
            more = search.step(found);
            if (search.done() - last >= (std::uint64_t{256} << 20)) {
                last = search.done();
                write("{\"icons\":1,\"type\":\"progress\",\"done\":" + number(done + last) + ",\"total\":" + number(total) + "}\n");
            }
        }
        done += search.done();
        failed += search.failed();
        compressed += search.compressed();
    }
    const auto tell = [&](const char* type, const std::string& text, std::uint64_t address, const std::string& more) {
        write("{\"icons\":1,\"type\":\"" + std::string(type) + "\",\"text\":" + quoted(text) + ",\"address\":" + number(address) + more + "}\n");
    };
    const auto series = names.series();
    for (std::size_t i = 0; i < std::min<std::size_t>(series.size(), 60); ++i) tell("series", series[i].prefix, series[i].address, ",\"numbers\":" + number(series[i].numbers));
    const auto files = names.files();
    for (std::size_t i = 0; i < std::min<std::size_t>(files.size(), 300); ++i) tell("file", files[i].text, files[i].address, ",\"times\":" + number(files[i].times));
    for (const auto& t : names.library()) tell("library", t.text, t.address, "");
    write("{\"icons\":1,\"type\":\"end\",\"complete\":" + std::string(ended ? "true" : "false") + ",\"done\":" + number(done) + ",\"failed\":" + number(failed) +
          ",\"movies\":" + number(movies) + ",\"icon_movies\":" + number(icons) + ",\"compressed\":" + number(compressed) + ",\"series\":" + number(series.size()) + ",\"files\":" + number(files.size()) + ",\"names_full\":" + (names.full() ? "true" : "false") + "}\n");
}
}  // namespace kbm::gfx
