// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The editing session of Label: the list of files, their tags with the changes that are not saved yet, the
/// edits on several files at one time, the conversions between file names and tags, saving, and undo.
///
/// A Session is not thread-safe. Use it from one thread (the UI thread). add() reads the files on worker
/// threads and returns when all are read.

#include <label/model/convert.hpp>
#include <label/model/format.hpp>
#include <label/model/library_link.hpp>

#include <deckcast/base/result.hpp>
#include <deckcast/tags/tags.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace label {

/// The text that the tag panel shows for a field whose values differ in the selected files.
inline constexpr std::string_view keep_text = "< keep >";

/// The text that the tag panel offers to remove a field from all selected files.
inline constexpr std::string_view blank_text = "< blank >";

/// One file of the session.
struct FileEntry {
    std::filesystem::path path;    ///< The full path of the file.
    std::uintmax_t size_bytes{0};  ///< The size of the file in bytes, when it was read.
    dc::tags::FileTags original;   ///< The tags and audio properties, as they are in the file.
    dc::tags::TrackTags tags;      ///< The tags with the changes that are not saved yet.
    bool in_library{false};        ///< True when the file is a track of the shared library.

    /// Tells if the tags have changes that are not saved yet.
    [[nodiscard]] bool dirty() const { return tags != original.tags; }
};

/// Gives the fields of one file to a format string: the tags, and the file data (_FILENAME, _PATH...).
/// `_LIBRARY` gives "Yes" for a file that is in the shared library, else an empty text.
class FileFields : public FieldSource {
public:
    /// Makes a source for a file. The file must live longer than the source.
    explicit FileFields(const FileEntry& file) noexcept : file_(file) {}

    /// Gives the value of a tag field or a file field.
    [[nodiscard]] std::string field(std::string_view name) const override;

private:
    const FileEntry& file_;
};

/// A file that could not be read, written or renamed.
struct FileError {
    std::filesystem::path path;  ///< The file.
    dc::Error error;             ///< What failed.
};

/// The result of an operation on many files. The operation continues after a file fails.
struct Report {
    std::size_t done{0};            ///< The number of files that changed.
    std::vector<FileError> errors;  ///< The files that failed.

    /// Tells if no file failed.
    [[nodiscard]] bool ok() const noexcept { return errors.empty(); }
};

/// What add() does.
struct ScanOptions {
    bool recursive{true};    ///< Reads the subfolders of a folder too.
    std::size_t threads{0};  ///< The number of reader threads. 0 uses the number of hardware threads.
};

/// The value of one field over several files, for the tag panel.
struct MergedField {
    bool differs{false};              ///< True when the files do not all have the same value.
    std::string value;                ///< The value when all files have the same value. Empty when it differs.
    std::vector<std::string> values;  ///< The different values that are not empty, in file order, at most 50.
};

/// The files and their tags while the user edits them.
class Session {
public:
    /// Makes an empty session.
    Session();

    /// Frees the session. Changes that are not saved are lost.
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    /// Adds files and folders. A folder adds the files in it whose extension dc_tags supports. Files that are
    /// already in the session are skipped. The new files come after the old ones, sorted by path. Gives the
    /// number of new files and the files that could not be read.
    Report add(const std::vector<std::filesystem::path>& paths, const ScanOptions& options = {});

    /// Removes the files at the indices from the session. This clears the undo history. Changes to these
    /// files that are not saved are lost.
    void remove(const std::vector<std::size_t>& indices);

    /// Removes all files and clears the undo history.
    void clear();

    /// Gives the files.
    [[nodiscard]] const std::vector<FileEntry>& files() const noexcept { return files_; }

    /// Connects the session to the shared library, or disconnects it with nullptr. The link must live longer than
    /// the session, or until the next call. With a link, save() updates the tracks of saved files, renames move
    /// the tracks, and FileEntry::in_library tells which files are tracks.
    void set_library(LibraryLink* link);

