// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

// Tests of the main view on a Root without a native window, and golden images of the whole view. To make new
// golden images after an intended change, run the tests with LABEL_UPDATE_GOLDEN=1 and check the new PNG files in
// tests/golden before you commit them.

#include <label/model/types.hpp>

#include <label/app/main_view.hpp>
#include <label/model/library_link.hpp>

#include "test_files.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

using dc::usize;

namespace {

namespace ui = dc::ui;
using label::LibraryLink;
using label::testing::make_wav;
using label::testing::simple_tags;
using label::testing::TempDir;

/// The size of the view in the tests, in logical pixels.
constexpr ui::Size kSize{1280, 800};

/// Makes a 500 x 500 PNG file with a blue square on a yellow ground, and gives its bytes.
std::vector<std::byte> make_cover_png(const TempDir& dir) {
    ui::Image image;
    image.width = 500;
    image.height = 500;
    image.pixels.resize(static_cast<usize>(image.width) * static_cast<usize>(image.height));
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const bool inside = x >= 125 && x < 375 && y >= 125 && y < 375;
            image.pixels[static_cast<usize>(y) * static_cast<usize>(image.width) + static_cast<usize>(x)] =
                inside ? ui::Color::hex(0x2850C8) : ui::Color::hex(0xFAC828);
        }
    }
    const auto file = dir.path() / "cover.png";
    EXPECT_TRUE(ui::write_png(image, file).ok());
    std::vector<std::byte> bytes;
    {
        // Close the file before it is removed: Windows cannot remove an open file.
        std::ifstream in(file, std::ios::binary);
        for (char c = 0; in.get(c);) {
            bytes.push_back(static_cast<std::byte>(c));
        }
    }
    std::error_code ec;
    std::filesystem::remove(file, ec);
    EXPECT_FALSE(ec) << ec.message();
    return bytes;
}

/// Makes four files of one album by two artists, one with a cover.
void make_files(const TempDir& dir) {
    auto t = simple_tags("La Femme d'Argent", "Air", "Moon Safari");
    t.track_number = 1;
    t.track_total = 4;
    t.date = "1998";
    t.genre = "Electronic";
    dc::tags::Picture cover;
    cover.mime_type = "image/png";
    cover.data = make_cover_png(dir);
    t.pictures.push_back(cover);
    make_wav(dir.path() / "01 Air - La Femme d'Argent.wav", t);
    t.pictures.clear();
    t.title = "Sexy Boy";
    t.track_number = 2;
    make_wav(dir.path() / "02 Air - Sexy Boy.wav", t);
    t.title = "All I Need";
    t.artist = "Air feat. Beth Hirsch";
    t.track_number = 3;
    make_wav(dir.path() / "03 Air - All I Need.wav", t);
    t.title = "Kelly Watch the Stars";
    t.artist = "Air";
    t.track_number = 4;
    make_wav(dir.path() / "04 Air - Kelly Watch the Stars.wav", t);
}

/// A view on a root, with the test files open.
struct Fixture {
    TempDir dir{"view"};
    ui::Root root{ui::Theme::make(ui::Product::label, ui::Mode::dark)};
    label::Session session;
    label::app::MainView view{root, session};

    /// Opens the test files and lays out the view.
    Fixture() {
        make_files(dir);
        view.open({dir.path()});
        root.layout(kSize);
    }
};

/// Gives a hot key, for example "Ctrl+S", to the commands of the view. Gives true when a command used it.
bool press(Fixture& f, std::string_view text, ui::KeyType type = ui::KeyType::down) {
    const auto hot_key = dc::app::parse_hot_key(text);
    if (!hot_key) {
        ADD_FAILURE() << "Not a hot key: " << text;
        return false;
    }
    ui::KeyEvent event;
    event.type = type;
    event.key = hot_key->key;
    event.character = hot_key->character;
    event.modifiers = hot_key->modifiers;
    return f.view.commands().handle_key(f.root, event);
}

