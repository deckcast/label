// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/types.hpp>

#include "text.hpp"

#include <gtest/gtest.h>

using dc::usize;

namespace {

/// Trim removes white space at both ends only.
TEST(Text, Trim) {
    EXPECT_EQ(label::trim("  a b \t\n"), "a b");
    EXPECT_EQ(label::trim(""), "");
    EXPECT_EQ(label::trim("   "), "");
}

/// Decimal numbers use a point and reject other characters.
TEST(Text, ParseDecimal) {
    EXPECT_DOUBLE_EQ(*label::parse_decimal("-6.5"), -6.5);
    EXPECT_DOUBLE_EQ(*label::parse_decimal("128"), 128.0);
    EXPECT_DOUBLE_EQ(*label::parse_decimal("+0.25"), 0.25);
    EXPECT_FALSE(label::parse_decimal("1,5"));
    EXPECT_FALSE(label::parse_decimal("abc"));
    EXPECT_FALSE(label::parse_decimal("-"));
    EXPECT_FALSE(label::parse_decimal(""));
}

/// Case mapping works for ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic.
TEST(Text, CaseMapping) {
    EXPECT_EQ(label::to_upper("björk"), "BJÖRK");
    EXPECT_EQ(label::to_lower("ÉLAN"), "élan");
    EXPECT_EQ(label::to_upper("łódź"), "ŁÓDŹ");
    EXPECT_EQ(label::to_lower("ŁÓDŹ"), "łódź");
    EXPECT_EQ(label::to_upper("αβγ"), "ΑΒΓ");
    EXPECT_EQ(label::to_lower("ПРИВЕТ"), "привет");
    EXPECT_EQ(label::to_upper("♫ x"), "♫ X");
}

/// Title case starts each word with a capital letter.
TEST(Text, TitleCase) {
    EXPECT_EQ(label::to_title_case("the BEST of (live) rock-n-roll"), "The Best Of (Live) Rock-N-Roll");
    EXPECT_EQ(label::to_title_case("don't stop"), "Don't Stop");
    EXPECT_EQ(label::to_title_case("élan vital"), "Élan Vital");
}

/// Code point counts and offsets do not split UTF-8 sequences.
TEST(Text, CodePoints) {
    EXPECT_EQ(label::code_point_count("aé♫"), 3u);
    EXPECT_EQ(label::byte_offset_of("aé♫", 2), 3u);
    EXPECT_EQ(label::byte_offset_of("aé♫", 9), 6u);
    usize offset = 0;
    EXPECT_EQ(label::next_code_point("\xff", offset), U'�');
    EXPECT_EQ(offset, 1u);
}

}  // namespace
