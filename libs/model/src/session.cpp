// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/model/session.hpp>

#include <label/model/fields.hpp>

#include "text.hpp"

#include <deckcast/base/path.hpp>
#include <deckcast/base/thread_pool.hpp>
#include <deckcast/exchange/mp3tag.hpp>

#include <algorithm>
#include <fstream>
#include <future>
#include <iterator>
#include <map>
#include <set>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace label {

namespace fs = std::filesystem;

/// One undo step: the tags of some files before and after, and the paths before and after.
struct Session::Step {
    struct Change {
        std::size_t index{0};
        dc::tags::TrackTags before;
        dc::tags::TrackTags after;
    };
    struct Rename {
        std::size_t index{0};
        fs::path from;
        fs::path to;
    };
    std::vector<Change> changes;
    std::vector<Rename> renames;
};

namespace {

/// The largest number of values that merged() lists.
constexpr std::size_t kMaxMergedValues = 50;

/// Gives a key for a path that finds duplicates: the absolute, normal form.
std::string path_key(const fs::path& path) {
    std::error_code ec;
    fs::path abs = fs::absolute(path, ec);
    if (ec) {
        abs = path;
    }
    return dc::path_to_utf8(abs.lexically_normal());
}

/// Formats a length in milliseconds as "m:ss", or "h:mm:ss" from one hour.
std::string format_length(std::int64_t ms) {
    const std::int64_t total = (ms + 500) / 1000;
    const std::int64_t h = total / 3600;
    const std::int64_t m = (total / 60) % 60;
    const std::int64_t s = total % 60;
    std::string out;
    if (h > 0) {
        out = std::to_string(h) + ":" + (m < 10 ? "0" : "") + std::to_string(m);
    } else {
        out = std::to_string(m);
    }
    out += ':';
    out += (s < 10 ? "0" : "");
    out += std::to_string(s);
    return out;
}

/// Gives the path without its extension, with "/" separators, for FileNamePattern::match.
std::string stem_path(const fs::path& path) {
    fs::path p = path;
    p.replace_extension();
    std::string text = dc::path_to_utf8(p);
    std::replace(text.begin(), text.end(), '\\', '/');
    return text;
}

/// Tells if a number is an index of the list.
bool valid(std::size_t index, std::size_t size) noexcept {
    return index < size;
}

/// Gives the indices sorted, without duplicates and without indices past the end.
std::vector<std::size_t> clean(std::vector<std::size_t> indices, std::size_t size) {
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    std::erase_if(indices, [&](std::size_t i) { return !valid(i, size); });
    return indices;
}

}  // namespace

/// Gives a tag field or a file field.
std::string FileFields::field(std::string_view name) const {
    if (name.empty() || name.front() != '_') {
        return get_field(file_.tags, name);
    }
    const auto& props = file_.original.properties;
    if (name == "_FILENAME") {
        return dc::path_to_utf8(file_.path.stem());
    }
    if (name == "_EXT") {
        std::string ext = dc::path_to_utf8(file_.path.extension());
        return ext.empty() ? ext : ext.substr(1);
    }
    if (name == "_PATH") {
        return dc::path_to_utf8(file_.path);
    }
    if (name == "_FOLDER") {
        return dc::path_to_utf8(file_.path.parent_path().filename());
    }
    if (name == "_DIRECTORY") {
        return dc::path_to_utf8(file_.path.parent_path());
    }
    if (name == "_LENGTH") {
        return format_length(props.length_ms);
    }
    if (name == "_LENGTH_SECONDS") {
        return std::to_string((props.length_ms + 500) / 1000);
    }
    if (name == "_BITRATE") {
        return std::to_string(props.bitrate_kbps);
    }
    if (name == "_SAMPLERATE") {
        return std::to_string(props.sample_rate);
    }
    if (name == "_CHANNELS") {
        return std::to_string(props.channels);
    }
    if (name == "_BITSPERSAMPLE") {
        return props.bits_per_sample > 0 ? std::to_string(props.bits_per_sample) : std::string{};
    }
    if (name == "_LIBRARY") {
        return file_.in_library ? "Yes" : "";
    }
    if (name == "_FILESIZE") {
        return std::to_string(file_.size_bytes);
    }
    return {};
}

/// Makes an empty session.
Session::Session() = default;

/// Frees the session.
Session::~Session() = default;

