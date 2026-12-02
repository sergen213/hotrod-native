// Virtual filesystem: original game layout (loose files + resource.rod ZIP archive) with mod overlays.
// Lookup is case-insensitive and accepts '\\' or '/' separators, matching the original Windows game.
// Priority (highest first): user mod directories, loose files in the game directory, resource.rod.
// Never writes to the game directory.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hr::core {

struct FileInfo {
    std::string path;       // normalised: lowercase, '/' separated, no leading slash
    std::string originalPath; // as stored in source (case preserved)
    std::uint64_t size = 0;
    std::string source;     // "rod:<archive>", "dir:<root>"
};

class IArchive {
public:
    virtual ~IArchive() = default;
    virtual std::string_view name() const = 0;
    virtual std::vector<FileInfo> list() const = 0;
    virtual std::optional<std::vector<std::uint8_t>> read(std::string_view normalisedPath) const = 0;
    virtual bool contains(std::string_view normalisedPath) const = 0;
};

// Opens a resource.rod (PKZIP: stored/deflate entries) and validates CRCs on read.
std::unique_ptr<IArchive> openRodArchive(const std::filesystem::path& file, std::string& error);
// Loose-directory source (case-insensitive index built once).
std::unique_ptr<IArchive> openDirectory(const std::filesystem::path& root, std::string& error);

std::string normalisePath(std::string_view p);

// Per-entry archive details for tools (hrtool) and asset validation. Empty for non-ROD sources.
struct RodEntryCheck {
    FileInfo info;
    std::uint16_t method = 0;          // 0 stored, 8 deflate
    std::uint64_t compressedSize = 0;
    std::uint32_t crc = 0;             // stored CRC32
    bool directory = false;            // directory record (no data)
    bool ok = true;                    // verify: decompressed + CRC matched
    std::string error;
};
// Central-directory listing without decompressing.
std::vector<RodEntryCheck> describeRodArchive(const IArchive& archive);
// Decompresses every entry and checks its CRC32.
std::vector<RodEntryCheck> verifyRodArchive(const IArchive& archive);
// True for sources opened with openRodArchive.
bool isRodArchive(const IArchive& archive);

// srFileManager::addPath dirs registered by HotRod.exe main Game_Main (0x46de10), in order (docs/re/data.md §1.1).
inline const std::vector<std::string>& originalSearchPaths()
{
    static const std::vector<std::string> p{"cfg", "sounds", "ogg", "images", "pkg", "cmx", "levels"};
    return p;
}

class Vfs {
public:
    // Mount order = priority order: the first mounted source wins.
    void mount(std::unique_ptr<IArchive> source);
    // addPath-style fallback dirs (normalised). Lookup per source, in mount order, mirrors dx.dll
    // srBinIFStream::open @10005f90 / srBinFStream::mopen @10004c60: the path as given, then
    // "<dir>/<path>" for each search dir in order; only then the next source.
    void setSearchPaths(std::vector<std::string> dirs);
    const std::vector<std::string>& searchPaths() const { return searchPaths_; }

    struct Location {
        const IArchive* source = nullptr;
        std::string path; // normalised path inside source
    };
    std::optional<Location> locate(std::string_view path) const;

    std::optional<std::vector<std::uint8_t>> read(std::string_view path) const;
    std::optional<std::string> readText(std::string_view path) const;
    bool exists(std::string_view path) const;
    // Files under a directory prefix (normalised), optionally recursive; merged across sources.
    // Exact paths only (no search-dir fallback).
    std::vector<FileInfo> list(std::string_view dirPrefix, bool recursive = true) const;
    const std::vector<std::unique_ptr<IArchive>>& sources() const { return sources_; }

private:
    std::vector<std::unique_ptr<IArchive>> sources_;
    std::vector<std::string> searchPaths_;
};

} // namespace hr::core
