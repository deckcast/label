// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

#include <label/app/main_view.hpp>

#include <label/model/convert.hpp>
#include <label/model/fields.hpp>
#include <label/model/picture.hpp>

#include <deckcast/base/path.hpp>
#include <deckcast/base/thread_pool.hpp>
#include <deckcast/db/profile.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>

namespace label::app {

namespace ui = dc::ui;

/// The widgets and the state of one tag panel field.
struct MainView::Field {
    std::string name;                 ///< The canonical field name.
    ui::TextField* text{nullptr};     ///< The text field.
    std::string shown;                ///< The text that load_panel() put in the field.
    std::vector<std::string> values;  ///< The values of the selected files, for the drop-down menu.
};

/// The bytes of a cover and the result of its decode, shared between the UI thread and the decode thread.
struct CoverJob {
    std::vector<std::byte> data;               ///< A copy of the image file.
    std::string mime_type;                     ///< The MIME type from the tag.
    dc::Result<ui::Image> image{ui::Image{}};  ///< The decoded image, or the error.
};

/// Gives the default panel fields.
std::vector<PanelField> default_panel_fields() {
    return {
        {"Title", "TITLE", 430, true},       {"Artist", "ARTIST", 430, true},
        {"Album", "ALBUM", 430, true},       {"Year", "YEAR", 100, true},
        {"Track", "TRACK", 100, false},      {"Genre", "GENRE", 210, false},
        {"Comment", "COMMENT", 430, true},   {"Album artist", "ALBUMARTIST", 430, true},
        {"Composer", "COMPOSER", 430, true}, {"Disc number", "DISCNUMBER", 136, true},
        {"BPM", "BPM", 136, false},          {"Key", "INITIALKEY", 138, false},
    };
}

/// Builds the view.
MainView::MainView(ui::Root& root, Session& session) : root_(root), session_(session) {
    model_ = std::make_shared<FileTableModel>(session_, default_columns());
    build();
    refresh();
}

/// Frees the view.
/// Disconnects the session from the database before the link closes.
MainView::~MainView() {
    session_.set_library(nullptr);
}

/// Builds the menu bar, the toolbar, the panes and the status bar.
void MainView::build() {
    auto& page = root_.set_content(std::make_unique<ui::Stack>(ui::Axis::vertical));
    page.set_align(ui::Align::stretch);

    menu_bar_ = &page.emplace<ui::MenuBar>(std::vector<ui::MenuTitle>{
        {"File",
         {
             {"Open folder...", [this] { show_open_dialog(); }, "Ctrl+O"},
             {"Open files...", [this] { show_open(false); }, "Ctrl+Shift+O"},
             {"Save", [this] { save(); }, "Ctrl+S"},
             {"Save all", [this] { save_all(); }, "Ctrl+Shift+S"},
             {"Revert to saved", [this] { revert(); }},
             {"Remove from list", [this] { remove_selected(); }, "Del"},
             {"Exit",
              [this] {
                  if (on_quit_) {
                      on_quit_();
                  }
              },
              "Ctrl+Q"},
         }},
        {"Edit",
         {
             {"Undo", [this] { undo(); }, "Ctrl+Z"},
             {"Redo", [this] { redo(); }, "Ctrl+Y"},
             {"Select all", [this] { select_all(); }, "Ctrl+A"},
         }},
        {"Convert",
         {
             {"Tag - File name...", [this] { show_tag_to_filename(); }, "Alt+1"},
             {"File name - Tag...", [this] { show_filename_to_tag(); }, "Alt+2"},
         }},
        {"Library",
         {
             {"Database...", [this] { show_database_dialog(); }},
             ui::MenuItem::separator(),
             {"Add to library", [this] { add_to_library(); }, "Ctrl+L"},
             {"Import Mp3tag CSV...", [this] { show_csv_dialog(false); }},
             {"Export Mp3tag CSV...", [this] { show_csv_dialog(true); }},
         }},
        {"View",
         {
             {"Dark or light mode", [this] { toggle_mode(); }, "Ctrl+Shift+D"},
         }},
        {"Help",
         {
             {"About DeckCast Label", [this] { show_about(); }},
         }},
    });

    // Files and folders dropped anywhere in the window open. A picture dropped on the cover box is the new cover.
    page.on_drop_files([this](ui::Context&, const std::vector<std::filesystem::path>& files) { open(files); });

    menu_bar_->on_before_open([this](std::size_t menu) { update_menu(menu); });

    auto& toolbar = page.emplace<ui::Toolbar>();
    auto& open = toolbar.emplace<ui::IconButton>(ui::Icon::open_folder, false, 32.0f);
    open.set_tooltip("Open folder (Ctrl+O)");
    open.set_accessible_name("Open folder");
    open.on_click([this] { show_open_dialog(); });
    auto& save_button = toolbar.emplace<ui::IconButton>(ui::Icon::save, false, 32.0f);
    save_button.set_tooltip("Save (Ctrl+S)");
    save_button.set_accessible_name("Save");
    save_button.on_click([this] { save(); });
    toolbar.add_separator();
    toolbar.emplace<ui::Button>("Undo").on_click([this] { undo(); });
    toolbar.emplace<ui::Button>("Redo").on_click([this] { redo(); });
    toolbar.add_separator();
    toolbar.emplace<ui::Button>("Tag - File name").on_click([this] { show_tag_to_filename(); });
    toolbar.emplace<ui::Button>("File name - Tag").on_click([this] { show_filename_to_tag(); });

    auto& split = page.emplace<ui::Splitter>(ui::Axis::horizontal);
    split.set_flex(1);
    split.set_ratio(0.35f);
    split.set_min_pane(300);
    split.set_first(build_panel());

    auto table = std::make_unique<ui::Table>(model_->table_columns(), model_, ui::SelectionMode::multiple);
    table_ = table.get();
    table_->set_accessible_name("Files");
    table_->set_grid_lines(ui::GridLines::both);
    table_->on_selection_change([this] {
        (void)apply_panel();
        load_panel();
        update_status();
    });
    table_->on_sort([this](std::size_t, bool) { load_panel(); });
    split.set_second(std::move(table));

    status_ = &page.emplace<ui::StatusBar>();
}

/// Builds the tag panel: the fields in rows and the cover box below them.
std::unique_ptr<ui::Widget> MainView::build_panel() {
    auto view = std::make_unique<ui::ScrollView>();
    view->set_accessible_name("Tag panel");
    auto& column = view->set_content(std::make_unique<ui::Stack>(ui::Axis::vertical, 8.0f));
    column.set_padding({12, 12, 16, 12});
    column.set_align(ui::Align::stretch);

    ui::Stack* row = nullptr;
    for (const PanelField& pf : default_panel_fields()) {
        if (pf.row_start || row == nullptr) {
            row = &column.emplace<ui::Stack>(ui::Axis::horizontal, 10.0f);
        }
        auto& cell = row->emplace<ui::Stack>(ui::Axis::vertical, 4.0f);
        cell.set_align(ui::Align::stretch);
        if (pf.width >= 430) {
            cell.set_flex(1);
        } else {
            cell.set_fixed_size({pf.width, 0});
        }
        cell.emplace<ui::Label>(pf.caption, ui::TextRole::caption);
        auto& line = cell.emplace<ui::Stack>(ui::Axis::horizontal, 2.0f);
        line.set_align(ui::Align::center);
        auto field = std::make_unique<Field>();
        field->name = canonical_field(pf.field);
        auto& text = line.emplace<ui::TextField>();
        text.set_flex(1);
        text.set_accessible_name(pf.caption);
        text.on_submit([this](const std::string&) {
            if (apply_panel()) {
                load_panel();
            }
        });
        field->text = &text;
        auto& more = line.emplace<ui::IconButton>(ui::Icon::chevron_down, false, 24.0f);
        more.set_accessible_name(pf.caption + " values");
        more.set_tooltip("Values");
        Field* f = field.get();
        more.on_click([this, f, &more] {
            std::vector<ui::MenuItem> items;
            items.emplace_back(std::string(keep_text), [f] { f->text->set_text(f->shown); });
            items.emplace_back(std::string(blank_text), [f] { f->text->set_text(std::string(blank_text)); });
            for (const auto& v : f->values) {
                items.emplace_back(v, [f, v] { f->text->set_text(v); });
            }
            const ui::Rect b = more.bounds();
            ui::Menu::open_at(root_.context(), {b.x, b.bottom()}, std::move(items));
        });
        fields_.push_back(std::move(field));
    }

    column.emplace<ui::Label>("Cover", ui::TextRole::caption);
    auto& cover_row = column.emplace<ui::Stack>(ui::Axis::horizontal, 12.0f);
    cover_row.set_align(ui::Align::start);
    cover_ = &cover_row.emplace<ui::ImageView>(160.0f);
    cover_->on_drop_files([this](ui::Context&, const std::vector<std::filesystem::path>& files) {
        if (!files.empty()) {
            (void)set_cover_from_file(files.front());
        }
    });
    cover_text_ = &cover_row.emplace<ui::Label>("", ui::TextRole::small);
    cover_text_->set_wrap(true);
    cover_text_->set_flex(1);
    return view;
}

/// Opens files and folders.
void MainView::open(const std::vector<std::filesystem::path>& paths) {
    if (!paths.empty()) {
        last_folder_ = dc::path_to_utf8(paths.front());
    }
    const Report report = session_.add(paths);
    refresh();
    show_report("Some files could not be opened", report);
}

/// Gives the selected files.
std::vector<std::size_t> MainView::selected_files() const {
    std::vector<std::size_t> files;
    for (std::size_t row : table_->selected_rows()) {
        files.push_back(model_->file_of_row(row));
    }
    std::sort(files.begin(), files.end());
    return files;
}

/// Selects one file.
void MainView::select_file(std::size_t file) {
    const auto row = file == ui::RowList::no_row ? std::optional<std::size_t>{} : model_->row_of_file(file);
    table_->select(root_.context(), row ? *row : ui::RowList::no_row);
}

/// Selects all rows, as Ctrl+A in the list does.
void MainView::select_all() {
    if (model_->row_count() == 0) {
        return;
    }
    root_.set_focus(table_);
    ui::KeyEvent ctrl_a;
    ctrl_a.key = ui::Key::other;
    ctrl_a.character = 'a';
    ctrl_a.text = "a";
    ctrl_a.modifiers = ui::mod_control;
    (void)root_.dispatch(ctrl_a);
}

/// Puts the edits of the panel into the session.
bool MainView::apply_panel() {
    if (panel_files_.empty()) {
        return true;
    }
    std::vector<std::pair<std::string, std::optional<std::string>>> edits;
    for (const auto& f : fields_) {
        const std::string& text = f->text->text();
        if (text == f->shown) {
            continue;
        }
        if (text == keep_text) {
            continue;
        }
        edits.emplace_back(f->name, text == blank_text ? std::string{} : text);
    }
    if (edits.empty()) {
        return true;
    }
    auto ok = session_.set_fields(panel_files_, edits);
    if (!ok.ok()) {
        show_message("The tags were not changed", ok.error().message);
        return false;
    }
    for (const auto& f : fields_) {
        if (f->text->text() != keep_text) {
            f->shown = f->text->text() == blank_text ? std::string{} : f->text->text();
        }
    }
    refresh();
    return true;
}

/// Saves the selected files.
void MainView::save() {
    if (!apply_panel()) {
        return;
    }
    const Report report = session_.save(selected_files());
    refresh();
    load_panel();
    show_report("Some files could not be saved", report);
}

/// Saves all changed files.
void MainView::save_all() {
    if (!apply_panel()) {
        return;
    }
    const Report report = session_.save_all();
    refresh();
    load_panel();
    show_report("Some files could not be saved", report);
}

/// Undoes the last step.
void MainView::undo() {
    (void)apply_panel();
    const Report report = session_.undo();
    refresh();
    load_panel();
    show_report("Undo did not finish", report);
}

/// Does the last undone step again.
void MainView::redo() {
    (void)apply_panel();
    const Report report = session_.redo();
    refresh();
    load_panel();
    show_report("Redo did not finish", report);
}

/// Gives the selected files their saved tags again.
void MainView::revert() {
    session_.revert(selected_files());
    refresh();
    load_panel();
}

/// Removes the selected files from the list.
void MainView::remove_selected() {
    const auto files = selected_files();
    if (files.empty()) {
        return;
    }
    panel_files_.clear();
    session_.remove(files);
    model_ = std::make_shared<FileTableModel>(session_, default_columns());
    table_->set_model(root_.context(), model_);
    refresh();
    load_panel();
}

/// Asks for a folder or a file.
void MainView::show_open_dialog() {
    show_open(true);
}

/// Shows the system dialog to choose a folder, or audio files, and opens the choice.
void MainView::show_open(bool folder) {
    ui::FileDialogOptions options;
    options.mode = folder ? ui::FileDialogMode::folder : ui::FileDialogMode::open;
    options.multiple = !folder;
    options.title = folder ? "Open folder" : "Open files";
    options.accept_label = "Open";
    options.folder = dc::path_from_utf8(last_folder_);
    if (!folder) {
        options.filters = {{"Audio files",
                            {"*.mp3", "*.flac", "*.ogg", "*.oga", "*.opus", "*.m4a", "*.mp4", "*.wav", "*.aif",
                             "*.aiff", "*.wma", "*.ape", "*.wv", "*.mpc", "*.tta", "*.dsf", "*.dff", "*.mka"}},
                           {"All files", {}}};
    }
    ui::show_file_dialog(root_.context(), std::move(options), [this](ui::FileDialogResult result) {
        if (result.status == ui::FileDialogStatus::chosen && !result.paths.empty()) {
            open(result.paths);
        } else if (result.status == ui::FileDialogStatus::failed) {
            show_message("The dialog did not open", result.message);
        }
    });
}

/// Shows a dialog for a format string with a live preview.
void MainView::show_format_dialog(const std::string& title, const std::string& prompt, std::string initial,
                                  std::function<std::string(const std::string&)> preview,
                                  std::function<void(const std::string&)> action) {
    auto dialog = std::make_unique<ui::Dialog>(title, 520.0f);
    auto& body = dialog->set_body(std::make_unique<ui::Stack>(ui::Axis::vertical, 8.0f));
    body.set_align(ui::Align::stretch);
    body.emplace<ui::Label>(prompt, ui::TextRole::caption).set_wrap(true);
    auto& format = body.emplace<ui::TextField>(initial);
    format.set_accessible_name("Format string");
    body.emplace<ui::Label>("Preview", ui::TextRole::caption);
    auto& result = body.emplace<ui::Label>(preview(initial), ui::TextRole::body);
    result.set_wrap(true);
    ui::Label* result_ptr = &result;
    ui::TextField* field = &format;
    format.on_change([this, result_ptr, preview](const std::string& text) {
        result_ptr->set_text(preview(text));
        root_.context().invalidate_layout();
    });
    dialog->add_button("Cancel", {}, ui::DialogButton::cancel);
    dialog->add_button("OK", [field, action] { action(field->text()); }, ui::DialogButton::accept);
    ui::Dialog::show(root_.context(), std::move(dialog));
    root_.set_focus(field, true);
}

/// Shows the Tag - File name dialog.
void MainView::show_tag_to_filename() {
    if (!apply_panel()) {
        return;
    }
    const auto files = selected_files();
    if (files.empty()) {
        show_message("Tag - File name", "Select the files to rename first.");
        return;
    }
    show_format_dialog(
        "Tag - File name", "Format string for the new file names. The extension stays.", name_format_,
        [this, files](const std::string& text) {
            auto t = Template::compile(text);
            if (!t.ok()) {
                return t.error().message;
            }
            return session_.file_name_from_tags(files.front(), t.value());
        },
        [this, files](const std::string& text) {
            auto t = Template::compile(text);
            if (!t.ok()) {
                show_message("Tag - File name", t.error().message);
                return;
            }
            name_format_ = text;
            const Report report = session_.rename_from_tags(files, t.value());
            refresh();
            show_report("Some files were not renamed", report);
        });
}

/// Shows the File name - Tag dialog.
void MainView::show_filename_to_tag() {
    if (!apply_panel()) {
        return;
    }
    const auto files = selected_files();
    if (files.empty()) {
        show_message("File name - Tag", "Select the files first.");
        return;
    }
    show_format_dialog(
        "File name - Tag", "Pattern of the file names. %dummy% skips text. Use / for folder names.", name_pattern_,
        [this, files](const std::string& text) {
            auto p = FileNamePattern::compile(text);
            if (!p.ok()) {
                return p.error().message;
            }
            std::filesystem::path stem = session_.files()[files.front()].path;
            stem.replace_extension();
            std::string name = dc::path_to_utf8(stem);
            std::replace(name.begin(), name.end(), '\\', '/');
            auto values = p.value().match(name);
            if (!values.ok()) {
                return values.error().message;
            }
            std::string out;
            for (const auto& [field, value] : values.value()) {
                if (!out.empty()) {
                    out += "\n";
                }
                out += field + ": " + value;
            }
            return out;
        },
        [this, files](const std::string& text) {
            auto p = FileNamePattern::compile(text);
            if (!p.ok()) {
                show_message("File name - Tag", p.error().message);
                return;
            }
            name_pattern_ = text;
            const Report report = session_.filename_to_tags(files, p.value());
            refresh();
            load_panel();
            show_report("Some file names do not match the pattern", report);
        });
}

/// Changes between dark and light mode.
void MainView::toggle_mode() {
    const ui::Theme& now = root_.context().theme();
    root_.context().set_theme(
        ui::Theme::make(ui::Product::label, now.mode == ui::Mode::dark ? ui::Mode::light : ui::Mode::dark));
    model_->set_dirty_color(root_.context().theme().colors.accent);
    root_.context().invalidate();
}

/// Runs a keyboard shortcut.
bool MainView::handle_shortcut(const ui::KeyEvent& e) {
    if (e.type != ui::KeyType::down) {
        return false;
    }
    const bool ctrl = (e.modifiers & ui::mod_control) != 0;
    const bool shift = (e.modifiers & ui::mod_shift) != 0;
    const bool alt = (e.modifiers & ui::mod_alt) != 0;
    if (ctrl && shift && e.character == 'o') {
        show_open(false);
    } else if (ctrl && e.character == 'o') {
        show_open_dialog();
    } else if (ctrl && shift && e.character == 's') {
        save_all();
    } else if (ctrl && e.character == 's') {
        save();
    } else if (ctrl && e.character == 'z') {
        undo();
    } else if (ctrl && e.character == 'y') {
        redo();
    } else if (ctrl && shift && e.character == 'd') {
        toggle_mode();
    } else if (ctrl && e.character == 'q') {
        if (on_quit_) {
            on_quit_();
        }
    } else if (ctrl && e.character == 'l') {
        add_to_library();
    } else if (alt && e.character == '1') {
        show_tag_to_filename();
    } else if (alt && e.character == '2') {
        show_filename_to_tag();
    } else if (!ctrl && !alt && e.key == ui::Key::del) {
        remove_selected();
    } else {
        return false;
    }
    return true;
}

/// Gives the status bar text.
std::string MainView::status_text() const {
    return status_->left() + " | " + status_->right();
}

/// Gives the text of a panel field.
std::string MainView::panel_text(std::string_view field) const {
    const std::string name = canonical_field(field);
    for (const auto& f : fields_) {
        if (f->name == name) {
            return f->text->text();
        }
    }
    return {};
}

/// Types text into a panel field.
void MainView::set_panel_text(std::string_view field, std::string text) {
    const std::string name = canonical_field(field);
    for (const auto& f : fields_) {
        if (f->name == name) {
            f->text->set_text(std::move(text));
        }
    }
}

/// Shows the files again after the session changed.
void MainView::refresh() {
    const std::size_t before = table_->row_count();
    model_->set_dirty_color(root_.context().theme().colors.accent);
    model_->refresh();
    if (table_->row_count() != before) {
        table_->rows_changed(root_.context());
    }
    root_.context().invalidate_layout();
    root_.context().invalidate();
    update_status();
}

/// Fills the panel from the selected files.
void MainView::load_panel() {
    panel_files_ = selected_files();
    const bool any = !panel_files_.empty();
    for (const auto& f : fields_) {
        const MergedField merged = session_.merged(panel_files_, f->name);
        f->values = merged.values;
        f->shown = merged.differs ? std::string(keep_text) : merged.value;
        f->text->set_text(f->shown);
        f->text->set_enabled(any);
    }
    // The cover: the front cover, or the first picture when there is no front cover.
    int state = 0;
    std::string text;
    const dc::tags::Picture* first = nullptr;
    for (std::size_t i : panel_files_) {
        const auto& tags = session_.files()[i].tags;
        const dc::tags::Picture* pic = tags.find_picture(dc::tags::PictureType::front_cover);
        if (pic == nullptr && !tags.pictures.empty()) {
            pic = &tags.pictures.front();
        }
        if (i == panel_files_.front()) {
            first = pic;
            state = pic ? 1 : 0;
        } else if ((pic == nullptr) != (first == nullptr) || (pic && first && pic->data != first->data)) {
            state = 2;
            break;
        }
    }
    if (state == 1 && first) {
        text = std::string(dc::tags::to_string(first->type)) + ": " + describe_picture(first->data);
    } else if (state == 2) {
        text = std::string(keep_text);
    }
    cover_text_->set_text(text);
    show_cover(state == 1 ? first : nullptr, !any ? "" : state == 2 ? "Different covers" : "No cover");
    root_.context().invalidate_layout();
    root_.context().invalidate();
}

/// Updates the status bar.
void MainView::update_status() {
    const std::size_t total = session_.size();
    const std::size_t selected = table_->selected_rows().size();
    std::string left = std::to_string(total) + (total == 1 ? " file" : " files");
    if (selected > 0) {
        left += ", " + std::to_string(selected) + " selected";
    }
    const std::size_t dirty = session_.dirty_count();
    status_->set_left(left);
    std::string right = dirty == 0 ? std::string("All saved") : std::to_string(dirty) + " not saved";
    right += library_ != nullptr ? " | Database: " + library_->name() : " | No database";
    status_->set_right(right);
}

/// Shows the failed files of a report.
void MainView::show_report(const std::string& title, const Report& report) {
    if (report.ok()) {
        return;
    }
    std::string text;
    constexpr std::size_t kShown = 8;
    for (std::size_t i = 0; i < report.errors.size() && i < kShown; ++i) {
        const auto& e = report.errors[i];
        text += dc::path_to_utf8(e.path.filename()) + ": " + e.error.message + "\n";
    }
    if (report.errors.size() > kShown) {
        text += "And " + std::to_string(report.errors.size() - kShown) + " more files.";
    }
    show_message(title, text);
}

/// Shows a message dialog.
void MainView::show_message(const std::string& title, const std::string& message) {
    auto dialog = std::make_unique<ui::Dialog>(title, 460.0f);
    dialog->set_body(std::make_unique<ui::Label>(message)).set_wrap(true);
    dialog->add_button("OK", {}, ui::DialogButton::accept);
    ui::Dialog::show(root_.context(), std::move(dialog));
}

/// Connects the view and the session to a database, and closes the database that was open before.
void MainView::connect_library(std::unique_ptr<LibraryLink> link) {
    session_.set_library(link.get());
    library_ = std::move(link);
    refresh();
}

/// Disconnects the session and closes the database.
void MainView::disconnect_library() {
    session_.set_library(nullptr);
    library_.reset();
    refresh();
}

/// Asks which database to connect: the shared library, a database file, or none.
void MainView::show_database_dialog() {
    auto dialog = std::make_unique<ui::Dialog>("Connect to a database?", 580.0f);
    dialog
        ->set_body(std::make_unique<ui::Label>("A database keeps your library and shares it with the other DeckCast "
                                               "programs. Without one, Label works with the files only."))
        .set_wrap(true);
    if (library_ != nullptr) {
        dialog->add_button("Disconnect", [this] { disconnect_library(); });
    }
    dialog->add_button("No database", {}, ui::DialogButton::cancel);
    dialog->add_button("Choose database file...", [this] {
        ui::FileDialogOptions options;
        options.mode = ui::FileDialogMode::open;
        options.title = "Choose database file";
        options.filters = {{"Databases", {"*.sqlite", "*.db"}}, {"All files", {}}};
        ui::show_file_dialog(root_.context(), std::move(options), [this](ui::FileDialogResult r) {
            if (r.status == ui::FileDialogStatus::failed) {
                show_message("The dialog did not open", r.message);
                return;
            }
            if (r.status != ui::FileDialogStatus::chosen || r.paths.empty()) {
                return;
            }
            dc::db::Config config;
            config.file = r.paths.front();
            config.create = false;
            auto link = LibraryLink::open(config, "");
            if (!link.ok()) {
                show_message("The database did not open", link.error().message);
                return;
            }
            connect_library(std::move(link).value());
        });
    });
    auto& shared = dialog->add_button(
        "Shared DeckCast library",
        [this] {
            auto link = LibraryLink::open_shared();
            if (!link.ok()) {
                show_message("The database did not open", link.error().message);
                return;
            }
            connect_library(std::move(link).value());
        },
        ui::DialogButton::accept);
    shared.set_enabled(dc::db::find_profile().ok());
    ui::Dialog::show(root_.context(), std::move(dialog));
}

/// Adds the selected files to the shared library.
void MainView::add_to_library() {
    const auto files = selected_files();
    if (session_.library() == nullptr) {
        show_message("Add to library", "No database is connected. Select Library, Database... to connect one.");
        return;
    }
    if (files.empty()) {
        show_message("Add to library", "Select the files to add first.");
        return;
    }
    const Report report = session_.add_to_library(files);
    refresh();
    show_report("Some files were not added to the library", report);
}

/// Asks for a CSV file, then imports it into the open files or exports the selected files to it.
void MainView::show_csv_dialog(bool export_files) {
    const auto files = selected_files();
    if (export_files && files.empty()) {
        show_message("Export Mp3tag CSV", "Select the files to export first.");
        return;
    }
    if (!apply_panel()) {
        return;
    }
    ui::FileDialogOptions options;
    options.mode = export_files ? ui::FileDialogMode::save : ui::FileDialogMode::open;
    options.title = export_files ? "Export Mp3tag CSV" : "Import Mp3tag CSV";
    options.file_name = "export.csv";
    options.filters = {{"CSV files", {"*.csv"}}, {"All files", {}}};
    ui::show_file_dialog(root_.context(), std::move(options), [this, files, export_files](ui::FileDialogResult r) {
        if (r.status == ui::FileDialogStatus::failed) {
            show_message("The dialog did not open", r.message);
            return;
        }
        if (r.status != ui::FileDialogStatus::chosen || r.paths.empty()) {
            return;
        }
        if (export_files) {
            show_report("The CSV file was not written", session_.export_mp3tag_csv(files, r.paths.front()));
            return;
        }
        const Report report = session_.import_mp3tag_csv(r.paths.front());
        refresh();
        load_panel();
        show_report("Some rows were not imported", report);
    });
}

/// Sets the function that runs a task on the UI thread. With it, covers decode on a background thread.
void MainView::set_ui_poster(std::function<void(std::function<void()>)> post) {
    post_ = std::move(post);
    if (post_ && !decoder_) {
        decoder_ = std::make_unique<dc::ThreadPool>(1);
    }
}

/// Shows a picture in the cover box, or the placeholder text when there is no picture. Without a UI poster, the
/// decode runs now. With one, it runs on the decode thread, and only the newest decode goes to the box.
void MainView::show_cover(const dc::tags::Picture* picture, std::string placeholder) {
    const std::uint64_t generation = ++cover_generation_;
    cover_->clear_image();
    cover_->set_placeholder(ui::Icon::disc, picture != nullptr ? "Loading the cover" : std::move(placeholder));
    cover_->set_accessible_name("");
    if (picture == nullptr) {
        return;
    }
    auto job = std::make_shared<CoverJob>();
    job->data = picture->data;
    job->mime_type = picture->mime_type;
    const auto decode = [job] { job->image = ui::decode_image(job->data, job->mime_type); };
    const auto finish = [this, job, generation] {
        if (generation != cover_generation_) {
            return;
        }
        if (job->image.ok()) {
            cover_->set_image(std::move(job->image).value());
            cover_->set_accessible_name("Cover");
        } else {
            cover_->set_placeholder(ui::Icon::disc, "Cannot show the cover");
        }
        root_.context().invalidate();
    };
    if (!post_ || !decoder_) {
        decode();
        finish();
        return;
    }
    std::weak_ptr<int> alive = alive_;
    auto post = post_;
    (void)decoder_->submit([decode, finish, alive, post] {
        decode();
        post([finish, alive] {
            if (!alive.expired()) {
                finish();
            }
        });
    });
}

/// Turns the commands of a menu on or off just before the menu opens.
void MainView::update_menu(std::size_t menu) {
    if (menu == kLibraryMenu) {
        const bool selected = !table_->selected_rows().empty();
        (void)menu_bar_->set_item_enabled(kLibraryMenu, kAddToLibraryItem, library_ != nullptr && selected);
        (void)menu_bar_->set_item_enabled(kLibraryMenu, kExportCsvItem, selected);
    }
}

/// Shows the About box with the data of set_about. Without data, it shows the name of the program only.
void MainView::show_about() {
    dc::AboutInfo info = about_;
    if (info.product.empty()) {
        info.product = "DeckCast Label";
    }
    ui::show_about(root_.context(), std::move(info));
}

/// Makes a picture file the front cover of the selected files, as one undo step. Accepts JPEG and PNG files only.
bool MainView::set_cover_from_file(const std::filesystem::path& file) {
    const auto files = selected_files();
    if (files.empty()) {
        show_message("Set the cover", "Select the files first.");
        return false;
    }
    std::vector<std::byte> data;
    {
        std::ifstream in(file, std::ios::binary);
        for (char c = 0; in.get(c);) {
            data.push_back(static_cast<std::byte>(c));
        }
    }
    const auto info = inspect_picture(data);
    if (!info || (info->format != "JPEG" && info->format != "PNG")) {
        show_message("Set the cover", "The file is not a JPEG or PNG picture: " + dc::path_to_utf8(file.filename()));
        return false;
    }
    if (!apply_panel()) {
        return false;
    }
    dc::tags::Picture picture;
    picture.type = dc::tags::PictureType::front_cover;
    picture.mime_type = info->format == "PNG" ? "image/png" : "image/jpeg";
    picture.data = std::move(data);
    session_.set_front_cover(files, std::move(picture));
    refresh();
    load_panel();
    return true;
}

}  // namespace label::app
