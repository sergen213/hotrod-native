// hr_media exists only when FFmpeg was found (HR_HAVE_MEDIA comes from the hr_media target).
#include <gtest/gtest.h>
#ifdef HR_HAVE_MEDIA

#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "media/video.h"

TEST(MediaVideo, TitleAviDecodesFirstFrames)
{
    auto dir = hr::test::gameDir();
    if (!dir) GTEST_SKIP() << "original game data not found";
    hr::core::Vfs vfs;
    std::string err;
    ASSERT_TRUE(hr::core::mountGameVfs(vfs, *dir, {}, err)) << err;
    auto bytes = vfs.read("videos/title.avi");
    if (!bytes) GTEST_SKIP() << "videos/title.avi not installed";
    hr::media::VideoDecoder dec;
    ASSERT_TRUE(dec.open(std::move(*bytes), err)) << err;
    EXPECT_EQ(dec.width(), 320);
    EXPECT_EQ(dec.height(), 240);
    EXPECT_NEAR(dec.fps(), 29.97, 0.01);
    EXPECT_NEAR(dec.duration(), 54.3, 0.2);
    hr::media::VideoFrame f;
    double last = -1;
    bool nonBlack = false;
    for (int i = 0; i < 60; ++i) {
        ASSERT_TRUE(dec.next(f)) << i;
        ASSERT_EQ(f.rgba.size(), 320u * 240u * 4u);
        EXPECT_GT(f.time, last);
        last = f.time;
        for (std::size_t p = 0; p < f.rgba.size(); p += 4) {
            EXPECT_EQ(f.rgba[p + 3], 255);
            nonBlack |= f.rgba[p] + f.rgba[p + 1] + f.rgba[p + 2] > 60;
            if (nonBlack) break;
        }
    }
    EXPECT_NEAR(last, 59 / 29.97, 0.05);
    EXPECT_TRUE(nonBlack);
}

#endif
