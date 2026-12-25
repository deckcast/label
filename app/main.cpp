// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

// deckcast-label: the DeckCast Label tag editor. Give folders or files on the command line to open them.
// dc::app::Application reads the common options, such as --version.

#include <label/app/main_view.hpp>

#include <deckcast/app/application.hpp>
#include <deckcast/base/file_types.hpp>

#include <filesystem>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace ui = dc::ui;

namespace label::app {
/// Gives the About data of Label. dc_add_about in app/CMakeLists.txt makes it at build time.
dc::AboutInfo about_info();
/// Gives the files that Label opens. dc_add_file_types in app/CMakeLists.txt makes it from app/file_types.json.
dc::FileTypeSet file_types();

namespace {

/// The Label program: one window with the main view.
class Program final : public dc::app::Application {
public:
    /// Makes the program.
    Program()
        : Application({.program = "deckcast-label",
                       .title = "DeckCast - Label",
                       .product = ui::Product::label,
                       .about = about_info,
                       .file_types = file_types}) {}

protected:
    /// Builds the main view and asks for the database.
    dc::Result<void> start(ui::Window& window) override {
        MainView& view = view_.emplace(window.root(), session_);
        attach(view);
        // Covers decode on a background thread, and the result comes back to the UI thread.
        view.set_ui_poster([this](std::function<void()> task) { post(std::move(task)); });
        // Without a database, Label works with the files only.
        view.show_database_dialog();
        return {};
    }

    /// Adds the files and folders of the command line and of the Finder to the list.
    void open_files(const std::vector<std::filesystem::path>& files) override { view_->open(files); }

private:
    Session session_;
    std::optional<MainView> view_;  // After the session, because it uses the session.
};

}  // namespace
}  // namespace label::app

/// Runs Label and gives the exit code.
int main(int argc, char** argv) {
    return label::app::Program().run(argc, argv);
}
