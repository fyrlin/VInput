// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Finds UI movies in the memory of a running game. It can only read: there is no function to write.
#include "kbm/gfx/icon_movie.hpp"
#include <functional>
#include <map>

namespace kbm::gfx {
struct Region { std::uint64_t address = 0, physical = 0, size = 0; };  // both contiguous
struct Regions {
    std::vector<Region> data;       // ordinary memory the game writes to
    std::vector<Region> read_only;  // ordinary memory it only reads
    std::uint64_t code = 0, device = 0;  // bytes left out: programs, and memory that is not ordinary
    bool complete = true;                // false: a table could not be read, or there were too many
};
using ReadPhysical = std::function<bool(std::uint64_t physical, std::span<std::uint8_t> into)>;
// Walks the page tables of a program (amd64, four levels), only its own half of the addresses.
// Memory that is not cached the ordinary way may belong to a device, where reading can have
// effects, so it is counted and left alone.
Regions user_regions(std::uint64_t top_table, const ReadPhysical& read);

struct Found {
    std::uint64_t address = 0;
    std::size_t size = 0;
    MovieReport report;
};
// Traces of movies the game has loaded and thrown away: the names it keeps from them.
class NameSearch {
public:
    // `all` holds a piece of memory from `lead` for `size` bytes, with some of what lies around it.
    void look(Bytes all, std::size_t lead, std::size_t size, std::uint64_t address);
    // Names that end in a number, such as icon_30, by what stands before it. Those with the four
    // face buttons and at least 20 of the numbers the icon movie uses, most first.
    struct Series { std::string prefix; std::uint64_t numbers = 0, address = 0; };  // a bit for each number; of the first name
    [[nodiscard]] std::vector<Series> series() const;
    struct Text { std::string text; std::uint64_t address = 0, times = 0; };
    [[nodiscard]] std::vector<Text> files() const;     // names of movie files, with "icon", "button", ... first
    [[nodiscard]] const std::vector<Text>& library() const { return library_; }  // what the UI library says of itself
    [[nodiscard]] bool full() const { return full_; }  // some were left out
    static constexpr std::size_t around = 64;
private:
    std::map<std::string, Series, std::less<>> series_;
    std::map<std::string, Text, std::less<>> files_;
    std::vector<Text> library_;
    bool full_ = false;
};
// Goes through the regions a piece at a time, so that the caller can pause and report.
class MovieSearch {
public:
    MovieSearch(std::vector<Region> regions, ReadPhysical read, NameSearch* names = nullptr);
    // Returns false at the end.
    bool step(const std::function<void(const Found&)>& found);
    [[nodiscard]] std::uint64_t total() const { return total_; }
    [[nodiscard]] std::uint64_t done() const { return done_; }
    [[nodiscard]] std::uint64_t failed() const { return failed_; }          // bytes that could not be read
    [[nodiscard]] std::uint64_t compressed() const { return compressed_; }  // headers of movies we cannot read
    static constexpr std::size_t piece = 1 << 20;
private:
    bool read(std::uint64_t address, std::span<std::uint8_t> into) const;
    std::vector<Region> regions_;  // by address
    ReadPhysical read_;
    NameSearch* names_;
    std::vector<std::uint8_t> buffer_, movie_;
    std::size_t region_ = 0;
    std::uint64_t at_ = 0, total_ = 0, done_ = 0, failed_ = 0, compressed_ = 0;
};
}  // namespace kbm::gfx
