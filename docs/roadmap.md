# Roadmap

## Milestone 1: open, edit and save tags (this version)

- The build on top of core, with CI on Windows, Linux and macOS, caches and benchmarks.
- `label_model`: fields, format strings, file-name patterns, the session with multi-file edits, undo, save and rename.
- The main window: menu bar, toolbar, tag panel with `< keep >` and `< blank >`, file list with sort, cover facts, status bar, dark and light mode, Tag - File name and File name - Tag, and the system file and folder dialogs.

## Milestone 2: online data

- Album lookups from MusicBrainz and Discogs with `dc_net`, with a dialog that matches the tracks of a release to the files.
- Front covers from the Cover Art Archive.
- Lyrics from LRCLIB.

## Milestone 3: the shared DeckCast database

Milestone 1 already has these items:

- When Label starts, it asks which database to connect: the shared DeckCast library (the shared database profile of core), a database file, or none. Without a database, Label works with the files only. Library, Database... changes the database later.
- When Label saves or renames a file that is in the library, it updates the track, so that the change log tells Floor, Air and the other products.
- The file list shows which files are in the library, and Ctrl+L adds files to the library.
- Import and export of the tag CSV format of Mp3tag.

To do:

- Remember the choice of database, and a list of saved databases for all DeckCast programs.
- Keep the data of Label (saved filters, actions, column sets) in its own database module, `label`.
- Open files from the library: by artist, album, playlist or search.

## Milestone 4: batch work

- Actions: named groups of steps (replace, regular expression, format value, case, remove fields, split and merge fields).
- The filter of the file list.
- Extended tags: all fields of a file, by name.
- Cover editing: add, save and remove pictures of each type.
- Export to CSV, HTML and M3U8.

## Milestone 5: import and export with Mp3tag

- Import and export the action groups, the export templates, the column sets and the web sources of Mp3tag, so that users can move their work to Label and back.
- Follow the clean-room rules of core: use the public documentation of the formats, and the study in deckcast/label-re-mp3tag only where its MECHANICS sheet permits.

## Needs from core

These items are for core, so that all products get them:

- An image call in the `dc_ui` painter and JPEG decoding, to show covers.
- Drag and drop of files onto a window.
