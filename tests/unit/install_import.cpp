// CD import: ZIP member extraction and the ISO9660 directory walk on synthetic inputs; the real CD image when present.
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>
#include <unistd.h>
#include <zlib.h>

#include "core/paths.h"
#include "install/game_import.h"

namespace fs = std::filesystem;
using hr::install::extractZipMember;
using hr::install::importGame;
using hr::install::listIso;

namespace {

using Bytes = std::vector<unsigned char>;

void put16(Bytes& b, std::uint32_t v) { b.insert(b.end(), {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8)}); }
void put32(Bytes& b, std::uint32_t v)
{
    put16(b, v & 0xffff);
    put16(b, v >> 16);
}

struct Member {
    std::string name, data;
    bool deflate;
};

// Minimal ZIP writer: local headers, central directory, end record.
Bytes makeZip(const std::vector<Member>& members, bool breakCrc = false)
{
    Bytes out, cd;
    for (const auto& m : members) {
        Bytes payload(m.data.begin(), m.data.end());
        if (m.deflate) {
            z_stream zs{};
            deflateInit2(&zs, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            payload.resize(deflateBound(&zs, m.data.size()));
            zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(m.data.data()));
            zs.avail_in = static_cast<uInt>(m.data.size());
            zs.next_out = payload.data();
            zs.avail_out = static_cast<uInt>(payload.size());
            deflate(&zs, Z_FINISH);
            payload.resize(zs.total_out);
            deflateEnd(&zs);
        }
        std::uint32_t crc = static_cast<std::uint32_t>(
            crc32(0, reinterpret_cast<const Bytef*>(m.data.data()), static_cast<uInt>(m.data.size())));
        if (breakCrc) crc ^= 1;
        const auto offset = static_cast<std::uint32_t>(out.size());
        const std::uint32_t method = m.deflate ? 8 : 0;
        put32(out, 0x04034b50);
        put16(out, 20), put16(out, 0), put16(out, method), put32(out, 0);
        put32(out, crc), put32(out, static_cast<std::uint32_t>(payload.size())), put32(out, static_cast<std::uint32_t>(m.data.size()));
        put16(out, static_cast<std::uint32_t>(m.name.size())), put16(out, 0);
        out.insert(out.end(), m.name.begin(), m.name.end());
        out.insert(out.end(), payload.begin(), payload.end());
        put32(cd, 0x02014b50);
        put16(cd, 20), put16(cd, 20), put16(cd, 0), put16(cd, method), put32(cd, 0);
        put32(cd, crc), put32(cd, static_cast<std::uint32_t>(payload.size())), put32(cd, static_cast<std::uint32_t>(m.data.size()));
        put16(cd, static_cast<std::uint32_t>(m.name.size())), put16(cd, 0), put16(cd, 0), put16(cd, 0), put16(cd, 0);
        put32(cd, 0), put32(cd, offset);
        cd.insert(cd.end(), m.name.begin(), m.name.end());
    }
    const auto cdOff = static_cast<std::uint32_t>(out.size());
    out.insert(out.end(), cd.begin(), cd.end());
    put32(out, 0x06054b50);
    put16(out, 0), put16(out, 0), put16(out, static_cast<std::uint32_t>(members.size())),
        put16(out, static_cast<std::uint32_t>(members.size()));
    put32(out, static_cast<std::uint32_t>(cd.size())), put32(out, cdOff), put16(out, 0);
    return out;
}

constexpr std::size_t kSector = 2048;

// ISO9660 directory record (both-endian fields written little-endian + big-endian).
void dirRecord(Bytes& img, std::size_t at, std::uint32_t extent, std::uint32_t size, bool dir, const std::string& name)
{
    const std::size_t len = 33 + name.size() + (name.size() % 2 == 0 ? 1 : 0);
    img[at] = static_cast<unsigned char>(len);
    for (int i = 0; i < 4; ++i) {
        img[at + 2 + i] = static_cast<unsigned char>(extent >> (8 * i));
        img[at + 9 - i] = static_cast<unsigned char>(extent >> (8 * i));
        img[at + 10 + i] = static_cast<unsigned char>(size >> (8 * i));
        img[at + 17 - i] = static_cast<unsigned char>(size >> (8 * i));
    }
    img[at + 25] = dir ? 2 : 0;
    img[at + 32] = static_cast<unsigned char>(name.size());
    std::copy(name.begin(), name.end(), img.begin() + static_cast<std::ptrdiff_t>(at + 33));
}

std::size_t recordLen(const std::string& name) { return 33 + name.size() + (name.size() % 2 == 0 ? 1 : 0); }

// Sectors: 16 PVD, 17 terminator, 18 root dir, 19 SUB dir, 20 DATA1.HDR, 21 SUB/FILE.TXT.
Bytes makeIso()
{
    Bytes img(22 * kSector, 0);
    const auto vd = [&](std::size_t s, unsigned char type) {
        img[s * kSector] = type;
        std::copy_n("CD001\1", 6, img.begin() + static_cast<std::ptrdiff_t>(s * kSector + 1));
    };
    vd(16, 1);
    vd(17, 255);
    img[16 * kSector + 128] = 0x00, img[16 * kSector + 129] = 0x08; // block size 2048
    dirRecord(img, 16 * kSector + 156, 18, kSector, true, std::string(1, '\0'));
    std::size_t p = 18 * kSector;
    for (const auto& [name, ext, size, dir] :
         std::vector<std::tuple<std::string, std::uint32_t, std::uint32_t, bool>>{
             {std::string(1, '\0'), 18, kSector, true}, {std::string(1, '\1'), 18, kSector, true},
             {"DATA1.HDR;1", 20, 5, false}, {"SUB", 19, kSector, true}}) {
        dirRecord(img, p, ext, size, dir, name);
        p += recordLen(name);
    }
    p = 19 * kSector;
    for (const auto& [name, ext, size, dir] : std::vector<std::tuple<std::string, std::uint32_t, std::uint32_t, bool>>{
             {std::string(1, '\0'), 19, kSector, true}, {std::string(1, '\1'), 18, kSector, true},
             {"FILE.TXT;1", 21, 3, false}}) {
        dirRecord(img, p, ext, size, dir, name);
        p += recordLen(name);
    }
    std::copy_n("hello", 5, img.begin() + 20 * kSector);
    std::copy_n("abc", 3, img.begin() + 21 * kSector);
    return img;
}