/// Opening a folder shows its files in the list and the status bar.
TEST(MainView, Open) {
    Fixture f;
    EXPECT_EQ(f.session.size(), 4u);
    EXPECT_EQ(f.view.table().row_count(), 4u);
    EXPECT_EQ(f.view.status_text(), "4 files | All saved | No database");
    EXPECT_EQ(f.view.panel_text("TITLE"), "");
}

/// One selected file fills the panel with its values.
TEST(MainView, SelectOne) {
    Fixture f;
    f.view.select_file(1);
    EXPECT_EQ(f.view.selected_files(), (std::vector<usize>{1}));
    EXPECT_EQ(f.view.panel_text("TITLE"), "Sexy Boy");
    EXPECT_EQ(f.view.panel_text("TRACK"), "2/4");
    EXPECT_EQ(f.view.panel_text("YEAR"), "1998");
    EXPECT_EQ(f.view.status_text(), "4 files, 1 selected | All saved | No database");
}

/// Several files show "< keep >" for values that differ, and an edit changes only the edited fields.
TEST(MainView, EditSeveral) {
    Fixture f;
    f.view.select_all();
    EXPECT_EQ(f.view.selected_files().size(), 4u);
    EXPECT_EQ(f.view.panel_text("ALBUM"), "Moon Safari");
    EXPECT_EQ(f.view.panel_text("ARTIST"), label::keep_text);
    EXPECT_EQ(f.view.panel_text("TITLE"), label::keep_text);

    f.view.set_panel_text("ALBUM", "Moon Safari (Remastered)");
    f.view.set_panel_text("COMMENT", std::string(label::blank_text));
    ASSERT_TRUE(f.view.apply_panel());
    EXPECT_EQ(f.session.dirty_count(), 4u);
    EXPECT_EQ(f.session.files()[2].tags.artist, "Air feat. Beth Hirsch");
    EXPECT_EQ(f.session.files()[3].tags.album, "Moon Safari (Remastered)");
    EXPECT_EQ(f.view.status_text(), "4 files, 4 selected | 4 not saved | No database");

    f.view.undo();
    EXPECT_EQ(f.session.dirty_count(), 0u);
    EXPECT_EQ(f.view.panel_text("ALBUM"), "Moon Safari");
}

/// A value that is not valid for the field changes nothing.
TEST(MainView, InvalidValue) {
    Fixture f;
    f.view.select_file(0);
    f.view.set_panel_text("TRACK", "first");
    EXPECT_FALSE(f.view.apply_panel());
    EXPECT_EQ(f.session.dirty_count(), 0u);
}

/// Save writes the selected files, and a shortcut runs the command.
TEST(MainView, SaveAndShortcuts) {
    Fixture f;
    f.view.select_file(0);
    f.view.set_panel_text("GENRE", "Downtempo");
    EXPECT_TRUE(press(f, "Ctrl+S"));
    EXPECT_EQ(f.session.dirty_count(), 0u);
    auto read = dc::tags::read_tags(f.session.files()[0].path);
    ASSERT_TRUE(read.ok());
    EXPECT_EQ(read.value().genre, "Downtempo");

    EXPECT_FALSE(press(f, "Ctrl+K"));
    EXPECT_FALSE(press(f, "Ctrl+S", ui::KeyType::up));
}

/// All commands are valid, and each command is in a menu.
TEST(MainView, Commands) {
    Fixture f;
    const auto& problems = f.view.commands().problems();
    EXPECT_TRUE(problems.empty()) << problems.front();
    usize items = 0;
    for (const auto& menu : f.view.menu_bar().menus()) {
        for (const auto& item : menu.items) {
            items += item.action ? 1u : 0u;
        }
    }
    EXPECT_EQ(items, f.view.commands().commands().size());
}

