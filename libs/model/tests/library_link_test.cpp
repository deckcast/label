// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/library_link.hpp>
#include <label/model/session.hpp>

#include "test_files.hpp"

#include <gtest/gtest.h>

#include <fstream>
#include <iterator>

namespace {

namespace fs = std::filesystem;
using label::testing::make_wav;
using label::testing::simple_tags;
using label::testing::TempDir;

/// Opens a library in a SQLite file in a folder.
std::unique_ptr<label::LibraryLink> open_library(const TempDir& dir) {
    dc::db::Config config;
    config.file = dir.path() / "deckcast.sqlite";
    auto link = label::LibraryLink::open(config, "");
    EXPECT_TRUE(link.ok()) << (link.ok() ? "" : link.error().message);
    return link.ok() ? std::move(link).value() : nullptr;
}

/// The name comes from the settings, and to_track copies the tag fields only.
TEST(LibraryLink, NameAndTrack) {
    TempDir dir("lib_name");
    auto link = open_library(dir);
    ASSERT_TRUE(link);
    EXPECT_EQ(link->name(), "deckcast.sqlite");

    dc::tags::FileTags file;
    file.tags = simple_tags("T", "A", "B");
    file.tags.track_number = 4;
    file.tags.replay_gain_album_gain = -3.0;
    file.properties.sample_rate = 48000;
    dc::library::Track base;
    base.id = 7;
    base.rating = 5;
    const auto t = label::to_track("/x/y.flac", file, base);
    EXPECT_EQ(t.id, 7);
    EXPECT_EQ(t.rating, 5);
    EXPECT_EQ(t.title, "T");
    EXPECT_EQ(t.track_number, 4);
    EXPECT_EQ(t.replay_gain_album, -3.0);
    EXPECT_EQ(t.sample_rate, 48000);
    EXPECT_EQ(t.path, fs::path("/x/y.flac"));
}

/// A saved file updates its track, a renamed file moves its track, and a file outside the library changes nothing.
TEST(LibraryLink, SaveAndMove) {
    TempDir dir("lib_sync");
    auto link = open_library(dir);
    ASSERT_TRUE(link);
    const auto in = make_wav(dir.path() / "in.wav", simple_tags("Old", "A"));
    const auto out = make_wav(dir.path() / "out.wav", simple_tags("Other", "A"));
    auto id = link->add(in);
    ASSERT_TRUE(id.ok());
    EXPECT_EQ(link->track_of(in).value(), id.value());
    EXPECT_FALSE(link->track_of(out).value());

    dc::tags::FileTags tags;
    tags.tags = simple_tags("New", "A");
    auto saved = link->file_saved(in, tags);
    ASSERT_TRUE(saved.ok());
    EXPECT_TRUE(saved.value());
    EXPECT_EQ(link->library().find_track(id.value()).value()->title, "New");
    EXPECT_FALSE(link->file_saved(out, tags).value());

    const auto moved_to = dir.path() / "moved.wav";
    fs::rename(in, moved_to);
    auto moved = link->file_moved(in, moved_to);
    ASSERT_TRUE(moved.ok());
    EXPECT_TRUE(moved.value());
    EXPECT_EQ(link->track_of(moved_to).value(), id.value());
    EXPECT_FALSE(link->track_of(in).value());
    EXPECT_FALSE(link->file_moved(out, dir.path() / "nothing.wav").value());
}

/// A session with a library marks its tracks, updates them on save and moves them on rename.
TEST(LibraryLink, Session) {
    TempDir dir("lib_session");
    auto link = open_library(dir);
    ASSERT_TRUE(link);
    make_wav(dir.path() / "a.wav", simple_tags("A", "X"));
    make_wav(dir.path() / "b.wav", simple_tags("B", "X"));
    ASSERT_TRUE(link->add(dir.path() / "a.wav").ok());

    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_EQ(s.size(), 2u);
    EXPECT_FALSE(s.files()[0].in_library);
    s.set_library(link.get());
    EXPECT_TRUE(s.files()[0].in_library);
    EXPECT_FALSE(s.files()[1].in_library);
    EXPECT_EQ(label::FileFields(s.files()[0]).field("_LIBRARY"), "Yes");
    EXPECT_EQ(label::FileFields(s.files()[1]).field("_LIBRARY"), "");

    ASSERT_TRUE(s.set_field({0, 1}, "ALBUM", "Saved Album").ok());
    EXPECT_TRUE(s.save_all().ok());
    auto track = link->library().find_track_by_path(s.files()[0].path);
    ASSERT_TRUE(track.ok() && track.value());
    EXPECT_EQ(track.value()->album, "Saved Album");

    auto name = label::Template::compile("%title% renamed");
    auto renamed = s.rename_from_tags({0}, name.value());
    EXPECT_TRUE(renamed.ok());
    EXPECT_TRUE(link->library().find_track_by_path(dir.path() / "A renamed.wav").value());
    (void)s.undo();
    EXPECT_TRUE(link->library().find_track_by_path(dir.path() / "a.wav").value());

    auto added = s.add_to_library({1});
    EXPECT_TRUE(added.ok());
    EXPECT_EQ(added.done, 1u);
    EXPECT_TRUE(s.files()[1].in_library);
    EXPECT_EQ(link->library().track_count().value(), 2);

    s.set_library(nullptr);
    EXPECT_FALSE(s.files()[0].in_library);
    auto none = s.add_to_library({0});
    EXPECT_EQ(none.errors.size(), 1u);
}

/// An Mp3tag CSV export goes out and comes back into the open files, as one undo step.
TEST(LibraryLink, Mp3tagCsv) {
    TempDir dir("mp3tag_csv");
    auto t = simple_tags("First", "Artist", "Album");
    t.track_number = 1;
    make_wav(dir.path() / "1.wav", t);
    t.title = "Second";
    t.track_number = 2;
    make_wav(dir.path() / "2.wav", t);
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_EQ(s.size(), 2u);

    ASSERT_TRUE(s.set_field({0, 1}, "GENRE", "Jazz").ok());
    const auto csv = dir.path() / "export.csv";
    auto exported = s.export_mp3tag_csv({0, 1}, csv);
    EXPECT_TRUE(exported.ok());
    EXPECT_EQ(exported.done, 2u);
    std::ifstream in(csv, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("Jazz"), std::string::npos);
    EXPECT_NE(text.find("Second"), std::string::npos);

    s.revert({0, 1});
    EXPECT_TRUE(s.files()[0].tags.genre.empty());
    auto imported = s.import_mp3tag_csv(csv);
    EXPECT_TRUE(imported.ok()) << (imported.ok() ? "" : imported.errors[0].error.message);
    EXPECT_EQ(imported.done, 2u);
    EXPECT_EQ(s.files()[1].tags.genre, "Jazz");
    EXPECT_EQ(s.files()[1].tags.title, "Second");
    (void)s.undo();
    EXPECT_TRUE(s.files()[1].tags.genre.empty());

    s.remove({1});
    imported = s.import_mp3tag_csv(csv);
    EXPECT_EQ(imported.errors.size(), 1u);
    EXPECT_EQ(s.import_mp3tag_csv(dir.path() / "missing.csv").errors.size(), 1u);
    EXPECT_EQ(s.export_mp3tag_csv({0}, dir.path() / "no" / "folder.csv").errors.size(), 1u);
}

}  // namespace
