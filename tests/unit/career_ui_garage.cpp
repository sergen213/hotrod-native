// Garage-family helpers: paint shop decal list (incl. user-made decals per modding/Decal_Modding.pdf) and the
// paint shop HSV conversions (Paint_HsvToRgb (0x4484c0) / Paint_RgbToHsv (0x4486e0)).
#include <filesystem>
#include <format>
#include <fstream>
#include <unistd.h>

#include <gtest/gtest.h>

#include "career_ui/garage_internal.h"
#include "core/vfs.h"

namespace fs = std::filesystem;
using namespace hr;

TEST(CareerUiGarage, PaintShopDecalsNeedThumbnail)
{
    const fs::path root = fs::temp_directory_path() / std::format("hr_decals_{}", ::getpid());
    fs::create_directories(root / "paintshop" / "CARA_01");
    for (const char* f : {"CandyCoat_carA_Body01.tga", "CandyCoat_carA_Body01_GUI.jpg", "CandyCoat_carA_Body10.tga",
                          "CandyCoat_carA_Body10_GUI.jpg", "NoIcon.tga"})
        std::ofstream(root / "paintshop" / "CARA_01" / f) << "x";
    core::Vfs vfs;
    std::string err;
    vfs.mount(core::openDirectory(root, err));
    ASSERT_TRUE(err.empty()) << err;
    const std::vector<std::string> tgas = {"paintshop/CARA_01/CandyCoat_carA_Body01.tga",
                                           "paintshop/CARA_01/CandyCoat_carA_Body10.tga", "paintshop/CARA_01/NoIcon.tga"};
    const auto d = career_ui::paintShopDecals(vfs, tgas);
    ASSERT_EQ(d.size(), 2u); // the decal without a _GUI icon is skipped
    EXPECT_EQ(d[1].visual, 1);
    EXPECT_EQ(d[1].thumb, "paintshop/CARA_01/CandyCoat_carA_Body10_GUI.jpg");
    EXPECT_EQ(d[1].name, "Paintshop\\CARA_01\\CandyCoat_carA_Body10.tga");
    EXPECT_EQ(career_ui::decalFile(d[1].name), "CandyCoat_carA_Body10.tga");
    fs::remove_all(root);
}

TEST(CareerUiGarage, HsvRoundTrip)
{
    const glm::vec3 c = career_ui::hsvToRgb(179.5f, 0.8f, 0.9f);
    EXPECT_NEAR(c.r, 0.18f, 1e-5f);
    EXPECT_NEAR(c.g, 0.9f, 1e-5f);
    const glm::vec3 h = career_ui::rgbToHsv(c);
    EXPECT_NEAR(h.x, 179.5f, 1e-3f);
    EXPECT_NEAR(h.y, 0.8f, 1e-5f);
    EXPECT_NEAR(h.z, 0.9f, 1e-5f);
    EXPECT_EQ(career_ui::rgbToHsv({0.5f, 0.5f, 0.5f}).x, -1.0f); // grey: tint 1 - (-1/360) in the paint shop
}
