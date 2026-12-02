// Helpers shared by core_*.cpp tests: synthetic ZIP writer and game-data lookup.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <unistd.h>
#include <zlib.h>

namespace hr::test {

inline std::optional<std::filesystem::path> gameDir()
{
    const char* env = std::getenv("HR_GAME_DIR");
    std::filesystem::path p = env && *env ? env : HR_DEFAULT_GAME_DIR;
    std::error_code ec;
    if (std::filesystem::exists(p / "resource.rod", ec)) return p;
    return std::nullopt;
}

inline std::filesystem::path tempDir(const std::string& name)
{
    auto p = std::filesystem::temp_directory_path() / ("hr_unit_" + name + "_" + std::to_string(::getpid()));
    std::filesystem::remove_all(p);
    std::filesystem::create_directories(p);
    return p;
}

struct ZipFile {
    std::string name;
    std::string data;
    bool deflate = true;
    bool corruptCrc = false;
};

// Minimal PKZIP writer (local headers + central directory + EOCD).
inline std::vector<std::uint8_t> makeZip(const std::vector<ZipFile>& files)
{
    std::vector<std::uint8_t> out, cd;
    auto put16 = [](std::vector<std::uint8_t>& v, unsigned x) { v.push_back(x & 0xFF); v.push_back((x >> 8) & 0xFF); };
    auto put32 = [&](std::vector<std::uint8_t>& v, std::uint32_t x) { put16(v, x & 0xFFFF); put16(v, x >> 16); };
    for (const auto& f : files) {
        std::vector<std::uint8_t> payload;
        const bool isDir = f.name.ends_with('/');
        const bool defl = f.deflate && !isDir;
        if (defl) {
            z_stream z{};
            deflateInit2(&z, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            payload.resize(deflateBound(&z, f.data.size()));
            z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(f.data.data()));
            z.avail_in = static_cast<uInt>(f.data.size());
            z.next_out = payload.data();
            z.avail_out = static_cast<uInt>(payload.size());
            deflate(&z, Z_FINISH);
            payload.resize(z.total_out);
            deflateEnd(&z);
        } else {
            payload.assign(f.data.begin(), f.data.end());
        }
        std::uint32_t crc = static_cast<std::uint32_t>(
            crc32(0, reinterpret_cast<const Bytef*>(f.data.data()), static_cast<uInt>(f.data.size())));
        if (f.corruptCrc) crc ^= 0xDEADBEEFu;
        const std::uint32_t off = static_cast<std::uint32_t>(out.size());
        const unsigned method = defl ? 8 : 0;
        put32(out, 0x04034b50); put16(out, 20); put16(out, 0); put16(out, method); put16(out, 0); put16(out, 0);
        put32(out, crc); put32(out, static_cast<std::uint32_t>(payload.size()));
        put32(out, static_cast<std::uint32_t>(f.data.size())); put16(out, static_cast<unsigned>(f.name.size()));
        put16(out, 0);
        out.insert(out.end(), f.name.begin(), f.name.end());
        out.insert(out.end(), payload.begin(), payload.end());

        put32(cd, 0x02014b50); put16(cd, 20); put16(cd, 20); put16(cd, 0); put16(cd, method); put16(cd, 0);
        put16(cd, 0); put32(cd, crc); put32(cd, static_cast<std::uint32_t>(payload.size()));
        put32(cd, static_cast<std::uint32_t>(f.data.size())); put16(cd, static_cast<unsigned>(f.name.size()));
        put16(cd, 0); put16(cd, 0); put16(cd, 0); put16(cd, 0); put32(cd, 0); put32(cd, off);
        cd.insert(cd.end(), f.name.begin(), f.name.end());
    }
    const std::uint32_t cdOff = static_cast<std::uint32_t>(out.size());
    out.insert(out.end(), cd.begin(), cd.end());
    put32(out, 0x06054b50); put16(out, 0); put16(out, 0);
    put16(out, static_cast<unsigned>(files.size())); put16(out, static_cast<unsigned>(files.size()));
    put32(out, static_cast<std::uint32_t>(cd.size())); put32(out, cdOff); put16(out, 0);
    return out;
}

inline void writeFile(const std::filesystem::path& p, const std::string& data)
{
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(data.data(), static_cast<std::streamsize>(data.size()));
}

inline void writeFile(const std::filesystem::path& p, const std::vector<std::uint8_t>& data)
{
    writeFile(p, std::string(data.begin(), data.end()));
}

} // namespace hr::test
