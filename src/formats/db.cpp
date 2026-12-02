#include "formats/db.h"

#include <algorithm>
#include <cstring>
#include <format>

namespace hr::formats::db {

namespace {

constexpr std::uint32_t kEndOfChain = 0xFFFFFFFEu;
constexpr std::uint32_t kFree = 0xFFFFFFFFu;

template <class T> bool rd(std::span<const std::uint8_t> d, std::uint64_t off, T& v)
{
    if (off > d.size() || d.size() - off < sizeof(T)) return false;
    std::memcpy(&v, d.data() + off, sizeof(T));
    return true;
}

// Follows a sector chain in `table`, concatenating sectors read by `sector(i)`; fails on loops/out of range.
// `budget` bounds the bytes all chains of one file may produce: a valid file reads each sector about once,
// while chains that share sectors would otherwise multiply a small file into gigabytes.
template <class F>
bool readChain(const std::vector<std::uint32_t>& table, std::uint32_t start, std::size_t sectorSize, F sector,
               std::vector<std::uint8_t>& out, std::size_t& budget, std::string& error)
{
    for (std::size_t n = 0; start != kEndOfChain; ++n) {
        if (start >= table.size() || n > table.size() || budget < sectorSize) {
            error = std::format("bad sector chain at {}", start);
            return false;
        }
        const auto s = sector(start);
        if (s.size() != sectorSize) {
            error = std::format("sector {} out of file", start);
            return false;
        }
        out.insert(out.end(), s.begin(), s.end());
        budget -= sectorSize;
        start = table[start];
    }
    return true;
}

} // namespace

const CompoundFile::Entry* CompoundFile::find(std::string_view name) const
{
    for (const auto& e : entries)
        if (e.name == name) return &e;
    return nullptr;
}

std::optional<CompoundFile> parseCompoundFile(std::span<const std::uint8_t> d, std::string& error)
{
    static constexpr std::uint8_t kMagic[8] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
    if (d.size() < 512 || std::memcmp(d.data(), kMagic, 8) != 0) {
        error = "not a compound file";
        return std::nullopt;
    }
    std::uint16_t shift = 0, miniShift = 0;
    std::uint32_t nFat = 0, dirStart = 0, miniCutoff = 0, miniFatStart = 0, nMiniFat = 0, difatStart = 0, nDifat = 0;
    rd(d, 0x1e, shift);
    rd(d, 0x20, miniShift);
    rd(d, 0x2c, nFat);
    rd(d, 0x30, dirStart);
    rd(d, 0x38, miniCutoff);
    rd(d, 0x3c, miniFatStart);
    rd(d, 0x40, nMiniFat);
    rd(d, 0x44, difatStart);
    rd(d, 0x48, nDifat);
    if (shift < 7 || shift > 16 || miniShift > shift) {
        error = "bad sector shift";
        return std::nullopt;
    }
    const std::size_t ss = std::size_t(1) << shift, mss = std::size_t(1) << miniShift;
    const std::size_t fileSectors = d.size() / ss;
    std::size_t budget = 2 * d.size() + 4 * ss;
    if (nFat > fileSectors || nDifat > fileSectors) {
        error = "FAT/DIFAT count exceeds file";
        return std::nullopt;
    }
    auto sector = [&](std::uint32_t i) -> std::span<const std::uint8_t> {
        const std::uint64_t off = (std::uint64_t(i) + 1) * ss;
        return off + ss <= d.size() ? d.subspan(off, ss) : std::span<const std::uint8_t>{};
    };
    // DIFAT: 109 header entries, then chained DIFAT sectors (last dword = next).
    std::vector<std::uint32_t> difat;
    for (int i = 0; i < 109; ++i) {
        std::uint32_t v = 0;
        rd(d, 0x4c + 4 * i, v);
        if (v != kFree) difat.push_back(v);
    }
    for (std::uint32_t s = difatStart, n = 0; s != kEndOfChain && s != kFree && n < nDifat; ++n) {
        auto sec = sector(s);
        if (sec.empty()) {
            error = "DIFAT sector out of file";
            return std::nullopt;
        }
        for (std::size_t i = 0; i + 4 < ss; i += 4) {
            std::uint32_t v = 0;
            rd(sec, i, v);
            if (v != kFree) difat.push_back(v);
        }
        rd(sec, ss - 4, s);
    }
    if (difat.size() < nFat) {
        error = "DIFAT shorter than FAT count";
        return std::nullopt;
    }
    std::vector<std::uint32_t> fat;
    for (std::uint32_t i = 0; i < nFat; ++i) {
        auto sec = sector(difat[i]);
        if (sec.empty()) {
            error = "FAT sector out of file";
            return std::nullopt;
        }
        const std::size_t base = fat.size();
        fat.resize(base + ss / 4);
        std::memcpy(fat.data() + base, sec.data(), ss);
    }
    std::vector<std::uint8_t> dir, miniFatBytes;
    if (!readChain(fat, dirStart, ss, sector, dir, budget, error)) return std::nullopt;
    if (nMiniFat && !readChain(fat, miniFatStart, ss, sector, miniFatBytes, budget, error)) return std::nullopt;
    std::vector<std::uint32_t> miniFat(miniFatBytes.size() / 4);
    if (!miniFat.empty()) std::memcpy(miniFat.data(), miniFatBytes.data(), miniFat.size() * 4);

    CompoundFile cf;
    std::vector<std::uint8_t> miniStream;
    for (std::size_t off = 0; off + 128 <= dir.size(); off += 128) {
        const std::uint8_t* e = dir.data() + off;
        std::uint16_t nameLen = 0;
        std::memcpy(&nameLen, e + 64, 2);
        CompoundFile::Entry ent;
        ent.type = e[66];
        if (ent.type == 0) continue; // unused slot
        for (std::size_t i = 0; i + 2 < std::min<std::size_t>(nameLen, 64); i += 2) ent.name += static_cast<char>(e[i]);
        std::uint32_t start = 0, size = 0;
        std::memcpy(&start, e + 116, 4);
        std::memcpy(&size, e + 120, 4);
        if (ent.type == 5) { // root entry owns the mini stream
            miniStream.clear(); // only one root is valid; a repeated one must not append
            if (!readChain(fat, start, ss, sector, miniStream, budget, error)) return std::nullopt;
        } else if (ent.type == 2) {
            if (size < miniCutoff) {
                auto mini = [&](std::uint32_t i) -> std::span<const std::uint8_t> {
                    const std::uint64_t o = std::uint64_t(i) * mss;
                    return o + mss <= miniStream.size() ? std::span<const std::uint8_t>(miniStream).subspan(o, mss)
                                                        : std::span<const std::uint8_t>{};
                };
                if (!readChain(miniFat, start, mss, mini, ent.data, budget, error)) return std::nullopt;
            } else if (!readChain(fat, start, ss, sector, ent.data, budget, error)) {
                return std::nullopt;
            }
            if (ent.data.size() < size) {
                error = std::format("stream '{}' shorter than its size", ent.name);
                return std::nullopt;
            }
            ent.data.resize(size);
        }
        cf.entries.push_back(std::move(ent));
    }
    return cf;
}

std::optional<ThumbsDb> parseThumbsDb(std::span<const std::uint8_t> data, std::string& error)
{
    auto cf = parseCompoundFile(data, error);
    if (!cf) return std::nullopt;
    const auto* cat = cf->find("Catalog");
    if (!cat) {
        error = "no Catalog stream";
        return std::nullopt;
    }
    const std::span<const std::uint8_t> c = cat->data;
    std::uint16_t headerLen = 0;
    std::uint32_t count = 0;
    ThumbsDb t;
    if (!rd(c, 0, headerLen) || !rd(c, 4, count) || !rd(c, 8, t.width) || !rd(c, 12, t.height)) {
        error = "Catalog header truncated";
        return std::nullopt;
    }
    std::size_t off = headerLen;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t len = 0;
        Thumbnail th;
        if (!rd(c, off, len) || len < 16 || len > c.size() - off || !rd(c, off + 4, th.index) || !rd(c, off + 8, th.fileTime)) {
            error = std::format("Catalog entry {} truncated", i);
            return std::nullopt;
        }
        for (std::size_t p = off + 16; p + 1 < off + len && (c[p] | c[p + 1]); p += 2) th.fileName += static_cast<char>(c[p]);
        // Thumbnail stream name: the decimal index written backwards.
        std::string sname = std::to_string(th.index);
        std::reverse(sname.begin(), sname.end());
        if (const auto* s = cf->find(sname)) {
            // 12-byte stream header {12, 1, size} then a 16-byte image header; the JPEG starts at its SOI marker.
            static constexpr std::uint8_t kSoi[3] = {0xFF, 0xD8, 0xFF};
            auto it = std::search(s->data.begin(), s->data.end(), kSoi, kSoi + 3);
            th.jpeg.assign(it, s->data.end());
        }
        t.thumbnails.push_back(std::move(th));
        off += len;
    }
    return t;
}

} // namespace hr::formats::db
