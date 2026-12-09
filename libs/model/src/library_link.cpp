// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/library_link.hpp>

#include <deckcast/base/path.hpp>
#include <deckcast/db/profile.hpp>

#include <chrono>
#include <system_error>
#include <utility>

namespace label {

namespace {

namespace fs = std::filesystem;

/// Gives the key of a path in the cache of known files.
std::string key_of(const fs::path& path) {
    return dc::path_to_utf8(path.lexically_normal());
}

/// Gives a name for people from connection settings.
std::string describe(const dc::db::Config& config) {
    if (!config.host.empty()) {
        return config.database.empty() ? config.host : config.database + " on " + config.host;
    }
    if (config.file.empty()) {
        return "Memory";
    }
    return dc::path_to_utf8(config.file.filename());
}

/// Reads the size and the time of a file in the form of the library: bytes, and seconds of the file clock.
dc::Result<std::pair<std::int64_t, std::int64_t>> size_and_time(const fs::path& file) {
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    if (ec) {
        return dc::fail(dc::ErrorCode::not_found, "Cannot read the file: " + dc::path_to_utf8(file));
    }
    const auto time = fs::last_write_time(file, ec);
    if (ec) {
        return dc::fail(dc::ErrorCode::io, "Cannot read the time of the file: " + dc::path_to_utf8(file));
    }
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count();
    return std::pair{static_cast<std::int64_t>(size), static_cast<std::int64_t>(seconds)};
}

}  // namespace

/// Copies the tag fields and audio properties into a track.
dc::library::Track to_track(const fs::path& file, const dc::tags::FileTags& tags, dc::library::Track base) {
    const dc::tags::TrackTags& g = tags.tags;
    base.path = file;
    base.title = g.title;
    base.artist = g.artist;
    base.album = g.album;
    base.album_artist = g.album_artist;
    base.genre = g.genre;
    base.composer = g.composer;
    base.comment = g.comment;
    base.grouping = g.grouping;
    base.label = g.label;
    base.isrc = g.isrc;
    base.catalog_number = g.catalog_number;
    base.barcode = g.barcode;
    base.key = g.key;
    base.date = g.date;
    base.track_number = g.track_number;
    base.track_total = g.track_total;
    base.disc_number = g.disc_number;
    base.disc_total = g.disc_total;
    base.bpm = g.bpm;
    base.replay_gain_track = g.replay_gain_track_gain;
    base.replay_gain_album = g.replay_gain_album_gain;
    base.length_ms = tags.properties.length_ms;
    base.bitrate_kbps = tags.properties.bitrate_kbps;
    base.sample_rate = tags.properties.sample_rate;
    base.channels = tags.properties.channels;
    base.bits_per_sample = tags.properties.bits_per_sample;
    return base;
}

/// Takes an open library.
LibraryLink::LibraryLink(std::unique_ptr<dc::library::Library> library, std::string name)
    : library_(std::move(library)), name_(std::move(name)) {}

/// Closes the library.
LibraryLink::~LibraryLink() = default;

/// Opens the shared library from the profile of the user.
dc::Result<std::unique_ptr<LibraryLink>> LibraryLink::open_shared() {
    auto profile = dc::db::find_profile();
    if (!profile) {
        return profile.error();
    }
    auto connection = dc::db::open_profile(profile.value());
    if (!connection) {
        return connection.error();
    }
    auto library = dc::library::Library::open(std::move(connection).value(), library_origin);
    if (!library) {
        return library.error();
    }
    std::string name = profile.value().name.empty() ? describe(profile.value().config) : profile.value().name;
    return std::unique_ptr<LibraryLink>(new LibraryLink(std::move(library).value(), std::move(name)));
}

/// Opens a library with connection settings.
dc::Result<std::unique_ptr<LibraryLink>> LibraryLink::open(const dc::db::Config& config, std::string name) {
    auto library = dc::library::Library::open(config, library_origin);
    if (!library) {
        return library.error();
    }
    if (name.empty()) {
        name = describe(config);
    }
    return std::unique_ptr<LibraryLink>(new LibraryLink(std::move(library).value(), std::move(name)));
}

/// Finds the track of a file, with a cache.
dc::Result<std::optional<dc::library::TrackId>> LibraryLink::track_of(const fs::path& file) {
    const std::string key = key_of(file);
    if (auto it = known_.find(key); it != known_.end()) {
        return it->second;
    }
    auto track = library_->find_track_by_path(file);
    if (!track) {
        return track.error();
    }
    std::optional<dc::library::TrackId> id;
    if (track.value()) {
        id = track.value()->id;
    }
    known_[key] = id;
    return id;
}

/// Adds a file to the library.
dc::Result<dc::library::TrackId> LibraryLink::add(const fs::path& file) {
    auto scanned = library_->scan_file(file);
    if (!scanned) {
        return scanned.error();
    }
    known_[key_of(file)] = scanned.value().id;
    return scanned.value().id;
}

/// Updates the track of a saved file.
dc::Result<bool> LibraryLink::file_saved(const fs::path& file, const dc::tags::FileTags& tags) {
    auto existing = library_->find_track_by_path(file);
    if (!existing) {
        return existing.error();
    }
    if (!existing.value()) {
        known_[key_of(file)] = std::nullopt;
        return false;
    }
    auto stat = size_and_time(file);
    if (!stat) {
        return stat.error();
    }
    dc::library::Track track = to_track(file, tags, *existing.value());
    track.file_size = stat.value().first;
    track.file_mtime = stat.value().second;
    known_[key_of(file)] = track.id;
    if (track == *existing.value()) {
        return false;
    }
    if (auto updated = library_->update_track(track); !updated) {
        return updated.error();
    }
    return true;
}

/// Moves the track of a renamed file.
dc::Result<bool> LibraryLink::file_moved(const fs::path& from, const fs::path& to) {
    auto existing = library_->find_track_by_path(from);
    if (!existing) {
        return existing.error();
    }
    known_.erase(key_of(from));
    if (!existing.value()) {
        known_.erase(key_of(to));
        return false;
    }
    dc::library::Track track = *existing.value();
    track.path = to;
    if (auto updated = library_->update_track(track); !updated) {
        return updated.error();
    }
    known_[key_of(to)] = track.id;
    return true;
}

}  // namespace label