/// Adds files and folders.
Report Session::add(const std::vector<fs::path>& paths, const ScanOptions& options) {
    Report report;
    std::unordered_set<std::string> known;
    known.reserve(files_.size() + paths.size());
    for (const auto& f : files_) {
        known.insert(path_key(f.path));
    }

    // Find the files.
    struct Found {
        std::string order;  // The lower-case key, for sorting without case.
        std::string key;
        fs::path path;
    };
    std::vector<Found> found;
    const auto consider = [&](const fs::path& file) {
        if (!dc::tags::is_supported_extension(file)) {
            return;
        }
        std::string key = path_key(file);
        if (known.insert(key).second) {
            std::string order = to_lower(key);
            found.push_back({std::move(order), std::move(key), file});
        }
    };
    for (const auto& path : paths) {
        std::error_code ec;
        const auto status = fs::status(path, ec);
        if (ec || !fs::exists(status)) {
            report.errors.push_back({path, dc::fail(dc::ErrorCode::not_found, "The file or folder does not exist.")});
            continue;
        }
        if (!fs::is_directory(status)) {
            if (dc::tags::is_supported_extension(path)) {
                consider(path);
            } else {
                report.errors.push_back(
                    {path, dc::fail(dc::ErrorCode::unsupported, "Label does not know this file type.")});
            }
            continue;
        }
        const auto opts = fs::directory_options::skip_permission_denied;
        if (options.recursive) {
            for (auto it = fs::recursive_directory_iterator(path, opts, ec);
                 !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (it->is_regular_file(ec)) {
                    consider(it->path());
                }
            }
        } else {
            for (auto it = fs::directory_iterator(path, opts, ec); !ec && it != fs::directory_iterator();
                 it.increment(ec)) {
                if (it->is_regular_file(ec)) {
                    consider(it->path());
                }
            }
        }
        if (ec) {
            report.errors.push_back(
                {path, dc::fail(dc::ErrorCode::io, "The folder could not be read: " + ec.message())});
        }
    }
    std::sort(found.begin(), found.end(),
              [](const Found& a, const Found& b) { return a.order != b.order ? a.order < b.order : a.key < b.key; });

    // Read the tags on worker threads. The results keep the sorted order.
    std::vector<std::optional<FileEntry>> results(found.size());
    std::vector<std::optional<dc::Error>> failures(found.size());
    {
        dc::ThreadPool pool(
            std::min<std::size_t>(options.threads == 0 ? std::thread::hardware_concurrency() : options.threads,
                                  std::max<std::size_t>(found.size(), 1)));
        std::vector<std::future<void>> jobs;
        jobs.reserve(found.size());
        for (std::size_t i = 0; i < found.size(); ++i) {
            jobs.push_back(pool.submit([&, i] {
                const fs::path& file = found[i].path;
                auto read = dc::tags::read_file(file);
                if (!read.ok()) {
                    failures[i] = read.error();
                    return;
                }
                FileEntry entry;
                entry.path = file;
                std::error_code ec;
                entry.size_bytes = fs::file_size(file, ec);
                if (ec) {
                    entry.size_bytes = 0;
                }
                entry.original = std::move(read).value();
                entry.tags = entry.original.tags;
                results[i] = std::move(entry);
            }));
        }
        for (auto& job : jobs) {
            job.get();
        }
    }
    const std::size_t first_new = files_.size();
    for (std::size_t i = 0; i < found.size(); ++i) {
        if (results[i]) {
            files_.push_back(std::move(*results[i]));
            ++report.done;
        } else if (failures[i]) {
            report.errors.push_back({found[i].path, *failures[i]});
        }
    }
    mark_library(first_new);
    return report;
}

/// Removes files from the session.
void Session::remove(const std::vector<std::size_t>& indices) {
    const auto sorted = clean(indices, files_.size());
    for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
        files_.erase(files_.begin() + static_cast<std::ptrdiff_t>(*it));
    }
    history_.clear();
    applied_ = 0;
}

/// Removes all files.
void Session::clear() {
    files_.clear();
    history_.clear();
    applied_ = 0;
}

/// Counts the changed files.
std::size_t Session::dirty_count() const {
    return static_cast<std::size_t>(
        std::count_if(files_.begin(), files_.end(), [](const FileEntry& f) { return f.dirty(); }));
}

