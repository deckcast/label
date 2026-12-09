// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The table model of the file list: one row for each file of the session, in a sort order of its own.

#include <label/model/session.hpp>

#include <deckcast/ui/table.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace label::app {

/// One column of the file list: a title and a format string, as in the column settings of Label.
struct FileColumn {
    std::string title;    ///< The header text.
    std::string format;   ///< The format string of the cells, for example "%title%".
    float width{120};     ///< The width, or the smallest width of a flex column.
    float flex{0};        ///< A share of the free width.
    bool numeric{false};  ///< Sorts and shows the column as numbers.
};

/// Gives the default columns: file name, title, artist, album, track, year, genre and length.
[[nodiscard]] std::vector<FileColumn> default_columns();

/// A TableModel that shows the files of a session. It keeps its own row order, so a sort does not change the
/// session. Call refresh() after the session changes.
class FileTableModel : public dc::ui::TableModel {
public:
    /// Makes a model for a session and columns. A column with a format string that does not compile shows the
    /// error in its cells.
    FileTableModel(const Session& session, std::vector<FileColumn> columns);

    /// Gives the columns for a dc::ui::Table.
    [[nodiscard]] std::vector<dc::ui::Column> table_columns() const;

    /// Takes the new number of files of the session. New files come at the end. The sort stays.
    void refresh();

    /// Sets the color of the file-name cells of files with changes that are not saved.
    void set_dirty_color(dc::ui::Color color) noexcept { dirty_color_ = color; }

    /// Gives the file index of a row.
    [[nodiscard]] std::size_t file_of_row(std::size_t row) const noexcept { return order_[row]; }

    /// Gives the row of a file index, or no value.
    [[nodiscard]] std::optional<std::size_t> row_of_file(std::size_t file) const noexcept;

    /// Gives the number of files.
    [[nodiscard]] std::size_t row_count() const override { return order_.size(); }

    /// Gives the text of a cell. Files with changes that are not saved get "* " before the file name.
    [[nodiscard]] std::string_view cell(std::size_t row, std::size_t column) const override;

    /// Gives the dirty color for the file-name cells of changed files.
    [[nodiscard]] std::optional<dc::ui::Color> cell_color(std::size_t row, std::size_t column) const override;

    /// Sorts the rows by a column: numbers by value, other text without case. The sort is stable.
    void sort(std::size_t column, bool ascending) override;

private:
    /// Gives the text of a cell for a file.
    [[nodiscard]] std::string text_of(std::size_t file, std::size_t column) const;

    const Session& session_;
    std::vector<FileColumn> columns_;
    std::vector<std::optional<Template>> templates_;
    std::vector<std::size_t> order_;
    std::optional<dc::ui::Color> dirty_color_;
    mutable std::string cell_;
};

}  // namespace label::app
