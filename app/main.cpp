// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

// deckcast-label: the DeckCast Label tag editor. Give folders or files on the command line to open them.
// dc::app::Application reads the common options, such as --version.

#include <label/app/main_view.hpp>

#include <deckcast/app/application.hpp>
#include <deckcast/base/path.hpp>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ui = dc::ui;

namespace label::app {
/// Gives the About data of Label. dc_add_about in app/CMakeLists.txt makes it at build time.
dc::AboutInfo about_info();

namespace {

/// The Label program: one window with the main view.
class Program final : public dc::app::Application {
public:
    /// Makes the program.
    Program()
        : Application({.program = "deckcast-label",
                       .title = "DeckCast - Label",
                       .product = ui::Product::label,
                       .about = about_info}) {}

protected:
    /// Keeps a folder or a file to open.
    void on_argument(const std::string& argument) override { paths_.push_back(dc::path_from_utf8(argument)); }

    /// Builds the main view, opens the files of the command line and asks for the database.
    dc::Result<void> start(ui::Window& window) override {
        MainView& view = view_.emplace(window.root(), session_);
        view.on_exit([this] { close(); });
        view.on_toggle_mode([this] { toggle_mode(); });
        view.set_about(about());
        // Covers decode on a background thread, and the result comes back to the UI thread.
        view.set_ui_poster([this](std::function<void()> task) { post(std::move(task)); });
        if (!paths_.empty()) {
            view.open(paths_);
        }
        // Without a database, Label works with the files only.
        view.show_database_dialog();
        return {};
    }

    /// Gives the commands of the main view for the hot keys.
    const dc::app::CommandTable* commands() const override { return view_ ? &view_->commands() : nullptr; }

    /// Asks about the changes that are not saved.
    bool can_close() override {
        return !view_ || view_->can_close([this] { quit(); });
    }

    /// Gives the new accent color to the file list.
    void on_mode_changed() override {
        if (view_) {
            view_->update_colors();
        }
    }

private:
    std::vector<std::filesystem::path> paths_;
    Session session_;
    std::optional<MainView> view_;  // After the session, because it uses the session.
};

}  // namespace
}  // namespace label::app

/// Runs Label and gives the exit code.
int main(int argc, char** argv) {
    return label::app::Program().run(argc, argv);
}