/// The hot keys of Exit, the mode and the dialogs act. While a dialog is open, no hot key acts.
TEST(MainView, HotKeys) {
    Fixture f;
    int exits = 0;
    int modes = 0;
    f.view.on_exit([&] { ++exits; });
    f.view.on_toggle_mode([&] { ++modes; });
    EXPECT_TRUE(press(f, "Ctrl+Q"));
    EXPECT_TRUE(press(f, "Ctrl+Shift+D"));
    EXPECT_FALSE(press(f, "Ctrl+Alt+Q"));
    EXPECT_EQ(exits, 1);
    EXPECT_EQ(modes, 1);
    EXPECT_TRUE(press(f, "Ctrl+A"));
    EXPECT_EQ(f.view.selected_files().size(), f.session.size());
    EXPECT_TRUE(press(f, "Alt+1"));
    EXPECT_EQ(f.root.popup_count(), 1u);
    EXPECT_FALSE(press(f, "Del"));
    EXPECT_FALSE(press(f, "Ctrl+Q"));
    EXPECT_EQ(exits, 1);
}

/// Label closes at once without changes. With changes, also one that is only in the tag panel, it asks first.
TEST(MainView, CanClose) {
    Fixture f;
    int quits = 0;
    const auto quit = [&] { ++quits; };
    EXPECT_TRUE(f.view.can_close(quit));
    EXPECT_EQ(f.root.popup_count(), 0u);
    f.view.select_file(0);
    f.view.set_panel_text("GENRE", "Downtempo");
    EXPECT_FALSE(f.view.can_close(quit));
    EXPECT_EQ(f.root.popup_count(), 1u);
    EXPECT_EQ(quits, 0);
}

/// Remove takes the selected files off the list.
TEST(MainView, Remove) {
    Fixture f;
    f.view.select_file(3);
    f.view.remove_selected();
    EXPECT_EQ(f.session.size(), 3u);
    EXPECT_EQ(f.view.table().row_count(), 3u);
    EXPECT_TRUE(f.view.selected_files().empty());
}

/// With a library, Ctrl+L adds the selected file, and the status bar and the Library column show it.
TEST(MainView, Library) {
    Fixture f;
    dc::db::Config config;
    config.file = f.dir.path() / "deckcast.sqlite";
    auto link = label::LibraryLink::open(config, "");
    ASSERT_TRUE(link.ok()) << link.error().message;
    LibraryLink* const db = link.value().get();
    f.view.connect_library(std::move(link).value());
    EXPECT_EQ(f.view.library(), db);
    EXPECT_EQ(f.view.status_text(), "4 files | All saved | Database: deckcast.sqlite");

    f.view.select_file(1);
    const auto selected = f.view.selected_files();
    ASSERT_EQ(selected.size(), 1u);
    EXPECT_TRUE(press(f, "Ctrl+L"));
    usize in_library = 0;
    for (const auto& file : f.session.files()) {
        in_library += file.in_library ? 1 : 0;
    }
    EXPECT_EQ(in_library, 1u);
    const auto& added = f.session.files()[selected.front()];
    EXPECT_TRUE(added.in_library);
    const auto track = db->track_of(added.path);
    ASSERT_TRUE(track.ok());
    EXPECT_TRUE(track.value().has_value());

    f.view.disconnect_library();
    EXPECT_EQ(f.view.library(), nullptr);
    EXPECT_EQ(f.session.library(), nullptr);
    EXPECT_EQ(f.view.status_text(), "4 files, 1 selected | All saved | No database");
    for (const auto& file : f.session.files()) {
        EXPECT_FALSE(file.in_library);
    }
}

