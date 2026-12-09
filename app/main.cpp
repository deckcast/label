// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

// deckcast-label: the DeckCast Label tag editor. Give folders or files on the command line to open them.

#include <label/app/main_view.hpp>

#include <deckcast/base/path.hpp>
#include <deckcast/ui/window.hpp>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace ui = dc::ui;

/// Opens the main window with the paths of the command line and runs the event loop.
int main(int argc, char** argv) {
    auto created = ui::App::create();
    if (!created.ok()) {
        std::fprintf(stderr, "deckcast-label: %s\n", created.error().message.c_str());
        return 1;
    }
    auto app = std::move(created).value();
    auto opened = app->open_window({"DeckCast - Label", {1280, 800}, {800, 520}},
                                   ui::Theme::make(ui::Product::label, ui::Mode::dark));
    if (!opened.ok()) {
        std::fprintf(stderr, "deckcast-label: %s\n", opened.error().message.c_str());
        return 1;
    }
    ui::Window& window = *opened.value();

    label::Session session;
    label::app::MainView view(window.root(), session);
    bool quitting = false;
    const auto quit = [&] {
        quitting = true;
        window.close();
    };
    view.on_quit(quit);

    // The shared DeckCast library. Without it, Label still edits files, and the status bar says so.
    auto library = label::LibraryLink::open_shared();
    if (library.ok()) {
        view.set_library(library.value().get());
    } else {
        std::fprintf(stderr, "deckcast-label: the shared library did not open: %s\n", library.error().message.c_str());
    }
    window.set_on_key([&](const ui::KeyEvent& e) { (void)view.handle_shortcut(e); });

    // Ask before the window closes with changes that are not saved.
    window.set_on_close([&] {
        (void)view.apply_panel();
        if (quitting || session.dirty_count() == 0) {
            return true;
        }
        auto dialog = std::make_unique<ui::Dialog>("Close Label", 460.0f);
        dialog
            ->set_body(std::make_unique<ui::Label>(std::to_string(session.dirty_count()) +
                                                   " files have changes that are not saved."))
            .set_wrap(true);
        dialog->add_button("Cancel", {}, ui::DialogButton::cancel);
        dialog->add_button("Close without saving", quit);
        dialog->add_button(
            "Save and close",
            [&] {
                view.save_all();
                if (session.dirty_count() == 0) {
                    quit();
                }
            },
            ui::DialogButton::accept);
        ui::Dialog::show(window.root().context(), std::move(dialog));
        return false;
    });

    std::vector<std::filesystem::path> paths;
    for (int i = 1; i < argc; ++i) {
        paths.push_back(dc::path_from_utf8(argv[i]));
    }
    if (!paths.empty()) {
        view.open(paths);
    }
    return app->run();
}
