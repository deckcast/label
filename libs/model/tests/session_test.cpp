// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/types.hpp>

#include <label/model/session.hpp>

#include "test_files.hpp"

#include <gtest/gtest.h>

#include <fstream>

using dc::usize;

namespace {

namespace fs = std::filesystem;
using label::testing::make_wav;
using label::testing::simple_tags;
using label::testing::TempDir;

/// Makes a folder with three tagged files, one in a subfolder, and a text file.
void make_album(const fs::path& dir) {
    make_wav(dir / "b.wav", simple_tags("Second", "Artist"));
    make_wav(dir / "A.wav", simple_tags("First", "Artist"));
    make_wav(dir / "sub" / "c.wav", simple_tags("Third", "Other"));
    std::ofstream(dir / "notes.txt") << "not audio";
}

/// Gives the indices 0 to n-1.
std::vector<usize> all(const label::Session& s) {
    std::vector<usize> v(s.size());
    for (usize i = 0; i < v.size(); ++i) {
        v[i] = i;
    }
    return v;
}

/// A folder adds its audio files and its subfolders, sorted without case. Duplicates are skipped.
TEST(Session, AddFolder) {
    TempDir dir("add");
    make_album(dir.path());
    label::Session s;
    auto report = s.add({dir.path()}, {.recursive = true, .threads = 2});
    EXPECT_TRUE(report.ok());
    ASSERT_EQ(report.done, 3u);
    EXPECT_EQ(s.files()[0].path.filename(), "A.wav");
    EXPECT_EQ(s.files()[1].path.filename(), "b.wav");
    EXPECT_EQ(s.files()[2].path.filename(), "c.wav");
    EXPECT_EQ(s.files()[0].tags.title, "First");
    EXPECT_GT(s.files()[0].size_bytes, 0u);
    EXPECT_EQ(s.files()[0].original.properties.sample_rate, 44100);
    EXPECT_FALSE(s.files()[0].dirty());

    report = s.add({dir.path(), dir.path() / "b.wav"});
    EXPECT_EQ(report.done, 0u);
    EXPECT_EQ(s.size(), 3u);
}

/// Without recursion, subfolders are skipped. Missing paths and unknown types are reported.
TEST(Session, AddErrors) {
    TempDir dir("adderr");
    make_album(dir.path());
    label::Session s;
    auto report = s.add({dir.path(), dir.path() / "missing.mp3", dir.path() / "notes.txt"}, {.recursive = false});
    EXPECT_EQ(report.done, 2u);
    ASSERT_EQ(report.errors.size(), 2u);
    EXPECT_EQ(report.errors[0].error.code, dc::ErrorCode::not_found);
    EXPECT_EQ(report.errors[1].error.code, dc::ErrorCode::unsupported);
}

/// A damaged file with a known extension is reported, and the others are added.
TEST(Session, AddDamagedFile) {
    TempDir dir("damaged");
    make_wav(dir.path() / "good.wav", simple_tags("Good", "X"));
    std::ofstream(dir.path() / "bad.flac") << "this is not a flac file";
    label::Session s;
    auto report = s.add({dir.path()});
    EXPECT_EQ(report.done, 1u);
    ASSERT_EQ(report.errors.size(), 1u);
    EXPECT_EQ(report.errors[0].path.filename(), "bad.flac");
}

/// Merged values tell when the selected files differ.
TEST(Session, Merged) {
    TempDir dir("merged");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    auto artist = s.merged({0, 1}, "ARTIST");
    EXPECT_FALSE(artist.differs);
    EXPECT_EQ(artist.value, "Artist");
    auto all_artists = s.merged(all(s), "artist");
    EXPECT_TRUE(all_artists.differs);
    EXPECT_TRUE(all_artists.value.empty());
    EXPECT_EQ(all_artists.values, (std::vector<std::string>{"Artist", "Other"}));
    auto genre = s.merged(all(s), "GENRE");
    EXPECT_FALSE(genre.differs);
    EXPECT_TRUE(genre.values.empty());
    EXPECT_FALSE(s.merged({99}, "TITLE").differs);
}

/// Edits are pending until save. Undo and redo move between the steps.
TEST(Session, EditUndoRedo) {
    TempDir dir("undo");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_TRUE(s.set_field({0, 1}, "ALBUM", "New Album").ok());
    EXPECT_EQ(s.dirty_count(), 2u);
    ASSERT_TRUE(s.set_fields({0}, {{"GENRE", "House"}, {"COMMENT", std::nullopt}}).ok());
    EXPECT_EQ(s.files()[0].tags.genre, "House");

    EXPECT_FALSE(s.set_field({0}, "TRACK", "x").ok());
    EXPECT_TRUE(s.can_undo());
    EXPECT_FALSE(s.can_redo());

    (void)s.undo();
    EXPECT_TRUE(s.files()[0].tags.genre.empty());
    EXPECT_EQ(s.files()[0].tags.album, "New Album");
    (void)s.undo();
    EXPECT_EQ(s.dirty_count(), 0u);
    EXPECT_FALSE(s.can_undo());
    (void)s.redo();
    EXPECT_EQ(s.files()[1].tags.album, "New Album");

    // A new edit drops the steps that were undone.
    ASSERT_TRUE(s.set_field({2}, "TITLE", "Changed").ok());
    EXPECT_FALSE(s.can_redo());

    // An edit that changes nothing adds no step.
    (void)s.undo();
    ASSERT_TRUE(s.set_field({0, 1}, "ALBUM", "New Album").ok());
    EXPECT_TRUE(s.can_redo());
}

/// Save writes only the changed files, and the tags read back the same.
TEST(Session, Save) {
    TempDir dir("save");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_TRUE(s.set_fields({0, 1}, {{"ALBUM", "Saved"}, {"TRACK", "2/9"}, {"MOOD", "Calm"}}).ok());
    auto report = s.save_all();
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(report.done, 2u);
    EXPECT_EQ(s.dirty_count(), 0u);

    auto read = dc::tags::read_tags(s.files()[1].path);
    ASSERT_TRUE(read.ok());
    EXPECT_EQ(read.value().album, "Saved");
    EXPECT_EQ(read.value().track_number, 2);
    EXPECT_EQ(read.value().track_total, 9);

    // A removed extra field is removed from the file too.
    ASSERT_TRUE(s.set_field({1}, "MOOD", "").ok());
    EXPECT_EQ(s.save({1}).done, 1u);
    read = dc::tags::read_tags(s.files()[1].path);
    ASSERT_TRUE(read.ok());
    for (const auto& [name, value] : read.value().extra) {
        EXPECT_NE(name, "MOOD");
    }
    EXPECT_EQ(s.save({1}).done, 0u);
}

/// Save reports a file that cannot be written and keeps its changes.
TEST(Session, SaveError) {
    TempDir dir("saveerr");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_TRUE(s.set_field({0}, "TITLE", "x").ok());
    fs::remove(s.files()[0].path);
    auto report = s.save({0});
    EXPECT_EQ(report.done, 0u);
    EXPECT_EQ(report.errors.size(), 1u);
    EXPECT_TRUE(s.files()[0].dirty());
}

/// Revert gives the tags from disk again, and undo brings the changes back.
TEST(Session, Revert) {
    TempDir dir("revert");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_TRUE(s.set_field({0}, "TITLE", "Changed").ok());
    s.revert({0, 1});
    EXPECT_EQ(s.files()[0].tags.title, "First");
    (void)s.undo();
    EXPECT_EQ(s.files()[0].tags.title, "Changed");
}

/// Tags come from the file names with a pattern. Files that do not match are reported.
TEST(Session, FilenameToTags) {
    TempDir dir("fn2tag");
    make_wav(dir.path() / "Air - La Femme.wav");
    make_wav(dir.path() / "Moby - Porcelain.wav");
    make_wav(dir.path() / "nomatch.wav");
    label::Session s;
    (void)s.add({dir.path()});
    auto pattern = label::FileNamePattern::compile("%artist% - %title%");
    ASSERT_TRUE(pattern.ok());
    auto report = s.filename_to_tags(all(s), pattern.value());
    EXPECT_EQ(report.done, 2u);
    ASSERT_EQ(report.errors.size(), 1u);
    EXPECT_EQ(s.files()[0].tags.artist, "Air");
    EXPECT_EQ(s.files()[0].tags.title, "La Femme");
    EXPECT_EQ(s.files()[1].tags.title, "Porcelain");
    (void)s.undo();
    EXPECT_TRUE(s.files()[0].tags.artist.empty());
}

/// Files are renamed from their tags on disk, and undo renames them back.
TEST(Session, RenameFromTags) {
    TempDir dir("rename");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_TRUE(s.set_fields({0, 1}, {{"TRACK", "1"}}).ok());
    ASSERT_TRUE(s.set_fields({1}, {{"TRACK", "2"}, {"TITLE", "AC/DC?"}}).ok());
    auto name = label::Template::compile("$num(%track%,2) %title%");
    ASSERT_TRUE(name.ok());
    EXPECT_EQ(s.file_name_from_tags(1, name.value()), "02 AC_DC_.wav");

    auto report = s.rename_from_tags({0, 1}, name.value());
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(report.done, 2u);
    EXPECT_EQ(s.files()[0].path, dir.path() / "01 First.wav");
    EXPECT_TRUE(fs::exists(dir.path() / "02 AC_DC_.wav"));
    EXPECT_FALSE(fs::exists(dir.path() / "A.wav"));

    auto undo = s.undo();
    EXPECT_TRUE(undo.ok());
    EXPECT_TRUE(fs::exists(dir.path() / "A.wav"));
    EXPECT_EQ(s.files()[1].path, dir.path() / "b.wav");
    (void)s.redo();
    EXPECT_TRUE(fs::exists(dir.path() / "01 First.wav"));
}

/// A rename that would overwrite another file, or give two files one name, is refused.
TEST(Session, RenameConflicts) {
    TempDir dir("renameconf");
    make_album(dir.path());
    make_wav(dir.path() / "Artist.wav");
    label::Session s;
    (void)s.add({dir.path() / "A.wav", dir.path() / "b.wav"});
    auto name = label::Template::compile("%artist%");
    ASSERT_TRUE(name.ok());
    auto report = s.rename_from_tags({0, 1}, name.value());
    EXPECT_EQ(report.done, 0u);
    EXPECT_EQ(report.errors.size(), 2u);
    EXPECT_FALSE(s.can_undo());
    EXPECT_TRUE(fs::exists(dir.path() / "A.wav"));
}

/// The front cover is replaced or removed as one step.
TEST(Session, FrontCover) {
    TempDir dir("cover");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    dc::tags::Picture cover;
    cover.mime_type = "image/png";
    cover.data.assign(10, std::byte{1});
    s.set_front_cover({0, 1}, cover);
    ASSERT_NE(s.files()[1].tags.find_picture(dc::tags::PictureType::front_cover), nullptr);
    s.set_front_cover({0}, std::nullopt);
    EXPECT_EQ(s.files()[0].tags.find_picture(dc::tags::PictureType::front_cover), nullptr);
    (void)s.undo();
    EXPECT_NE(s.files()[0].tags.find_picture(dc::tags::PictureType::front_cover), nullptr);
}

/// Remove and clear drop files and the undo history.
TEST(Session, RemoveAndClear) {
    TempDir dir("remove");
    make_album(dir.path());
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_TRUE(s.set_field({0}, "TITLE", "x").ok());
    s.remove({1, 1, 7});
    EXPECT_EQ(s.size(), 2u);
    EXPECT_FALSE(s.can_undo());
    EXPECT_EQ(s.files()[1].path.filename(), "c.wav");
    s.clear();
    EXPECT_EQ(s.size(), 0u);
}

/// File fields give the file data to format strings.
TEST(Session, FileFields) {
    TempDir dir("filefields");
    make_wav(dir.path() / "Folder" / "My Song.wav", simple_tags("T", "A"));
    label::Session s;
    (void)s.add({dir.path()});
    ASSERT_EQ(s.size(), 1u);
    label::FileFields f(s.files()[0]);
    EXPECT_EQ(f.field("_FILENAME"), "My Song");
    EXPECT_EQ(f.field("_EXT"), "wav");
    EXPECT_EQ(f.field("_FOLDER"), "Folder");
    EXPECT_EQ(f.field("_LENGTH"), "0:00");
    EXPECT_EQ(f.field("_SAMPLERATE"), "44100");
    EXPECT_EQ(f.field("_CHANNELS"), "2");
    EXPECT_EQ(f.field("_BITSPERSAMPLE"), "16");
    EXPECT_EQ(f.field("TITLE"), "T");
    EXPECT_EQ(f.field("_UNKNOWN"), "");
}

}  // namespace
