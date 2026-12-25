# Using Label

## Start

Run `deckcast-label`. To open folders or files at the start, give them on the command line:

```
deckcast-label ~/Music/Air "~/Music/Single.flac"
```

Options:

| Option | Function |
| --- | --- |
| `--version` | Writes the version, the source code URL, the licence and the third-party components, and stops |
| `--licenses` | Writes the full licence text and the notice of each third-party component, and stops |
| `--dark`, `--light` | Uses dark or light mode for this run |

## The window

| Part | Contents |
| --- | --- |
| Menu bar | File, Edit, Convert, Library, View and Help |
| Toolbar | Open folder, Save, Undo, Redo, Tag - File name and File name - Tag |
| Tag panel (left) | The fields of the selected files, and the cover |
| File list (right) | One row for each file. Click a column header to sort. Drag the right edge of a header to change the width |
| Status bar | The number of files, the number of selected files, and the number of files that are not saved |

## Colors

Label starts in the dark or light mode of the system, and changes when the system changes. To always use one mode, select **View > Theme > Dark** or **Light**. **Swap dark and light** (Ctrl+Shift+D) does the same in one step. Label remembers the choice for the next start.

**File > Settings** opens the settings window. On the page **Appearance**, select the mode, the accent color and the size of the text and the controls. On the page **File types**, connect the audio files to Label. On the page **Hot keys**, click a hot key and press the new key. Backspace removes the hot key.

You can also change the colors with a theme file. Read "Custom theme colors" in the [dc_ui documentation](https://github.com/deckcast/core/blob/main/docs/modules/ui.md) of core.

## About

Select **Help > About DeckCast Label** to show the About box. The About box shows the version, the source code URL, the full licence text and the third-party components with their versions, licences and notices. **Copy all notices** puts all the texts on the clipboard.

## Open files

1. Select **File > Open folder** (Ctrl+O) or **File > Open files** (Ctrl+Shift+O).
2. Choose a folder, or one or more audio files, in the dialog of your system.
3. Select **Open**.

You can also drag folders and audio files from your file manager onto the Label window.

On Linux, Label uses the file dialog of the desktop portal. When the system has no portal, Label shows its own file dialog.

You can also open files with **Open with** in your file manager. On macOS, this works after you open Label one time. On Windows and Linux, turn it on first:

1. Select **File > Settings**, then the page **File types**.
2. Turn on **Open these files with DeckCast Label** and select **Save**.

Label does not change the program that a double click starts. When you select more than one file in Windows Explorer, Explorer starts one Label window for each file. To open them in one window, drag them onto Label.

The list of the file types is `app/file_types.json`. Read [file-types.md](https://github.com/deckcast/core/blob/main/docs/file-types.md) of core.

Label adds the audio files in the folder and in its subfolders. A file that is already in the list is not added again. When a file cannot be read, a dialog shows the file and the cause.

## Edit tags

1. Select one or more files in the file list. Shift+click selects a range. Ctrl+click adds a file. Ctrl+A selects all.
2. Change the fields in the tag panel.
3. Press Enter, or select other files. The changes go into the list. The file name gets "* " and the product color.
4. Select **File > Save** (Ctrl+S) to write the selected files. Select **File > Save all** (Ctrl+Shift+S) to write all changed files.

When the selected files have different values in a field, the field shows `< keep >`. Do not change the field to keep the different values. The button next to each field opens a menu:

| Item | Effect |
| --- | --- |
| `< keep >` | Keeps the values of the files |
| `< blank >` | Removes the field from all selected files |
| A value | Gives the value to all selected files |

Track and Disc number take "3" or "3/12". Year, Track, Disc number and BPM must be numbers. When a value is not valid, a dialog tells you, and the files do not change.

The cover box shows the front cover of the selected files (JPEG or PNG), or the first picture when a file has no front cover. Next to it are the type, format, size and bytes of the picture. When the selected files have different covers, the box shows "Different covers".

To set a new front cover, select the files, then drag a JPEG or PNG file onto the cover box. Select **Edit > Undo** to undo it. Save to write it.

## Undo

**Edit > Undo** (Ctrl+Z) undoes the last step. **Edit > Redo** (Ctrl+Y) does it again. A step is one edit of the tag panel, one conversion or one revert. Undo after a save gives the old values back as changes that are not saved. Save again to write them. Undo after a rename renames the files back on disk.

**File > Revert to saved** gives the selected files their tags from disk again. **File > Remove from list** (Del) removes the selected files from the list. It does not delete the files. Remove clears the undo steps.

## Tag - File name

**Convert > Tag - File name** (Alt+1) renames the selected files from their tags.

1. Type a format string, for example `$num(%track%,2) %artist% - %title%`. The preview shows the new name of the first selected file.
2. Select **OK**.

The extension does not change. The characters `\ / : * ? " < > |` become `_`. Label does not rename a file when another file has the new name. Read [format-strings.md](format-strings.md).

## File name - Tag

**Convert > File name - Tag** (Alt+2) fills fields from the file names of the selected files.

1. Type a pattern, for example `%artist% - %title%`. The preview shows the values for the first selected file.
2. Select **OK**.

Use `%dummy%` for text to skip. Use `/` to read folder names, for example `%artist%/%album%/%track% %title%`. Files that do not match the pattern do not change.

## Library

A database is optional. Without a database, Label works with the files only.

When Label starts, it asks which database to connect:

| Button | Effect |
| --- | --- |
| **Shared DeckCast library** | Connects the database that all DeckCast programs share. The button is disabled when Label cannot find the database settings |
| **Choose database file...** | Connects a database file (`.sqlite` or `.db`) that you select |
| **No database** | Label works with the files only |
| **Disconnect** | Closes the database. Only when a database is connected |

To connect a different database later, select **Library > Database...**. The status bar shows "Database:" and the name of the database, or "No database". The **Library** column of the file list shows "Yes" for each file that is in the library.

When a database is connected:

- **Library > Add to library** (Ctrl+L) adds the selected files to the library.
- When you save a file that is in the library, Label also updates the track in the library. Floor, Air and the other DeckCast products then show the new tags.
- When you rename a file that is in the library, Label moves the track to the new name.

## Mp3tag CSV files

- **Library > Export Mp3tag CSV** writes the tags of the selected files to a CSV file in the format of Mp3tag.
- **Library > Import Mp3tag CSV** reads a CSV file of Mp3tag and gives its values to the open files with the same path. Empty values do not change a field. Select **Edit > Undo** to undo the import. Save to write the changes.

## Close

When files have changes that are not saved, Label asks before it closes. This applies to **File > Exit** (Ctrl+Q) and to the close button of the window. Select **Save and close**, **Close without saving** or **Cancel**.

## Keyboard

These are the default hot keys. You can change them in **File > Settings**.

| Keys | Command |
| --- | --- |
| Ctrl+O | Open folder |
| Ctrl+Shift+O | Open files |
| Ctrl+S | Save the selected files |
| Ctrl+Shift+S | Save all changed files |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+A | Select all files (in the file list) |
| Del | Remove the selected files from the list |
| Ctrl+L | Add the selected files to the library |
| Alt+1 | Tag - File name |
| Alt+2 | File name - Tag |
| Ctrl+Shift+D | Swap dark and light |
| Ctrl+Q | Exit |

## Limits of this version

- Online lookups, actions, the filter, extended tags, cover editing and export come in later milestones. Read [roadmap.md](roadmap.md).
