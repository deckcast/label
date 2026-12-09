// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/app/file_table.hpp>

#include "test_files.hpp"

#include <gtest/gtest.h>

namespace {

using label::testing::make_wav;
using label::testing::simple_tags;
using label::testing::TempDir;

/// Makes a session with three files whose tracks and titles sort in different orders.
void fill(label::Session& s, const TempDir& dir) {
    auto t = simple_tags("Banana", "X");
    t.track_number = 10;
    make_wav(dir.path() / "1.wav", t);
    t = simple_tags("apple", "Y");
    t.track_number = 9;
    make_wav(dir.path() / "2.wav", t);
    t = simple_tags("Cherry", "Z");
    make_wav(dir.path() / "3.wav", t);
    (void)s.add({dir.path()});
}

/// The cells come from the column formats, and a changed file gets a mark and a color.
TEST(FileTable, Cells) {
    TempDir dir("table_cells");
    label::Session s;
    fill(s, dir);
    label::app::FileTableModel model(s, label::app::default_columns());
    model.set_dirty_color(dc::ui::Color{1, 0, 0, 1});
    ASSERT_EQ(model.row_count(), 3u);
    EXPECT_EQ(model.cell(0, 0), "1.wav");
    EXPECT_EQ(model.cell(0, 1), "Banana");
    EXPECT_EQ(model.cell(0, 4), "10");
    EXPECT_EQ(model.cell(0, 7), "0:00");
    EXPECT_EQ(model.cell(9, 0), "");
    EXPECT_FALSE(model.cell_color(0, 0));

    ASSERT_TRUE(s.set_field({0}, "TITLE", "Changed").ok());
    EXPECT_EQ(model.cell(0, 0), "* 1.wav");
    EXPECT_TRUE(model.cell_color(0, 0));
    EXPECT_FALSE(model.cell_color(0, 1));
    EXPECT_EQ(model.table_columns().size(), label::app::default_columns().size());
}

/// Text sorts without case, numbers sort by value, and empty numbers go last.
TEST(FileTable, Sort) {
    TempDir dir("table_sort");
    label::Session s;
    fill(s, dir);
    label::app::FileTableModel model(s, label::app::default_columns());
    model.sort(1, true);
    EXPECT_EQ(model.cell(0, 1), "apple");
    EXPECT_EQ(model.cell(2, 1), "Cherry");
    EXPECT_EQ(model.file_of_row(0), 1u);
    EXPECT_EQ(model.row_of_file(1), 0u);
    model.sort(4, true);
    EXPECT_EQ(model.cell(0, 4), "9");
    EXPECT_EQ(model.cell(1, 4), "10");
    EXPECT_EQ(model.cell(2, 4), "");
    model.sort(1, false);
    EXPECT_EQ(model.cell(0, 1), "Cherry");
    EXPECT_FALSE(model.row_of_file(7));
}

/// New files come at the end of the sorted rows, and a bad format shows "?".
TEST(FileTable, RefreshAndBadFormat) {
    TempDir dir("table_refresh");
    label::Session s;
    fill(s, dir);
    label::app::FileTableModel model(s, {{"Bad", "%title", 100, 0, false}, {"Title", "%title%", 100, 0, false}});
    model.sort(1, false);
    make_wav(dir.path() / "0.wav", simple_tags("Aardvark", "Q"));
    (void)s.add({dir.path() / "0.wav"});
    model.refresh();
    ASSERT_EQ(model.row_count(), 4u);
    EXPECT_EQ(model.cell(3, 1), "Aardvark");
    EXPECT_EQ(model.cell(0, 0), "?");
}

}  // namespace
