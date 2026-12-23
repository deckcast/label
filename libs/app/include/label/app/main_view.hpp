// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The main view of Label: the menu bar, the toolbar, the tag panel with the cover, the file list and the status
/// bar. The view works on a dc::ui::Root, so tests can use it without a native window.

#include <label/app/file_table.hpp>
#include <label/model/library_link.hpp>
#include <label/model/session.hpp>

#include <deckcast/app/command.hpp>
#include <deckcast/base/about.hpp>
#include <deckcast/base/thread_pool.hpp>
#include <deckcast/ui/ui.hpp>
#include <label/model/types.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace label::app {

/// The default format string of Tag - File name. The value is the default of the reference program.
inline constexpr std::string_view default_name_format = "%artist% - %title%";

/// The default pattern of File name - Tag. The value is the default of the reference program.
inline constexpr std::string_view default_name_pattern = "%artist% - %title%";

/// One field of the tag panel: a caption, the field name and the share of a row.
struct PanelField {
    std::string caption;   ///< The text above the field, for example "Album artist".
    std::string field;     ///< The field name, for example "ALBUMARTIST".
    f32 width{430};        ///< The width in logical pixels at 100%.
    bool row_start{true};  ///< True when the field starts a new row. False puts it on the row of the field before.
};

/// Gives the default fields of the tag panel. The sizes follow the tag panel of the reference program.
[[nodiscard]] std::vector<PanelField> default_panel_fields();

/// The main view. It builds its widgets into a Root and keeps them in step with a Session.
class MainView {
public:
    /// Builds the view in the root for the session. The session must live longer than the view.
    MainView(dc::ui::Root& root, Session& session);

    /// Frees the view. The widgets stay in the root.
    ~MainView();

    MainView(const MainView&) = delete;
    MainView& operator=(const MainView&) = delete;

    /// Adds files and folders to the session and shows them. Errors are shown in a dialog.
    void open(const std::vector<std::filesystem::path>& paths);

    /// Gives the indices of the selected files, in file order.
    [[nodiscard]] std::vector<usize> selected_files() const;

    /// Selects one file by its index, or nothing with RowList::no_row.
    void select_file(usize file);

    /// Selects all files.
    void select_all();

    /// Puts the edits of the tag panel into the session as changes that are not saved yet. Gives false and shows
    /// the error when a value is not valid, for example "x" for Track.
    bool apply_panel();

    /// Applies the tag panel and saves the selected files.
    void save();

    /// Applies the tag panel and saves all changed files.
    void save_all();

    /// Undoes the last step.
    void undo();

    /// Does the last undone step again.
    void redo();

    /// Gives the selected files their tags from disk again.
    void revert();

    /// Removes the selected files from the list. Changes that are not saved are lost.
    void remove_selected();

    /// Shows the system dialog that asks for a folder to open.
    void show_open_dialog();

    /// Shows the system dialog that asks for a folder (true) or for audio files (false), and opens the choice.
    void show_open(bool folder);

    /// Shows the Tag - File name dialog for the selected files.
    void show_tag_to_filename();

    /// Shows the File name - Tag dialog for the selected files.
    void show_filename_to_tag();

    /// Gives the commands of the program, for the menus, the hot keys and the tests.
    [[nodiscard]] const dc::app::CommandTable& commands() const noexcept { return commands_; }

    /// Updates the colors that the view keeps. Call it after the theme of the root changed.
    void update_colors();

    /// Applies the tag panel and tells if the program can close. When files have changes that are not saved, it shows
    /// a dialog and gives false. The dialog calls quit when the user chooses to close.
    bool can_close(std::function<void()> quit);

    /// Connects the view and the session to a database. The view keeps the link. A link that was open before closes.
    void connect_library(std::unique_ptr<LibraryLink> link);

    /// Closes the database. Label then works with the files only.
    void disconnect_library();

    /// Gives the open database, or nullptr when no database is connected.
    [[nodiscard]] LibraryLink* library() const noexcept { return library_.get(); }

    /// Shows the dialog that asks which database to connect (Library, Database...). Label shows it when it starts.
    /// The buttons connect the shared DeckCast library, connect a database file, or keep the files only. While a
    /// database is connected, the dialog also has Disconnect.
    void show_database_dialog();

    /// Adds the selected files to the shared library (Library, Add to library, Ctrl+L).
    void add_to_library();

    /// Asks for a CSV file with the system dialog. Export writes the selected files. Import puts the values into the
    /// open files with the same path.
    void show_csv_dialog(bool export_files);

