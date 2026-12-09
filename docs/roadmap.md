# Roadmap

## Milestone 1: open, edit and save tags (this version)

- The build on top of core, with CI on Windows, Linux and macOS, caches and benchmarks.
- `label_model`: fields, format strings, file-name patterns, the session with multi-file edits, undo, save and rename.
- The main window: menu bar, toolbar, tag panel with `< keep >` and `< blank >`, file list with sort, cover facts, status bar, dark and light mode, Tag - File name and File name - Tag.

## Milestone 2: online data

- Album lookups from MusicBrainz and Discogs with `dc_net`, with a dialog that matches the tracks of a release to the files.
- Front covers from the Cover Art Archive.
- Lyrics from LRCLIB.

## Milestone 3: batch work

- Actions: named groups of steps (replace, regular expression, format value, case, remove fields, split and merge fields).
- The filter of the file list.
- Extended tags: all fields of a file, by name.
- Cover editing: add, save and remove pictures of each type.
- Export to CSV, HTML and M3U8.

## Needs from core

These items are for core, so that all products get them:

- An image call in the `dc_ui` painter and JPEG decoding, to show covers.
- A system file and folder dialog in `dc_ui`.
- Drag and drop of files onto a window.