/// Merges the values of a field over files.
MergedField Session::merged(const std::vector<std::size_t>& indices, std::string_view field) const {
    MergedField merged;
    bool first = true;
    std::set<std::string> seen;
    for (std::size_t i : indices) {
        if (!valid(i, files_.size())) {
            continue;
        }
        std::string value = get_field(files_[i].tags, field);
        if (first) {
            merged.value = value;
            first = false;
        } else if (!merged.differs && value != merged.value) {
            merged.differs = true;
        }
        if (!value.empty() && merged.values.size() < kMaxMergedValues && seen.insert(value).second) {
            merged.values.push_back(std::move(value));
        }
    }
    if (merged.differs) {
        merged.value.clear();
    }
    return merged;
}

/// Sets one field in several files.
dc::Result<void> Session::set_field(const std::vector<std::size_t>& indices, std::string_view field,
                                    std::string_view value) {
    return set_fields(indices, {{std::string(field), std::string(value)}});
}

/// Sets several fields in several files, as one step.
dc::Result<void> Session::set_fields(const std::vector<std::size_t>& indices,
                                     const std::vector<std::pair<std::string, std::optional<std::string>>>& fields) {
    Step step;
    for (std::size_t i : clean(indices, files_.size())) {
        dc::tags::TrackTags after = files_[i].tags;
        for (const auto& [name, value] : fields) {
            if (!value) {
                continue;
            }
            auto ok = label::set_field(after, name, *value);
            if (!ok.ok()) {
                return ok.error();
            }
        }
        if (after != files_[i].tags) {
            step.changes.push_back({i, files_[i].tags, std::move(after)});
        }
    }
    if (!step.changes.empty()) {
        (void)apply(step, false);
        push(std::move(step));
    }
    return {};
}

/// Replaces or removes the front cover.
void Session::set_front_cover(const std::vector<std::size_t>& indices, std::optional<dc::tags::Picture> picture) {
    Step step;
    for (std::size_t i : clean(indices, files_.size())) {
        dc::tags::TrackTags after = files_[i].tags;
        auto& pics = after.pictures;
        const auto front = std::find_if(pics.begin(), pics.end(), [](const dc::tags::Picture& p) {
            return p.type == dc::tags::PictureType::front_cover;
        });
        if (picture) {
            if (front != pics.end()) {
                *front = *picture;
            } else {
                pics.insert(pics.begin(), *picture);
            }
        } else {
            std::erase_if(pics,
                          [](const dc::tags::Picture& p) { return p.type == dc::tags::PictureType::front_cover; });
        }
        if (after != files_[i].tags) {
            step.changes.push_back({i, files_[i].tags, std::move(after)});
        }
    }
    if (!step.changes.empty()) {
        (void)apply(step, false);
        push(std::move(step));
    }
}

/// Reads tags from the file names.
Report Session::filename_to_tags(const std::vector<std::size_t>& indices, const FileNamePattern& pattern) {
    Report report;
    Step step;
    for (std::size_t i : clean(indices, files_.size())) {
        auto values = pattern.match(stem_path(files_[i].path));
        if (!values.ok()) {
            report.errors.push_back({files_[i].path, values.error()});
            continue;
        }
        dc::tags::TrackTags after = files_[i].tags;
        bool failed = false;
        for (const auto& [name, value] : values.value()) {
            auto ok = label::set_field(after, name, trim(value));
            if (!ok.ok()) {
                report.errors.push_back({files_[i].path, ok.error()});
                failed = true;
                break;
            }
        }
        if (failed) {
            continue;
        }
        if (after != files_[i].tags) {
            step.changes.push_back({i, files_[i].tags, std::move(after)});
            ++report.done;
        }
    }
    if (!step.changes.empty()) {
        (void)apply(step, false);
        push(std::move(step));
    }
    return report;
}

/// Gives the new file name for a file.
std::string Session::file_name_from_tags(std::size_t index, const Template& name) const {
    if (!valid(index, files_.size())) {
        return {};
    }
    const FileEntry& file = files_[index];
    std::string stem = safe_file_name(trim(name.evaluate(FileFields(file))));
    return stem + dc::path_to_utf8(file.path.extension());
}

