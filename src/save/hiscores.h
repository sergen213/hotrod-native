// HiScores.cfg (object 0x4a0a70; docs/re/save.md): i32 count + count x {char[80] name, f64 time, u32 0, 4 stale bytes}.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hr::save {

struct HiScores {
    struct Entry {
        std::array<char, 80> rawName{};
        double time = 0;
        std::array<std::uint8_t, 8> tail{}; // u32 0 + 4 uninitialised bytes (kept for round trips)
        std::string name() const;
    };
    std::vector<Entry> entries;

    bool load(const std::filesystem::path& file);       // FUN_00426280 (missing file => written empty first)
    bool save(const std::filesystem::path& file) const; // FUN_00426520
    std::vector<std::uint8_t> bytes() const;
    bool fromBytes(const std::vector<std::uint8_t>& b);
    // FUN_004265d0: before the first entry with a greater time (ties go after), then truncated to 10.
    void insert(std::string_view name, double time);
};

} // namespace hr::save
