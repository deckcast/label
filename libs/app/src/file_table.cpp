// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/app/file_table.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>

namespace label::app {

namespace {

/// Gives the leading number of a text for a numeric sort, for example 3 from "3/12". Text with no number sorts
/// last.
double sort_number(std::string_view text) {
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    long long whole = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), whole);
    if (ec != std::errc{}) {
        return 1e300;
    }
    double value = static_cast<double>(whole);
    // A time "m:ss" sorts by seconds.
    if (end != text.data() + text.size() && *end == ':') {
        long long seconds = 0;
        std::from_chars(end + 1, text.data() + text.size(), seconds);
        value = value * 60.0 + static_cast<double>(seconds);
    }
    return value;
}

/// Gives a text in ASCII lower case, for a sort without case.
std::string fold(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

}  // namespace

/// Gives the default columns.
std::vector<FileColumn> default_columns() {
    return {
        {"File name", "%_filename%.%_ext%", 150, 2, false},
        {"Title", "%title%", 120, 2, false},
        {"Artist", "%artist%", 100, 1.5f, false},
        {"Album", "%album%", 100, 1.5f, false},
        {"Track", "%track%", 60, 0, true},
        {"Year", "%year%", 56, 0, true},
        {"Genre", "%genre%", 96, 0, false},
        {"Length", "%_length%", 64, 0, true},
        {"Library", "%_library%", 64, 0, false},
    };
}

/// Makes the model and compiles the column formats.
FileTableModel::FileTableModel(const Session& session, std::vector<FileColumn> columns)
    : session_(session), columns_(std::move(columns)) {
    for (const auto& c : columns_) {
        auto t = Template::compile(c.format);
        templates_.push_back(t.ok() ? std::optional<Template>(std::move(t).value()) : std::nullopt);
    }
    refresh();
}

/// Gives the dc::ui columns.
std::vector<dc::ui::Column> FileTableModel::table_columns() const {
    std::vector<dc::ui::Column> out;
    for (const auto& c : columns_) {
        dc::ui::Column col;
        col.title = c.title;
        col.width = c.width;
        col.flex = c.flex;
        col.numeric = c.numeric;
        col.align = c.numeric ? dc::ui::TextAlign::right : dc::ui::TextAlign::left;
        out.push_back(std::move(col));
    }
    return out;
}

/// Adds rows for new files and drops rows of removed files.
void FileTableModel::refresh() {
    const std::size_t n = session_.size();
    std::erase_if(order_, [n](std::size_t f) { return f >= n; });
    std::vector<bool> present(n, false);
    for (std::size_t f : order_) {
        present[f] = true;
    }
    for (std::size_t f = 0; f < n; ++f) {
        if (!present[f]) {
            order_.push_back(f);
        }
    }
}

/// Finds the row of a file.
std::optional<std::size_t> FileTableModel::row_of_file(std::size_t file) const noexcept {
    const auto it = std::find(order_.begin(), order_.end(), file);
    if (it == order_.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(it - order_.begin());
}

/// Evaluates the column format for a file.
std::string FileTableModel::text_of(std::size_t file, std::size_t column) const {
    if (column >= templates_.size() || file >= session_.size()) {
        return {};
    }
    if (!templates_[column]) {
        return "?";
    }
    return templates_[column]->evaluate(FileFields(session_.files()[file]));
}

/// Gives the text of a cell.
std::string_view FileTableModel::cell(std::size_t row, std::size_t column) const {
    if (row >= order_.size()) {
        return {};
    }
    const std::size_t file = order_[row];
    cell_ = text_of(file, column);
    if (column == 0 && session_.files()[file].dirty()) {
        cell_.insert(0, "* ");
    }
    return cell_;
}

/// Colors the file name of changed files.
std::optional<dc::ui::Color> FileTableModel::cell_color(std::size_t row, std::size_t column) const {
    if (column == 0 && row < order_.size() && session_.files()[order_[row]].dirty()) {
        return dirty_color_;
    }
    return std::nullopt;
}

/// Sorts the rows by the text or the number of a column.
void FileTableModel::sort(std::size_t column, bool ascending) {
    if (column >= columns_.size()) {
        return;
    }
    const bool numeric = columns_[column].numeric;
    std::vector<std::pair<std::string, double>> keys(session_.size());
    for (std::size_t f : order_) {
        std::string text = text_of(f, column);
        keys[f].second = numeric ? sort_number(text) : 0.0;
        keys[f].first = numeric ? std::string{} : fold(std::move(text));
    }
    std::stable_sort(order_.begin(), order_.end(), [&](std::size_t a, std::size_t b) {
        const auto& ka = keys[a];
        const auto& kb = keys[b];
        if (numeric) {
            return ascending ? ka.second < kb.second : kb.second < ka.second;
        }
        return ascending ? ka.first < kb.first : kb.first < ka.first;
    });
}

}  // namespace label::app
