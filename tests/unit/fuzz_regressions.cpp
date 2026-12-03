// Synthetic reproducers of findings from the libFuzzer harnesses (tools/fuzz). No game bytes.
#include <algorithm>
#include <cstring>

#include <gtest/gtest.h>

#include "core/image.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "formats/db.h"
#include "formats/level.h"
#include "save/settings_cfg.h"

using namespace hr;

namespace {

void put32(std::vector<std::uint8_t>& v, std::size_t off, std::uint32_t x)
{
    for (int i = 0; i < 4; ++i) v[off + std::size_t(i)] = static_cast<std::uint8_t>(x >> (8 * i));
}

} // namespace

// A 65535x65535 header on a tiny file used to allocate ~17 GB before noticing the data is missing.
TEST(FuzzRegression, TgaHugeHeaderIsRejectedBeforeAllocating)
{
    for (std::uint8_t type : {2, 10}) { // raw and RLE truecolour
        std::vector<std::uint8_t> tga(18 + 64, 0x7f);
        std::fill_n(tga.begin(), 18, 0);
        tga[2] = type;
        tga[12] = tga[13] = tga[14] = tga[15] = 0xff;
        tga[16] = 32;
        std::string err;
        EXPECT_FALSE(core::decodeTga(tga, err)) << int(type);
        EXPECT_NE(err.find("truncated"), std::string::npos) << err;
    }
}

// A directory entry declaring a 4 GB deflate size for a few compressed bytes is corrupt, not an allocation.
TEST(FuzzRegression, ZipDeclaredSizeBeyondDeflateLimitIsRejected)
{
    auto zip = test::makeZip({{"a.txt", std::string(100, 'x')}});
    static constexpr std::uint8_t kCentral[4] = {0x50, 0x4b, 0x01, 0x02};
    const auto cd = std::search(zip.begin(), zip.end(), std::begin(kCentral), std::end(kCentral));
    ASSERT_NE(cd, zip.end());
    put32(zip, std::size_t(cd - zip.begin()) + 24, 0xfffffff0u);
    const auto dir = test::tempDir("fuzz_zip");
    test::writeFile(dir / "big.rod", zip);
    std::string err;
    auto a = core::openRodArchive(dir / "big.rod", err);
    ASSERT_TRUE(a) << err;
    const auto v = core::verifyRodArchive(*a);
    ASSERT_EQ(v.size(), 1u);
    EXPECT_FALSE(v[0].ok);
    EXPECT_NE(v[0].error.find("deflate limit"), std::string::npos) << v[0].error;
    a.reset(); // Windows cannot delete an open file
    std::filesystem::remove_all(dir);
}

// Compound file whose FAT count exceeds the sectors in the file (used to loop/allocate unboundedly), and one
// whose directory chain loops onto itself.
TEST(FuzzRegression, CompoundFileCountsAndLoopsAreBounded)
{
    std::vector<std::uint8_t> f(512 * 3, 0);
    static constexpr std::uint8_t kMagic[8] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
    std::memcpy(f.data(), kMagic, 8);
    f[0x1e] = 9; // 512-byte sectors
    f[0x20] = 6;
    std::fill(f.begin() + 0x4c, f.begin() + 512, 0xff); // DIFAT free
    put32(f, 0x2c, 0xffffff00u); // nFat
    std::string err;
    EXPECT_FALSE(formats::db::parseCompoundFile(f, err));
    EXPECT_NE(err.find("exceeds file"), std::string::npos) << err;

    put32(f, 0x2c, 1);   // one FAT sector: sector 0
    put32(f, 0x4c, 0);
    put32(f, 0x30, 1);   // directory starts at sector 1 ...
    put32(f, 0x44, 0xfffffffeu);
    put32(f, 512 + 4, 1); // ... whose FAT entry points to itself
    EXPECT_FALSE(formats::db::parseCompoundFile(f, err));
}

// SETTINGS.CFG of size 0: memcpy from a null pointer was UB.
TEST(FuzzRegression, EmptySettingsKeepsDefaults)
{
    auto o = save::GameOptions::defaults();
    const auto before = o.bytes();
    o.fromBytes(nullptr, 0);
    EXPECT_EQ(o.bytes(), before);
}

// Ledgetree whose inner node's right child is its own left child (a DAG): every level of such sharing
// doubled the walk (exponential time) and duplicated triangles; a tree never reaches a node twice.
TEST(FuzzRegression, CompactSurfaceSharedLedgetreeNodeIsRejected)
{
    std::vector<std::uint8_t> b(48 + 32 + 64 + 56, 0);
    auto put = [&](std::size_t off, std::uint32_t v) { put32(b, off, v); };
    const std::uint32_t ledge = 48, root = 144, leaf = root + 28;
    put(ledge, 80 - ledge);                   // point offset
    b[ledge + 12] = 1;                        // one triangle (0,1,2)
    put(ledge + 20, 0x00010000u);
    put(ledge + 24, 0x00020001u);
    put(ledge + 28, 0x00030002u);
    put(root, 28);                            // inner node: right child == left child (root + 28)
    put(leaf, 0);                             // terminal
    put(leaf + 4, static_cast<std::uint32_t>(std::int32_t(ledge) - std::int32_t(leaf)));
    put(28, static_cast<std::uint32_t>(b.size()) << 8);
    put(32, root);
    std::string err;
    EXPECT_FALSE(formats::level::parseCompactSurface(b, err));
    EXPECT_NE(err.find("twice"), std::string::npos) << err;
    put(root, 0); // same bytes as a plain leaf root: valid
    put(root + 4, static_cast<std::uint32_t>(std::int32_t(ledge) - std::int32_t(root)));
    auto ok = formats::level::parseCompactSurface(b, err);
    ASSERT_TRUE(ok) << err;
    EXPECT_EQ(ok->triangles.size(), 1u);
}
