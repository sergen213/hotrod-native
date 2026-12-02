// Menu REF/HIT rectangle maps (menu/<screen>/*_REF.REF, *_HIT.HIT). Spec: docs/re/ui.md §2.
//
// Both files are caches of a rectangle scan of the colour maps *_ref.tga / *_hit.tga:
// headerless arrays of 20-byte records {u32 x0, y0, x1, y1 (inclusive), u32 value}.
// REF: rect index = "rid", elements are drawn at REF[rid].(x0,y0); value is uninitialised junk.
// HIT: hotspots; value = pixel << 8, the pick key is (value & 0xffff0000) << 8 (the grey level).
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/image.h"

namespace hr::formats::menumap {

inline constexpr std::size_t kRecordSize = 20;

struct Rect {
    std::uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0; // inclusive bounds
    std::uint32_t value = 0;                       // HIT: pixel << 8 (bytes 00 B G R); REF: junk

    std::uint32_t width() const { return x1 - x0 + 1; }
    std::uint32_t height() const { return y1 - y0 + 1; }
    bool contains(int x, int y) const
    {
        return x >= 0 && y >= 0 && std::uint32_t(x) >= x0 && std::uint32_t(x) <= x1 && std::uint32_t(y) >= y0 &&
               std::uint32_t(y) <= y1;
    }
    bool operator==(const Rect&) const = default;
};

// Parses a .REF/.HIT file. Fails when the size is not a multiple of 20 or a rect is inverted.
std::optional<std::vector<Rect>> parse(std::span<const std::uint8_t> data, std::string& error);
std::vector<std::uint8_t> serialize(std::span<const Rect> rects);

// Re-implementation of cpMenu::scanRefs/scanBackHits (0x42ed50 / cpMenu::scanBackHits (0x42f390)): finds solid
// rectangles of non-black pixels by their top-left corners, row-major. value = RGB << 8 as 00 B G R.
// Reproduces every shipped REF/HIT file from its TGA (lets mods ship only the TGAs).
std::vector<Rect> scanColourMap(const core::Image& img);

// Pick key of a HIT value (cpMenuSystem::run (0x457140)): the grey level moved to the top byte.
constexpr std::uint32_t pickKey(std::uint32_t hitValue) { return (hitValue & 0xffff0000u) << 8; }

// cpMenu::hitTest (0x42fc90): value of the first rect containing (x,y), 0 when none.
std::uint32_t hitTest(std::span<const Rect> hits, int x, int y);

enum class Kind { Ref, Hit };
// "menu\main\main_ref.tga" -> "menu\main\main_ref.REF" (replaces the 4-char extension, cpMenu::loadRefs (0x42e7a0)).
std::string companionPath(std::string_view tgaPath, Kind kind);

} // namespace hr::formats::menumap
