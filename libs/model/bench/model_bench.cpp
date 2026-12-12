// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

// Benchmarks of the Label model: folder scans, merges over a large selection, format strings and file-name
// patterns. A scan and a merge run on each folder open and each selection change, so they must stay fast.

#include <label/model/convert.hpp>
#include <label/model/fields.hpp>
#include <label/model/format.hpp>
#include <label/model/session.hpp>

#include <deckcast/formats/pcm.hpp>
#include <deckcast/formats/wav.hpp>
#include <label/model/types.hpp>

#include <benchmark/benchmark.h>

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

using dc::f64;
using dc::s64;
using dc::usize;

namespace {

namespace fs = std::filesystem;

/// A folder of tagged WAV files that lives for the whole benchmark run.
class Library {
public:
    /// Makes the folder with a number of short files with typical tags.
    explicit Library(usize count) : dir_(fs::temp_directory_path() / ("label_bench_" + std::to_string(count))) {
        std::error_code ec;
        fs::remove_all(dir_, ec);
        fs::create_directories(dir_);
        dc::formats::PcmAudio audio;
        audio.sample_rate = 44100;
        audio.channels = 2;
        audio.samples.assign(64, 0.0f);
        for (usize i = 0; i < count; ++i) {
            const fs::path file = dir_ / ("track " + std::to_string(i) + ".wav");
            (void)dc::formats::write_wav(file, audio, dc::formats::SampleFormat::int16);
            dc::tags::TrackTags tags;
            tags.title = "Title " + std::to_string(i);
            tags.artist = "Artist " + std::to_string(i % 7);
            tags.album = "Album " + std::to_string(i / 12);
            tags.genre = "Techno";
            tags.track_number = static_cast<int>(i % 12) + 1;
            tags.bpm = 120.0 + static_cast<f64>(i % 10);
            (void)dc::tags::write_tags(file, tags);
        }
    }

    /// Removes the folder.
    ~Library() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }

    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;

    /// Gives the folder.
    [[nodiscard]] const fs::path& dir() const noexcept { return dir_; }

private:
    fs::path dir_;
};

/// Gives a shared folder of 500 files.
const Library& library() {
    static const Library lib(500);
    return lib;
}

/// Measures Session::add() on a folder of 500 files: the walk, the sort and the reads on all threads.
void BM_ScanFolder(benchmark::State& state) {
    const auto& lib = library();
    for (auto _ : state) {
        label::Session session;
        auto report = session.add({lib.dir()}, {.recursive = true, .threads = static_cast<usize>(state.range(0))});
        benchmark::DoNotOptimize(report);
    }
    state.SetItemsProcessed(state.iterations() * 500);
}
BENCHMARK(BM_ScanFolder)->Arg(1)->Arg(0)->Unit(benchmark::kMillisecond);

/// Measures Session::merged() for all standard fields over 500 selected files, as on a select-all.
void BM_MergeSelection(benchmark::State& state) {
    label::Session session;
    (void)session.add({library().dir()});
    std::vector<usize> all(session.size());
    for (usize i = 0; i < all.size(); ++i) {
        all[i] = i;
    }
    for (auto _ : state) {
        for (auto field : label::standard_fields()) {
            auto merged = session.merged(all, field);
            benchmark::DoNotOptimize(merged);
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<s64>(all.size()));
}
BENCHMARK(BM_MergeSelection)->Unit(benchmark::kMicrosecond);

/// Measures set_field() and undo() over 500 files, which copies the tags of each file.
void BM_EditAndUndo(benchmark::State& state) {
    label::Session session;
    (void)session.add({library().dir()});
    std::vector<usize> all(session.size());
    for (usize i = 0; i < all.size(); ++i) {
        all[i] = i;
    }
    for (auto _ : state) {
        (void)session.set_field(all, "COMMENT", "benchmark");
        (void)session.undo();
    }
    state.SetItemsProcessed(state.iterations() * static_cast<s64>(all.size()));
}
BENCHMARK(BM_EditAndUndo)->Unit(benchmark::kMicrosecond);

/// Measures Template::evaluate() with fields and nested calls, as for a table column or a file name.
void BM_TemplateEvaluate(benchmark::State& state) {
    auto t = label::Template::compile("$num(%track%,2). $caps(%artist%) - $replace(%title%,/,-) [%_ext%]");
    dc::tags::TrackTags tags;
    tags.title = "one/more time";
    tags.artist = "daft punk";
    tags.track_number = 3;
    label::FileEntry file;
    file.path = "/music/Daft Punk/03.flac";
    file.tags = tags;
    const label::FileFields fields(file);
    for (auto _ : state) {
        auto text = t.value().evaluate(fields);
        benchmark::DoNotOptimize(text);
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_TemplateEvaluate);

/// Measures Template::compile(), which runs on each key press in a format-string box.
void BM_TemplateCompile(benchmark::State& state) {
    for (auto _ : state) {
        auto t = label::Template::compile("$num(%track%,2). $caps(%artist%) - $if2(%title%,%_filename%)");
        benchmark::DoNotOptimize(t);
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_TemplateCompile);

/// Measures FileNamePattern::match() with folders.
void BM_FileNamePattern(benchmark::State& state) {
    auto p = label::FileNamePattern::compile("%artist%/%album%/%track% - %title%");
    for (auto _ : state) {
        auto v = p.value().match("/home/user/Music/Air/Moon Safari/01 - La Femme d'Argent");
        benchmark::DoNotOptimize(v);
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_FileNamePattern);

}  // namespace
