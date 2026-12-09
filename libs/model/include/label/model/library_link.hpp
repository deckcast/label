// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The link from Label to the shared DeckCast library. All DeckCast programs use one database. When Label saves or
/// renames a file that is in the library, the link updates the track, and the change log of core tells Floor, Air
/// and the other programs.

#include <deckcast/base/result.hpp>
#include <deckcast/db/connection.hpp>
#include <deckcast/library/library.hpp>
#include <deckcast/tags/tags.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace label {

/// The name of Label in the change log of the shared database.
inline constexpr std::string_view library_origin = "label";

/// An open connection to the shared library, and the tracks of the files that Label knows.
class LibraryLink {
public:
    /// Opens the shared library of the user with the database profile of core (dc::db::find_profile). Without a
    /// profile, this is the SQLite file of the user that all DeckCast programs share.
    [[nodiscard]] static dc::Result<std::unique_ptr<LibraryLink>> open_shared();

    /// Opens a library with connection settings, for tests and for a database that the user selects.
    [[nodiscard]] static dc::Result<std::unique_ptr<LibraryLink>> open(const dc::db::Config& config, std::string name);

    /// Frees the link and closes the connection.
    ~LibraryLink();

    LibraryLink(const LibraryLink&) = delete;
    LibraryLink& operator=(const LibraryLink&) = delete;

    /// Gives the name of the database for people: the profile name, or the file or host.
    [[nodiscard]] const std::string& name() const noexcept { return name_; }

    /// Gives the library.
    [[nodiscard]] dc::library::Library& library() noexcept { return *library_; }

    /// Gives the track of a file, or no value when the file is not in the library. The answer is kept, so a
    /// second call does not ask the database.
    [[nodiscard]] dc::Result<std::optional<dc::library::TrackId>> track_of(const std::filesystem::path& file);

    /// Adds a file to the library, or reads its tags again. Gives the track.
    [[nodiscard]] dc::Result<dc::library::TrackId> add(const std::filesystem::path& file);

    /// Copies the tags and the audio properties of a saved file into its track, when the file is in the library.
    /// The size and the time of the file come from the disk. Gives true when a track changed.
    [[nodiscard]] dc::Result<bool> file_saved(const std::filesystem::path& file, const dc::tags::FileTags& tags);

    /// Moves the track of a renamed file to the new path, when the file is in the library. Gives true when a
    /// track changed.
    [[nodiscard]] dc::Result<bool> file_moved(const std::filesystem::path& from, const std::filesystem::path& to);

private:
    /// Takes an open library.
    LibraryLink(std::unique_ptr<dc::library::Library> library, std::string name);

    std::unique_ptr<dc::library::Library> library_;
    std::string name_;
    std::unordered_map<std::string, std::optional<dc::library::TrackId>> known_;
};

/// Makes a library track from the tags and audio properties of a file: the fields that a tag editor changes.
/// The other fields (ID, rating, colour, plays, dates) come from base.
[[nodiscard]] dc::library::Track to_track(const std::filesystem::path& file, const dc::tags::FileTags& tags,
                                          dc::library::Track base = {});

}  // namespace label