/// The cover box shows the decoded cover of one file, and a placeholder for files without a cover or with
/// different covers.
TEST(MainView, Cover) {
    Fixture f;
    f.view.select_file(0);
    ASSERT_NE(f.view.cover().image(), nullptr);
    EXPECT_EQ(f.view.cover().image()->width, 500);
    EXPECT_EQ(f.view.cover().accessible_name(), "Cover");
    f.view.select_file(1);
    EXPECT_EQ(f.view.cover().image(), nullptr);
    EXPECT_EQ(f.view.cover().accessible_name(), "No cover");
    f.view.select_all();
    EXPECT_EQ(f.view.cover().image(), nullptr);
    EXPECT_EQ(f.view.cover().accessible_name(), "Different covers");
}

/// A PNG file dropped on the cover box is the new front cover of the selected files. Undo removes it. A file that
/// is not a picture changes nothing.
TEST(MainView, DropCover) {
    Fixture f;
    const auto png = f.dir.path() / "new cover.png";
    {
        const auto bytes = make_cover_png(f.dir);
        std::ofstream out(png, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    f.view.select_file(1);
    EXPECT_EQ(f.view.cover().image(), nullptr);
    ASSERT_TRUE(f.view.set_cover_from_file(png));
    ASSERT_NE(f.view.cover().image(), nullptr);
    EXPECT_EQ(f.session.dirty_count(), 1u);

    const auto text = f.dir.path() / "notes.txt";
    std::ofstream(text) << "not a picture";
    EXPECT_FALSE(f.view.set_cover_from_file(text));
    EXPECT_EQ(f.session.dirty_count(), 1u);

    f.view.undo();
    EXPECT_EQ(f.session.dirty_count(), 0u);
    EXPECT_EQ(f.view.cover().image(), nullptr);
}

/// With a UI poster, the cover decodes on the decode thread, and only the newest decode reaches the box.
TEST(MainView, CoverOnDecodeThread) {
    Fixture f;
    std::mutex mutex;
    std::vector<std::function<void()>> posted;
    f.view.set_ui_poster([&](std::function<void()> task) {
        const std::lock_guard lock(mutex);
        posted.push_back(std::move(task));
    });
    const auto run_posted = [&](usize count) {
        for (int i = 0; i < 2000; ++i) {
            {
                const std::lock_guard lock(mutex);
                if (posted.size() >= count) {
                    break;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::vector<std::function<void()>> tasks;
        {
            const std::lock_guard lock(mutex);
            tasks.swap(posted);
        }
        ASSERT_EQ(tasks.size(), count);
        for (auto& task : tasks) {
            task();
        }
    };
    f.view.select_file(0);
    EXPECT_EQ(f.view.cover().image(), nullptr);
    EXPECT_EQ(f.view.cover().accessible_name(), "Loading the cover");
    run_posted(1);
    ASSERT_NE(f.view.cover().image(), nullptr);

    // A second selection before the first decode is shown: the old result is dropped.
    f.view.select_file(1);
    f.view.select_file(0);
    f.view.select_file(1);
    run_posted(1);
    EXPECT_EQ(f.view.cover().image(), nullptr);
    EXPECT_EQ(f.view.cover().accessible_name(), "No cover");
}

/// Add to library is off without a database or a selection. Export is off without a selection.
TEST(MainView, LibraryMenuState) {
    Fixture f;
    const auto& commands = f.view.commands();
    EXPECT_FALSE(commands.enabled("library.add"));
    EXPECT_FALSE(commands.enabled("library.export_csv"));
    f.view.select_file(0);
    EXPECT_FALSE(commands.enabled("library.add"));
    EXPECT_TRUE(commands.enabled("library.export_csv"));
    dc::db::Config config;
    config.file = f.dir.path() / "deckcast.sqlite";
    auto link = LibraryLink::open(config, "");
    ASSERT_TRUE(link.ok()) << link.error().message;
    f.view.connect_library(std::move(link).value());
    EXPECT_TRUE(commands.enabled("library.add"));
}

/// The database dialog opens, and Add to library without a database changes nothing.
TEST(MainView, NoDatabase) {
    Fixture f;
    f.view.show_database_dialog();
    f.root.layout(kSize);
    f.view.select_file(0);
    f.view.add_to_library();
    EXPECT_EQ(f.view.library(), nullptr);
    for (const auto& file : f.session.files()) {
        EXPECT_FALSE(file.in_library);
    }
}

/// Tells if the environment variable LABEL_UPDATE_GOLDEN has the value 1.
bool update_requested() {
#if defined(_MSC_VER)
    char* buffer = nullptr;
    usize size = 0;
    if (_dupenv_s(&buffer, &size, "LABEL_UPDATE_GOLDEN") != 0 || buffer == nullptr) {
        return false;
    }
    const bool on = std::string(buffer) == "1";
    std::free(buffer);
    return on;
#else
    const char* value = std::getenv("LABEL_UPDATE_GOLDEN");  // NOLINT(concurrency-mt-unsafe)
    return value != nullptr && std::string(value) == "1";
#endif
}

/// Renders the view and compares it with a golden image. The tolerances are the same as in dc_ui.
void expect_golden(ui::Root& root, const std::string& name) {
    root.layout(kSize);
    ui::SoftwareSurface surface(kSize, 1.0f);
    root.paint(surface.begin());
    surface.end();
    const ui::Image actual = surface.to_image();
    const std::filesystem::path golden = std::filesystem::path(LABEL_GOLDEN_DIR) / (name + ".png");
    if (update_requested()) {
        ASSERT_TRUE(ui::write_png(actual, golden).ok());
        GTEST_SKIP() << "Wrote " << golden.string();
    }
    auto expected = ui::read_png(golden);
    ASSERT_TRUE(expected.ok()) << expected.error().message
                               << ". Run the tests with LABEL_UPDATE_GOLDEN=1 to make the golden image.";
    const ui::ImageDiff diff = ui::compare_images(actual, expected.value(), 48);
    if (!diff.same_size || diff.over_fraction > 0.004) {
        const std::filesystem::path out = std::filesystem::current_path() / "golden-failures";
        std::filesystem::create_directories(out);
        (void)ui::write_png(actual, out / (name + ".png"));
        if (diff.same_size) {
            (void)ui::write_png(ui::diff_image(actual, expected.value(), 48), out / ("diff_" + name + ".png"));
        }
        ADD_FAILURE() << name << ": " << diff.over << " pixels differ (" << diff.over_fraction * 100 << "%). Output in "
                      << out.string();
    }
}

/// The main view in dark mode with the first file selected matches its golden image.
TEST(MainViewGolden, Dark) {
    Fixture f;
    f.view.select_file(0);
    expect_golden(f.root, "main_dark");
}

/// The main view in light mode with all files selected matches its golden image.
TEST(MainViewGolden, Light) {
    Fixture f;
    f.root.context().set_theme(ui::Theme::make(ui::Product::label, ui::Mode::light));
    f.view.update_colors();
    f.view.select_all();
    f.root.set_focus(nullptr);
    expect_golden(f.root, "main_light");
}

/// Help, About DeckCast Label shows the About box with the data of set_about.
TEST(MainView, HelpAbout) {
    Fixture f;
    dc::AboutInfo info;
    info.product = "DeckCast Label";
    info.version = "0.1.0";
    info.repository = "https://github.com/deckcast/label";
    info.license = "GPL-3.0-or-later";
    info.components.push_back({"taglib", "2.0.2", "LGPL-2.1-only OR MPL-1.1", "", "library", {}});
    f.view.set_about(info);
    const usize before = f.root.popup_count();
    EXPECT_TRUE(f.view.commands().run("help.about"));
    EXPECT_EQ(f.root.popup_count(), before + 1);
}

/// The database dialog that Label shows when it starts matches its golden image.
TEST(MainViewGolden, DatabaseDialog) {
    Fixture f;
    f.view.show_database_dialog();
    expect_golden(f.root, "database_dialog");
}

}  // namespace