class InstallImport : public ::testing::Test {
protected:
    fs::path dir = fs::temp_directory_path() / ("hr_install_test_" + std::to_string(::getpid()));
    void SetUp() override { fs::create_directories(dir); }
    void TearDown() override { fs::remove_all(dir); }
    fs::path write(const std::string& name, const Bytes& b)
    {
        const fs::path p = dir / name;
        std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
        return p;
    }
    static std::string read(const fs::path& p)
    {
        std::ifstream f(p, std::ios::binary);
        return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    }
};

} // namespace

TEST_F(InstallImport, ZipExtractsDeflatedAndStoredMembers)
{
    std::string big(300000, '\0');
    for (std::size_t i = 0; i < big.size(); ++i) big[i] = static_cast<char>((i * 7919) % 251);
    const fs::path zip = write("a.zip", makeZip({{"readme.txt", "x", false}, {"CD/Game.ISO", big, true}}));
    std::string err;
    const auto name = extractZipMember(zip, ".iso", dir / "out.iso", err);
    ASSERT_TRUE(name) << err;
    EXPECT_EQ(*name, "CD/Game.ISO");
    EXPECT_EQ(read(dir / "out.iso"), big);

    const fs::path stored = write("b.zip", makeZip({{"x.iso", "stored data", false}}));
    ASSERT_TRUE(extractZipMember(stored, ".iso", dir / "s.iso", err)) << err;
    EXPECT_EQ(read(dir / "s.iso"), "stored data");
}

TEST_F(InstallImport, ZipRejectsMissingMemberAndBadCrc)
{
    std::string err;
    EXPECT_FALSE(extractZipMember(write("n.zip", makeZip({{"a.txt", "x", true}})), ".iso", dir / "o", err));
    EXPECT_NE(err.find("No .iso"), std::string::npos) << err;
    EXPECT_FALSE(extractZipMember(write("c.zip", makeZip({{"a.iso", "payload", true}}, true)), ".iso", dir / "o", err));
    EXPECT_NE(err.find("CRC"), std::string::npos) << err;
    EXPECT_FALSE(extractZipMember(write("junk.zip", Bytes(100, 7)), ".iso", dir / "o", err));
}

TEST_F(InstallImport, IsoListsFilesRecursively)
{
    const Bytes img = makeIso();
    std::string err;
    const auto files = listIso(write("cd.iso", img), err);
    ASSERT_TRUE(files) << err;
    ASSERT_EQ(files->size(), 2u);
    std::map<std::string, std::pair<std::uint64_t, std::uint64_t>> m;
    for (const auto& f : *files) m[f.path] = {f.offset, f.size};
    EXPECT_EQ(m["DATA1.HDR"], std::make_pair(std::uint64_t{20 * kSector}, std::uint64_t{5}));
    EXPECT_EQ(m["SUB/FILE.TXT"], std::make_pair(std::uint64_t{21 * kSector}, std::uint64_t{3}));

    EXPECT_FALSE(listIso(write("short.iso", Bytes(img.begin(), img.begin() + 20 * kSector)), err)); // DATA1.HDR cut off
    EXPECT_FALSE(listIso(write("zero.iso", Bytes(40 * kSector, 0)), err));
}

TEST_F(InstallImport, RejectsNonCdSources)
{
    EXPECT_FALSE(importGame(write("notes.txt", Bytes{1}), dir / "g").ok);
    const auto r = importGame(write("cd.iso", makeIso()), dir / "g"); // has DATA1.HDR but no InstallShield data
    EXPECT_FALSE(r.ok);
    EXPECT_FALSE(fs::exists(dir / "g")) << "a dest folder created by a failed import is removed";
}

// The CD image as distributed online: $HR_CD_IMAGE, else the zip in the repository root (gitignored).
TEST(InstallImportData, ImportsTheRetailCdImage)
{
    fs::path src;
    if (const char* e = std::getenv("HR_CD_IMAGE"); e && *e) src = e;
    else src = fs::path(HR_TEST_DATA_DIR).parent_path().parent_path() / "Hot-Rod-American-Street-Drag_Win_EN_ISO-Version.zip";
    if (!fs::exists(src)) GTEST_SKIP() << "no CD image (" << src << ")";
    const fs::path dest = fs::temp_directory_path() / ("hr_install_data_" + std::to_string(::getpid()));
    fs::remove_all(dest);
    const auto res = importGame(src, dest);
    ASSERT_TRUE(res.ok) << res.error;
    EXPECT_EQ(res.files, 692u);
    const auto report = hr::core::validateGameDir(dest, true);
    EXPECT_TRUE(report.ok) << report.text();
    EXPECT_TRUE(report.warnings.empty()) << report.text(); // includes the retail resource.rod CRC check
    for (const char* p : {"HotRod.exe", "cfg/gameoptions.ini", "Images", "ogg", "videos/title.avi", "menu/magazine",
                          "paintshop", "Hot Rod manual.pdf"})
        EXPECT_TRUE(fs::exists(dest / p)) << p;
    EXPECT_FALSE(fs::exists(dest / ".hotrod-import-tmp"));
    fs::remove_all(dest);
}