    /// Gives the link to the shared library, or nullptr.
    [[nodiscard]] LibraryLink* library() const noexcept { return library_; }

    /// Adds the files at the indices to the shared library, or reads their tags again. The library reads the tags
    /// from disk: changes that are not saved go into the library when save() writes them. Fails for all files
    /// when there is no library.
    Report add_to_library(const std::vector<std::size_t>& indices);

    /// Reads an Mp3tag CSV export and puts its values into the files with the same path, as one undo step. Only
    /// values that are not empty are used, so a column that the export does not have changes nothing. Gives the
    /// number of files that changed, and the rows with no open file as errors.
    Report import_mp3tag_csv(const std::filesystem::path& csv);

    /// Writes the files at the indices, with their changes that are not saved, as an Mp3tag CSV file in the
    /// columns of dc::exchange::mp3tag_export_template().
    Report export_mp3tag_csv(const std::vector<std::size_t>& indices, const std::filesystem::path& csv) const;

    /// Gives the number of files.
    [[nodiscard]] std::size_t size() const noexcept { return files_.size(); }

    /// Gives the number of files with changes that are not saved.
    [[nodiscard]] std::size_t dirty_count() const;

    /// Gives the value of a field over the files at the indices.
    [[nodiscard]] MergedField merged(const std::vector<std::size_t>& indices, std::string_view field) const;

    /// Sets a field in the files at the indices. An empty value removes the field. This is one undo step.
    /// Fails with no change when the value is not valid for the field (for example "x" for TRACK).
    dc::Result<void> set_field(const std::vector<std::size_t>& indices, std::string_view field, std::string_view value);

    /// Sets several fields in the files at the indices, as one undo step. A field with no value stays as it is.
    dc::Result<void> set_fields(const std::vector<std::size_t>& indices,
                                const std::vector<std::pair<std::string, std::optional<std::string>>>& fields);

    /// Replaces the front cover of the files at the indices, or removes it when the picture is empty. This is
    /// one undo step.
    void set_front_cover(const std::vector<std::size_t>& indices, std::optional<dc::tags::Picture> picture);

    /// Sets the fields of each file from its path with a pattern, as one undo step. Files that do not match
    /// the pattern stay as they are and are reported.
    Report filename_to_tags(const std::vector<std::size_t>& indices, const FileNamePattern& pattern);

    /// Gives the new file name (with the extension) that rename_from_tags() gives a file.
    [[nodiscard]] std::string file_name_from_tags(std::size_t index, const Template& name) const;

    /// Renames the files at the indices on disk with a format string, as one undo step. The extension stays.
    /// A file is not renamed when the new name is the same, when another file has the name, or when two
    /// selected files get the same name.
    Report rename_from_tags(const std::vector<std::size_t>& indices, const Template& name);

    /// Gives the files at the indices their tags from the disk again, as one undo step.
    void revert(const std::vector<std::size_t>& indices);

    /// Writes the changed tags of the files at the indices to disk. Files with no changes are skipped.
    Report save(const std::vector<std::size_t>& indices);

    /// Writes the changed tags of all files to disk.
    Report save_all();

    /// Tells if there is a step to undo.
    [[nodiscard]] bool can_undo() const noexcept;

    /// Tells if there is a step to redo.
    [[nodiscard]] bool can_redo() const noexcept;

    /// Undoes the last step. Tag changes come back as changes that are not saved. Renames are undone on disk.
    Report undo();

    /// Does the last undone step again.
    Report redo();

private:
    struct Step;

    /// Adds a step to the history and clears the redo steps.
    void push(Step step);

    /// Applies one side of a step: the old state when undo is true, else the new state.
    Report apply(const Step& step, bool undo);

    /// Sets FileEntry::in_library of the files from the index on.
    void mark_library(std::size_t from);

    std::vector<FileEntry> files_;
    LibraryLink* library_{nullptr};
    std::vector<Step> history_;
    std::size_t applied_{0};
};

}  // namespace label