/// Renames files from their tags.
Report Session::rename_from_tags(const std::vector<std::size_t>& indices, const Template& name) {
    Report report;
    Step step;
    std::set<std::string> taken;
    for (std::size_t i : clean(indices, files_.size())) {
        const FileEntry& file = files_[i];
        const fs::path target = file.path.parent_path() / dc::path_from_utf8(file_name_from_tags(i, name));
        if (target == file.path) {
            continue;
        }
        const std::string key = path_key(target);
        std::error_code ec;
        // A change of case only (on a file system without case) is the same file, and is permitted.
        const bool same_file = fs::exists(target, ec) && fs::equivalent(target, file.path, ec);
        if (!taken.insert(key).second || (fs::exists(target, ec) && !same_file)) {
            report.errors.push_back(
                {file.path, dc::fail(dc::ErrorCode::conflict,
                                     "Another file has the name " + dc::path_to_utf8(target.filename()) + ".")});
            continue;
        }
        step.renames.push_back({i, file.path, target});
    }
    if (step.renames.empty()) {
        return report;
    }
    Report applied = apply(step, false);
    report.done = applied.done;
    report.errors.insert(report.errors.end(), applied.errors.begin(), applied.errors.end());
    // Keep only the renames that happened, so that undo does not rename other files.
    std::erase_if(step.renames, [&](const Step::Rename& r) { return files_[r.index].path != r.to; });
    if (!step.renames.empty()) {
        push(std::move(step));
    }
    return report;
}

/// Gives files their tags from the disk again.
void Session::revert(const std::vector<std::size_t>& indices) {
    Step step;
    for (std::size_t i : clean(indices, files_.size())) {
        if (files_[i].dirty()) {
            step.changes.push_back({i, files_[i].tags, files_[i].original.tags});
        }
    }
    if (!step.changes.empty()) {
        (void)apply(step, false);
        push(std::move(step));
    }
}

/// Writes changed tags to disk.
Report Session::save(const std::vector<std::size_t>& indices) {
    Report report;
    dc::tags::WriteOptions options;
    // TrackTags::extra holds all other text tags of the file, so a field that the user removed must go.
    options.remove_other_tags = true;
    options.write_pictures = true;
    for (std::size_t i : clean(indices, files_.size())) {
        FileEntry& file = files_[i];
        if (!file.dirty()) {
            continue;
        }
        auto written = dc::tags::write_tags(file.path, file.tags, options);
        if (!written.ok()) {
            report.errors.push_back({file.path, written.error()});
            continue;
        }
        file.original.tags = file.tags;
        std::error_code ec;
        const auto size = fs::file_size(file.path, ec);
        if (!ec) {
            file.size_bytes = size;
        }
        ++report.done;
        if (library_ != nullptr) {
            auto synced = library_->file_saved(file.path, file.original);
            if (!synced) {
                report.errors.push_back(
                    {file.path, dc::fail(synced.error().code, "The file is saved, but the library was not updated: " +
                                                                  synced.error().message)});
            }
        }
    }
    return report;
}

/// Writes all changed tags to disk.
Report Session::save_all() {
    std::vector<std::size_t> all(files_.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        all[i] = i;
    }
    return save(all);
}

/// Tells if there is a step to undo.
bool Session::can_undo() const noexcept {
    return applied_ > 0;
}

/// Tells if there is a step to redo.
bool Session::can_redo() const noexcept {
    return applied_ < history_.size();
}

/// Undoes the last step.
Report Session::undo() {
    if (!can_undo()) {
        return {};
    }
    --applied_;
    return apply(history_[applied_], true);
}

/// Redoes the last undone step.
Report Session::redo() {
    if (!can_redo()) {
        return {};
    }
    return apply(history_[applied_++], false);
}

/// Adds a step and drops the steps that were undone.
void Session::push(Step step) {
    history_.resize(applied_);
    history_.push_back(std::move(step));
    applied_ = history_.size();
}

/// Applies one side of a step.
Report Session::apply(const Step& step, bool undo) {
    Report report;
    for (const auto& change : step.changes) {
        files_[change.index].tags = undo ? change.before : change.after;
        ++report.done;
    }
    for (const auto& rename : step.renames) {
        const fs::path& from = undo ? rename.to : rename.from;
        const fs::path& to = undo ? rename.from : rename.to;
        std::error_code ec;
        fs::rename(from, to, ec);
        if (ec) {
            report.errors.push_back(
                {from, dc::fail(dc::ErrorCode::io, "The file could not be renamed: " + ec.message())});
            continue;
        }
        files_[rename.index].path = to;
        ++report.done;
        if (library_ != nullptr) {
            auto moved = library_->file_moved(from, to);
            if (!moved) {
                report.errors.push_back(
                    {to, dc::fail(moved.error().code,
                                  "The file is renamed, but the library was not updated: " + moved.error().message)});
            }
        }
    }
    return report;
}