    /// Sets the function that runs a task on the UI thread, for example dc::ui::App::post. With it, the cover box
    /// decodes covers on a background thread. Without it, the cover decodes at once, as in the tests.
    void set_ui_poster(std::function<void(std::function<void()>)> post);

    /// Gives the menu bar.
    [[nodiscard]] dc::app::CommandMenuBar& menu_bar() const noexcept { return *menu_bar_; }

    /// Makes a JPEG or PNG file the front cover of the selected files, as one undo step. A file dropped on the cover
    /// box does this. Gives false and shows a message when no file is selected or the file is not a JPEG or PNG.
    bool set_cover_from_file(const std::filesystem::path& file);

    /// Gives the cover box.
    [[nodiscard]] dc::ui::ImageView& cover() const noexcept { return *cover_; }

    /// Sets the data of the About box (Help, About DeckCast Label). The program gives the data that dc_add_about makes.
    void set_about(dc::AboutInfo about) { about_ = std::move(about); }

    /// Shows the About box (Help, About DeckCast Label): the version, the source code URL, the licence text and the
    /// third-party components with their notices.
    void show_about();

    /// Sets the function of File, Exit (Ctrl+Q). It must ask can_close first.
    void on_exit(std::function<void()> fn) { on_exit_ = std::move(fn); }

    /// Sets the function of View, Dark or light mode (Ctrl+Shift+D). It must call update_colors after the change.
    void on_toggle_mode(std::function<void()> fn) { on_toggle_mode_ = std::move(fn); }

    /// Gives the text of the status bar, for tests.
    [[nodiscard]] std::string status_text() const;

    /// Gives the text of a tag panel field, for tests. Gives an empty text for a field that is not in the panel.
    [[nodiscard]] std::string panel_text(std::string_view field) const;

    /// Sets the text of a tag panel field, as if the user typed it.
    void set_panel_text(std::string_view field, std::string text);

    /// Gives the table of the file list.
    [[nodiscard]] dc::ui::Table& table() const noexcept { return *table_; }

private:
    struct Field;

    /// Fills the command table.
    void add_commands();

    /// Adds an icon button for a command to the toolbar. The name is for the tooltip and for screen readers.
    void add_tool_icon(dc::ui::Toolbar& toolbar, dc::ui::Icon icon, const char* command, const char* name);

    /// Adds a text button for a command to the toolbar.
    void add_tool_button(dc::ui::Toolbar& toolbar, const char* command, const char* name);

    /// Builds the widget tree.
    void build();

    /// Builds the tag panel and gives it.
    std::unique_ptr<dc::ui::Widget> build_panel();

    /// Shows the files of the session after it changed.
    void refresh();

    /// Fills the tag panel from the selected files.
    void load_panel();

    /// Shows a picture in the cover box, or the placeholder text when there is no picture.
    void show_cover(const dc::tags::Picture* picture, std::string placeholder);

    /// Updates the status bar.
    void update_status();

    /// Shows a dialog with the files of a report that failed. Does nothing when the report has no errors.
    void show_report(const std::string& title, const Report& report);

    /// Shows a dialog with one message.
    void show_message(const std::string& title, const std::string& message);

    /// Shows a dialog that asks for a format string, shows the result for the first file, and runs an action.
    void show_format_dialog(const std::string& title, const std::string& prompt, std::string initial,
                            std::function<std::string(const std::string&)> preview,
                            std::function<void(const std::string&)> action);

    dc::ui::Root& root_;
    Session& session_;
    dc::app::CommandTable commands_;
    std::shared_ptr<FileTableModel> model_;
    dc::ui::Table* table_{nullptr};
    dc::ui::StatusBar* status_{nullptr};
    dc::ui::ImageView* cover_{nullptr};
    dc::AboutInfo about_;
    dc::app::CommandMenuBar* menu_bar_{nullptr};
    dc::ui::Label* cover_text_{nullptr};
    std::vector<std::unique_ptr<Field>> fields_;
    std::vector<usize> panel_files_;
    std::string name_format_{default_name_format};
    std::string name_pattern_{default_name_pattern};
    std::string last_folder_;
    std::function<void()> on_exit_;
    std::function<void()> on_toggle_mode_;
    std::unique_ptr<LibraryLink> library_;
    std::function<void(std::function<void()>)> post_;
    u64 cover_generation_{0};
    std::shared_ptr<int> alive_{std::make_shared<int>(0)};
    std::unique_ptr<dc::ThreadPool> decoder_;  // Last: its destructor waits for the decode thread.
};

}  // namespace label::app
