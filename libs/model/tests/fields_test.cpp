// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/types.hpp>

#include <label/model/fields.hpp>

#include <gtest/gtest.h>

#include <algorithm>

using dc::usize;

namespace {

using dc::tags::TrackTags;

/// The standard list starts with the main fields and holds no duplicates.
TEST(Fields, StandardList) {
    const auto fields = label::standard_fields();
    ASSERT_GE(fields.size(), 10u);
    EXPECT_EQ(fields[0], "TITLE");
    EXPECT_EQ(fields[1], "ARTIST");
    for (usize i = 0; i < fields.size(); ++i) {
        EXPECT_EQ(std::count(fields.begin(), fields.end(), fields[i]), 1) << fields[i];
        EXPECT_TRUE(label::is_standard_field(fields[i]));
    }
    EXPECT_FALSE(label::is_standard_field("MOOD"));
}

/// Names are upper case and aliases map to one name.
TEST(Fields, CanonicalNames) {
    EXPECT_EQ(label::canonical_field("title"), "TITLE");
    EXPECT_EQ(label::canonical_field(" tracknumber "), "TRACK");
    EXPECT_EQ(label::canonical_field("Publisher"), "LABEL");
    EXPECT_EQ(label::canonical_field("key"), "INITIALKEY");
    EXPECT_EQ(label::canonical_field("mood"), "MOOD");
}

/// Text fields read and write their member.
TEST(Fields, TextFields) {
    TrackTags t;
    ASSERT_TRUE(label::set_field(t, "Title", "Song").ok());
    ASSERT_TRUE(label::set_field(t, "albumartist", "Various").ok());
    ASSERT_TRUE(label::set_field(t, "publisher", "Indie").ok());
    EXPECT_EQ(t.title, "Song");
    EXPECT_EQ(t.album_artist, "Various");
    EXPECT_EQ(t.label, "Indie");
    EXPECT_EQ(label::get_field(t, "TITLE"), "Song");
    ASSERT_TRUE(label::set_field(t, "TITLE", "").ok());
    EXPECT_TRUE(t.title.empty());
}

/// TRACK and DISCNUMBER hold the number and the total.
TEST(Fields, Positions) {
    TrackTags t;
    ASSERT_TRUE(label::set_field(t, "TRACK", "3/12").ok());
    EXPECT_EQ(t.track_number, 3);
    EXPECT_EQ(t.track_total, 12);
    EXPECT_EQ(label::get_field(t, "TRACK"), "3/12");
    EXPECT_EQ(label::get_field(t, "TRACKTOTAL"), "12");
    ASSERT_TRUE(label::set_field(t, "TRACK", "4").ok());
    EXPECT_EQ(label::get_field(t, "TRACK"), "4");
    ASSERT_TRUE(label::set_field(t, "DISCNUMBER", " 1 / 2 ").ok());
    EXPECT_EQ(label::get_field(t, "DISCNUMBER"), "1/2");
    ASSERT_TRUE(label::set_field(t, "TRACK", "").ok());
    EXPECT_FALSE(t.track_number);
    EXPECT_FALSE(label::set_field(t, "TRACK", "three").ok());
    EXPECT_FALSE(label::set_field(t, "TRACK", "-1").ok());
}

/// YEAR reads the year of the date and sets the date.
TEST(Fields, Year) {
    TrackTags t;
    t.date = "1999-04-01";
    EXPECT_EQ(label::get_field(t, "YEAR"), "1999");
    EXPECT_EQ(label::get_field(t, "DATE"), "1999-04-01");
    ASSERT_TRUE(label::set_field(t, "YEAR", "2001").ok());
    EXPECT_EQ(t.date, "2001");
}

/// Numbers use a point and a fixed number of decimals in all locales.
TEST(Fields, Numbers) {
    TrackTags t;
    ASSERT_TRUE(label::set_field(t, "BPM", "128").ok());
    EXPECT_EQ(label::get_field(t, "BPM"), "128");
    ASSERT_TRUE(label::set_field(t, "BPM", "127.5").ok());
    EXPECT_EQ(label::get_field(t, "BPM"), "127.5");
    ASSERT_TRUE(label::set_field(t, "REPLAYGAIN_TRACK_GAIN", "-6.5 dB").ok());
    EXPECT_EQ(label::get_field(t, "REPLAYGAIN_TRACK_GAIN"), "-6.50 dB");
    ASSERT_TRUE(label::set_field(t, "REPLAYGAIN_TRACK_PEAK", "0.988").ok());
    EXPECT_EQ(label::get_field(t, "REPLAYGAIN_TRACK_PEAK"), "0.988000");
    ASSERT_TRUE(label::set_field(t, "REPLAYGAIN_ALBUM_GAIN", "0.004").ok());
    EXPECT_EQ(label::get_field(t, "REPLAYGAIN_ALBUM_GAIN"), "0.00 dB");
    EXPECT_FALSE(label::set_field(t, "BPM", "fast").ok());
    EXPECT_DOUBLE_EQ(*t.bpm, 127.5);
}

/// Other names go to the extra fields and replace all values of the name.
TEST(Fields, ExtraFields) {
    TrackTags t;
    t.extra = {{"MOOD", "Happy"}, {"MOOD", "Calm"}, {"STYLE", "House"}};
    EXPECT_EQ(label::get_field(t, "mood"), "Happy; Calm");
    ASSERT_TRUE(label::set_field(t, "Mood", "Dark").ok());
    EXPECT_EQ(label::get_field(t, "MOOD"), "Dark");
    EXPECT_EQ(label::get_field(t, "STYLE"), "House");
    ASSERT_TRUE(label::set_field(t, "STYLE", "").ok());
    EXPECT_EQ(t.extra.size(), 1u);
    EXPECT_FALSE(label::set_field(t, "  ", "x").ok());
}

}  // namespace