/// Connects or disconnects the shared library.
void Session::set_library(LibraryLink* link) {
    library_ = link;
    mark_library(0);
}

/// Asks the library which files are tracks.
void Session::mark_library(std::size_t from) {
    for (std::size_t i = from; i < files_.size(); ++i) {
        files_[i].in_library = false;
        if (library_ != nullptr) {
            auto id = library_->track_of(files_[i].path);
            files_[i].in_library = id.ok() && id.value().has_value();
        }
    }
}

/// Adds files to the library.
Report Session::add_to_library(const std::vector<std::size_t>& indices) {
    const auto files = clean(indices, files_.size());
    if (library_ == nullptr) {
        Report report;
        for (std::size_t i : files) {
            report.errors.push_back({files_[i].path, dc::fail(dc::ErrorCode::unsupported, "No library is open.")});
        }
        return report;
    }
    Report report;
    for (std::size_t i : files) {
        auto added = library_->add(files_[i].path);
        if (!added) {
            report.errors.push_back({files_[i].path, added.error()});
            continue;
        }
        files_[i].in_library = true;
        ++report.done;
    }
    return report;
}

/// Puts the values of an Mp3tag CSV export into the open files.
Report Session::import_mp3tag_csv(const fs::path& csv) {
    Report report;
    std::ifstream in(csv, std::ios::binary);
    if (!in) {
        report.errors.push_back({csv, dc::fail(dc::ErrorCode::not_found, "The CSV file cannot be opened.")});
        return report;
    }
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto rows = dc::exchange::parse_mp3tag_csv(bytes);
    if (!rows) {
        report.errors.push_back({csv, rows.error()});
        return report;
    }
    std::map<std::string, std::size_t> by_path;
    for (std::size_t i = 0; i < files_.size(); ++i) {
        by_path[path_key(files_[i].path)] = i;
    }
    Step step;
    for (const dc::library::Track& row : rows.value()) {
        const auto it = by_path.find(path_key(row.path));
        if (it == by_path.end()) {
            report.errors.push_back(
                {row.path, dc::fail(dc::ErrorCode::not_found, "The file of this row is not open in Label.")});
            continue;
        }
        const std::size_t i = it->second;
        dc::tags::TrackTags after = files_[i].tags;
        const auto text = [](std::string& field, const std::string& value) {
            if (!value.empty()) {
                field = value;
            }
        };
        const auto number = [](auto& field, const auto& value) {
            if (value) {
                field = value;
            }
        };
        text(after.title, row.title);
        text(after.artist, row.artist);
        text(after.album, row.album);
        text(after.album_artist, row.album_artist);
        text(after.genre, row.genre);
        text(after.composer, row.composer);
        text(after.comment, row.comment);
        text(after.grouping, row.grouping);
        text(after.label, row.label);
        text(after.isrc, row.isrc);
        text(after.catalog_number, row.catalog_number);
        text(after.barcode, row.barcode);
        text(after.key, row.key);
        text(after.date, row.date);
        number(after.track_number, row.track_number);
        number(after.track_total, row.track_total);
        number(after.disc_number, row.disc_number);
        number(after.disc_total, row.disc_total);
        number(after.bpm, row.bpm);
        number(after.replay_gain_track_gain, row.replay_gain_track);
        number(after.replay_gain_album_gain, row.replay_gain_album);
        if (after != files_[i].tags) {
            step.changes.push_back({i, files_[i].tags, std::move(after)});
            ++report.done;
        }
    }
    if (!step.changes.empty()) {
        (void)apply(step, false);
        push(std::move(step));
    }
    return report;
}

/// Writes files as an Mp3tag CSV export.
Report Session::export_mp3tag_csv(const std::vector<std::size_t>& indices, const fs::path& csv) const {
    Report report;
    std::vector<dc::library::Track> tracks;
    for (std::size_t i : clean(indices, files_.size())) {
        const FileEntry& f = files_[i];
        tracks.push_back(to_track(f.path, dc::tags::FileTags{f.tags, f.original.properties}));
    }
    const std::string text = dc::exchange::format_mp3tag_csv(tracks);
    std::ofstream out(csv, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    if (!out) {
        report.errors.push_back({csv, dc::fail(dc::ErrorCode::io, "The CSV file cannot be written.")});
        return report;
    }
    report.done = tracks.size();
    return report;
}

}  // namespace label
