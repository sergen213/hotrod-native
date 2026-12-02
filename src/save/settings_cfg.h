// cpGameOptions (g_GameOptions 0x4a01d0) and SETTINGS.CFG (docs/re/save.md): 48 {numChoices, value} options dumped raw.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>

namespace hr::save {

struct GameOptions {
    struct Option {
        std::uint32_t numChoices = 0, value = 0;
    };
    std::array<Option, 48> opt{};

    static GameOptions defaults(); // cpGameOptions::cpGameOptions (0x416260) + cpGameOptions::resetKeyBindings (0x4163b0)
    std::uint32_t get(int i) const { return opt.at(static_cast<std::size_t>(i)).value; } // cpGameOptions::get (0x416690)
    void cycle(int i, bool backwards = false); // cpGameOptions::cycle (0x4166a0)
    void define(int i, std::uint32_t value, std::uint32_t numChoices) { opt.at(static_cast<std::size_t>(i)) = {numChoices, value}; } // cpGameOptions::define (0x416700)
    void set(int i, std::uint32_t value) { opt.at(static_cast<std::size_t>(i)).value = value; }
    void applyDetailPreset(); // cpGameOptions::applyDetailPreset (0x416610): option 4 -> options 7, 9, 10

    std::array<std::uint8_t, 0x180> bytes() const;
    void fromBytes(const std::uint8_t* data, std::size_t size);
    // cpGameOptions::load (0x416570): a missing file is written with the current values first; option 5 == 0xff (first run) resets
    // options 4, 5, 6 to 0 and applies the preset.
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const; // cpGameOptions::save (0x416520)
};

} // namespace hr::save
