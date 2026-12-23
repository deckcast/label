# Architecture

## Libraries

| Library | Contents | Uses |
| --- | --- | --- |
| `label_model` (`label::model`) | The files, their tags and changes, undo, format strings, file-name conversions, picture facts, the link to the shared library, and Mp3tag CSV files. No UI | `dc_base`, `dc_tags`, `dc_db`, `dc_library`, `dc_exchange` |
| `label_app` (`label::app`) | The file list model and the main view | `label_model`, `dc_app`, `dc_ui` |
| `deckcast-label` | The program: a native window with the main view | `label_app` |

## Rules

1. `label_model` does not use `dc_ui`. Put all logic that does not draw in `label_model`, and test it there.
2. `label_app` builds its widgets on a `dc::ui::Root`. Tests use the root without a native window.
3. Functions return `dc::Result<T>` or a `label::Report` for failures that can occur in normal use. They do not throw.
4. Slow work does not run on the UI thread. The cover box decodes covers on a decode thread (`MainView::set_ui_poster` with `dc::ui::App::post`), and shows only the newest result. Without a poster, as in the tests, the decode runs at once.
5. The same code rules as core apply: C++20, the `.clang-format` file, a `///` summary above each function, tests for each function, and a benchmark for new hot-path code. Read [contributing.md in core](https://github.com/deckcast/core/blob/main/docs/contributing.md).
6. A feature that more than one product needs goes into core, not into Label.

## Source layout

```
CMakeLists.txt            Top build file. Adds external/core
cmake/                    LabelDependencies.cmake, LabelLibrary.cmake
external/core/            The core submodule
libs/model/               label_model: include/label/model, src, tests, bench
libs/app/                 label_app: include/label/app, src, tests, tests/golden
app/main.cpp              The program
docs/                     This documentation
```

## label_model

| Header | Contents |
| --- | --- |
| `fields.hpp` | Field names (`TITLE`, `TRACK`...), aliases, `get_field` and `set_field` on `dc::tags::TrackTags` |
| `format.hpp` | `Template`: compiled format strings, and `FieldSource` |
| `convert.hpp` | `safe_file_name` and `FileNamePattern` |
| `session.hpp` | `Session`, `FileEntry`, `FileFields`, `Report`, `MergedField`, `keep_text` and `blank_text` |
| `picture.hpp` | `inspect_picture` and `describe_picture` |
| `library_link.hpp` | `LibraryLink`: the connection to the shared DeckCast library, and `to_track` |

### Session

A `Session` holds a `FileEntry` for each file: the path, the size, the tags and properties as they are on disk (`original`), and the tags with the changes (`tags`). A file is dirty when `tags` differs from `original.tags`.

- `add()` finds the files, sorts them by path without case, and reads them with `dc::tags::read_file` on a `dc::ThreadPool`.
- Each edit, conversion and revert is one undo step. A step keeps the tags before and after, and the paths before and after a rename.
- `save()` writes only dirty files, with `WriteOptions::remove_other_tags` set, because `TrackTags::extra` holds all other text tags of the file. A field that the user removed is then removed from the file.
- The session is not thread-safe. Use it from the UI thread.
- `import_mp3tag_csv()` and `export_mp3tag_csv()` read and write the CSV format of Mp3tag with `dc_exchange`. An import is one undo step. It sets only the fields that have a value in the file.

### LibraryLink

`LibraryLink::open_shared()` finds the shared database profile of core (`dc::db::find_profile`), opens it, and opens the library with the origin `label`. Each change that Label writes to the library has this origin in the change log, so that the other products know where it came from.

- `MainView` keeps the link. `MainView::connect_library()` and `disconnect_library()` change the database, and `show_database_dialog()` asks the user. The program does not connect a database by itself: it shows the dialog when it starts.
- `Session::set_library()` connects a session to a link. The session then sets `FileEntry::in_library` for each file.
- `Session::add_to_library()` adds files with `dc::library::Library::scan_file`.
- When `save()` writes a file that is in the library, the link updates the track with the new tags, size and time. The other fields of the track, for example the rating, do not change. The play statistics of each program do not change either. Label does not record plays.
- When a rename moves a file that is in the library, the link moves the track to the new path.
- A library failure does not stop a save. The session puts it in the `Report`.

## Reference material

Label uses [deckcast/label-re-mp3tag](https://github.com/deckcast/label-re-mp3tag) as a reference for the feature set and for these values: the `< keep >` and `< blank >` texts, the default format `%artist% - %title%`, and the sizes of the tag panel. No code comes from the reference program. The clean-room rules of core apply. Read [contributing.md in core](https://github.com/deckcast/core/blob/main/docs/contributing.md#clean-room-rules).
