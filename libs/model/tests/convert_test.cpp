// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/convert.hpp>

#include <gtest/gtest.h>

namespace {

using Values = std::vector<std::pair<std::string, std::string>>;

/// Characters that file systems refuse become "_", and trailing points and spaces go.
TEST(Convert, SafeFileName) {
    EXPECT_EQ(label::safe_file_name("AC/DC: Live?"), "AC_DC_ Live_");
    EXPECT_EQ(label::safe_file_name("a<b>c|d*e\"f\\g"), "a_b_c_d_e_f_g");
    EXPECT_EQ(label::safe_file_name("Mr. "), "Mr");
    EXPECT_EQ(label::safe_file_name(""), "_");
    EXPECT_EQ(label::safe_file_name("..."), "_");
    EXPECT_EQ(label::safe_file_name("Björk ♫"), "Björk ♫");
}

/// A pattern reads the fields from a file name.
TEST(Convert, Pattern) {
    auto p = label::FileNamePattern::compile("%artist% - %title%");
    ASSERT_TRUE(p.ok());
    auto v = p.value().match("/music/in/Daft Punk - One More Time");
    ASSERT_TRUE(v.ok());
    EXPECT_EQ(v.value(), (Values{{"ARTIST", "Daft Punk"}, {"TITLE", "One More Time"}}));

    // The first field stops at the first separator. The last field takes the rest.
    v = p.value().match("A - B - C");
    ASSERT_TRUE(v.ok());
    EXPECT_EQ(v.value(), (Values{{"ARTIST", "A"}, {"TITLE", "B - C"}}));

    EXPECT_FALSE(p.value().match("no separator").ok());
}

/// Literal text at the ends, the dummy field, and Windows separators.
TEST(Convert, PatternLiterals) {
    auto p = label::FileNamePattern::compile("(%track%) %dummy% [%title%]");
    ASSERT_TRUE(p.ok());
    auto v = p.value().match("C:\\x\\(07) skip me [Song]");
    ASSERT_TRUE(v.ok());
    EXPECT_EQ(v.value(), (Values{{"TRACK", "07"}, {"TITLE", "Song"}}));
    EXPECT_FALSE(p.value().match("(07) skip me [Song] extra").ok());
    EXPECT_FALSE(p.value().match("07 skip [Song]").ok());
}

/// A pattern with folders reads the folder names.
TEST(Convert, PatternFolders) {
    auto p = label::FileNamePattern::compile("%artist%\\%album%/%track% %title%");
    ASSERT_TRUE(p.ok());
    auto v = p.value().match("/home/me/Music/Air/Moon Safari/01 La Femme d'Argent");
    ASSERT_TRUE(v.ok());
    EXPECT_EQ(v.value(),
              (Values{{"ARTIST", "Air"}, {"ALBUM", "Moon Safari"}, {"TRACK", "01"}, {"TITLE", "La Femme d'Argent"}}));
}

/// Bad patterns fail to compile.
TEST(Convert, PatternErrors) {
    EXPECT_FALSE(label::FileNamePattern::compile("%artist").ok());
    EXPECT_FALSE(label::FileNamePattern::compile("%artist%%title%").ok());
    EXPECT_FALSE(label::FileNamePattern::compile("no fields").ok());
    EXPECT_FALSE(label::FileNamePattern::compile("%% x").ok());
    EXPECT_EQ(label::FileNamePattern::compile("%a% %b%").value().text(), "%a% %b%");
}

}  // namespace
