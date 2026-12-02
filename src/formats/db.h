// *.db in resource.rod: Windows Explorer "Thumbs.db" thumbnail caches (OLE2 Compound File Binary) that were
// zipped by accident (menu/RACERS, menu/SHOPPER_CARS). No original binary references them (docs/re/levels.md);
// parsed only so asset validation can account for every archive entry.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <string_view>

namespace hr::formats::db {

struct CompoundFile {
    struct Entry {
        std::string name; // UTF-16 name narrowed (ASCII in practice)
        std::uint8_t type = 0; // 1 storage, 2 stream, 5 root
        std::vector<std::uint8_t> data; // stream contents
    };
    std::vector<Entry> entries;
    const Entry* find(std::string_view name) const;
};
std::optional<CompoundFile> parseCompoundFile(std::span<const std::uint8_t> data, std::string& error);

struct Thumbnail {
    std::uint32_t index = 0;
    std::string fileName;           // source image name from the Catalog stream
    std::uint64_t fileTime = 0;     // FILETIME of the source image
    std::vector<std::uint8_t> jpeg; // thumbnail stream payload from its JPEG SOI (after 12+16 header bytes)
};
struct ThumbsDb {
    std::uint32_t width = 0, height = 0;
    std::vector<Thumbnail> thumbnails;
};
std::optional<ThumbsDb> parseThumbsDb(std::span<const std::uint8_t> data, std::string& error);

} // namespace hr::formats::db
