// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Helpers for the tests that need audio files on disk: a temporary folder and short tagged WAV files.

#include <deckcast/formats/pcm.hpp>
#include <deckcast/formats/wav.hpp>
#include <deckcast/tags/tags.hpp>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

namespace label::testing {

/// A new empty folder in the temporary folder. The destructor removes it and its contents.
class TempDir {
public:
    /// Makes the folder. The name gets a number so that tests can run at the same time.
    explicit TempDir(const std::string& name) {
        static std::atomic<int> counter{0};
        path_ =
            std::filesystem::temp_directory_path() / ("label_test_" + name + "_" + std::to_string(counter++) + "_" +
                                                      std::to_string(reinterpret_cast<std::uintptr_t>(this) & 0xffff));
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
        std::filesystem::create_directories(path_);
    }

    /// Removes the folder.
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    /// Gives the path of the folder.
    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

/// Writes a short silent WAV file with tags. Returns the path.
inline std::filesystem::path make_wav(const std::filesystem::path& file, const dc::tags::TrackTags& tags = {}) {
    std::filesystem::create_directories(file.parent_path());
    dc::formats::PcmAudio audio;
    audio.sample_rate = 44100;
    audio.channels = 2;
    audio.samples.assign(4410 * 2, 0.0f);
    (void)dc::formats::write_wav(file, audio, dc::formats::SampleFormat::int16);
    if (tags != dc::tags::TrackTags{}) {
        (void)dc::tags::write_tags(file, tags);
    }
    return file;
}

/// Makes tags with a title, an artist and an album.
inline dc::tags::TrackTags simple_tags(const std::string& title, const std::string& artist,
                                       const std::string& album = "Album") {
    dc::tags::TrackTags t;
    t.title = title;
    t.artist = artist;
    t.album = album;
    return t;
}

}  // namespace label::testing
