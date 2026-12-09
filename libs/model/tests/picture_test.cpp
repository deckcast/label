// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/picture.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <initializer_list>
#include <vector>

namespace {

/// Makes bytes from numbers.
std::vector<std::byte> bytes(std::initializer_list<int> values) {
    std::vector<std::byte> out;
    for (int v : values) {
        out.push_back(static_cast<std::byte>(v));
    }
    return out;
}

/// The PNG size comes from the IHDR chunk.
TEST(Picture, Png) {
    auto d = bytes({0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0,    13,
                    'I',  'H', 'D', 'R', 0,    0,    1,    0xf4, 0, 0, 0x01, 0x2c});
    auto info = label::inspect_picture(d);
    ASSERT_TRUE(info);
    EXPECT_EQ(info->format, "PNG");
    EXPECT_EQ(info->width, 500);
    EXPECT_EQ(info->height, 300);
}

/// The JPEG size comes from the start-of-frame segment after the other segments.
TEST(Picture, Jpeg) {
    auto d = bytes({0xff, 0xd8, 0xff, 0xe0, 0x00, 0x04, 0x00, 0x00,  // APP0 with 2 bytes of data
                    0xff, 0xc0, 0x00, 0x11, 0x08, 0x02, 0x58, 0x03, 0x20, 0x03});
    auto info = label::inspect_picture(d);
    ASSERT_TRUE(info);
    EXPECT_EQ(info->format, "JPEG");
    EXPECT_EQ(info->width, 800);
    EXPECT_EQ(info->height, 600);
}

/// GIF and BMP sizes are little-endian.
TEST(Picture, GifAndBmp) {
    auto gif = bytes({'G', 'I', 'F', '8', '9', 'a', 0x10, 0x00, 0x20, 0x00});
    auto info = label::inspect_picture(gif);
    ASSERT_TRUE(info);
    EXPECT_EQ(info->format, "GIF");
    EXPECT_EQ(info->width, 16);
    EXPECT_EQ(info->height, 32);

    std::vector<std::byte> bmp(26, std::byte{0});
    bmp[0] = std::byte{'B'};
    bmp[1] = std::byte{'M'};
    bmp[18] = std::byte{64};
    bmp[22] = std::byte{48};
    info = label::inspect_picture(bmp);
    ASSERT_TRUE(info);
    EXPECT_EQ(info->width, 64);
    EXPECT_EQ(info->height, 48);
}

/// Unknown and short data give no value or no size, and never read past the end.
TEST(Picture, UnknownAndShort) {
    EXPECT_FALSE(label::inspect_picture(bytes({1, 2, 3})));
    EXPECT_FALSE(label::inspect_picture({}));
    auto info = label::inspect_picture(bytes({0xff, 0xd8, 0xff, 0xc0}));
    ASSERT_TRUE(info);
    EXPECT_EQ(info->width, 0);
}

/// The description gives the format, the size and the bytes.
TEST(Picture, Describe) {
    std::vector<std::byte> d = bytes(
        {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 1, 0xf4, 0, 0, 1, 0xf4});
    d.resize(48 * 1024);
    EXPECT_EQ(label::describe_picture(d), "PNG, 500 x 500, 48 KB");
    EXPECT_EQ(label::describe_picture(bytes({1})), "Unknown format, 0 KB");
}

}  // namespace
