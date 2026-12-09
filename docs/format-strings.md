# Format strings and file-name patterns

## Format strings

A format string makes text from the tags of a file. Label uses format strings for **Tag - File name** and for the columns of the file list.

| Syntax | Result |
| --- | --- |
| `%title%` | The value of the field. The case of the name is not important |
| `$name(a,b)` | The result of a function. Each argument is a format string |
| `'text'` | The text as it is. Use quotes for `%`, `$`, `,`, `(` and `)` |
| `''` | One single quote |

### Fields

Tag fields: `TITLE`, `ARTIST`, `ALBUM`, `ALBUMARTIST`, `YEAR`, `DATE`, `TRACK` ("3/12"), `TRACKTOTAL`, `DISCNUMBER` ("1/2"), `DISCTOTAL`, `GENRE`, `COMMENT`, `COMPOSER`, `GROUPING`, `WORK`, `LABEL`, `ISRC`, `CATALOGNUMBER`, `BARCODE`, `INITIALKEY`, `BPM`, `LYRICS`, and the four `REPLAYGAIN_*` fields. Other names read the other fields of the file, for example `%mood%`. Aliases: `TRACKNUMBER` is `TRACK`, `DISC` is `DISCNUMBER`, `PUBLISHER` is `LABEL`, `KEY` is `INITIALKEY`.

File fields:

| Field | Value |
| --- | --- |
| `%_filename%` | The file name without the extension |
| `%_ext%` | The extension without the point |
| `%_path%` | The full path |
| `%_folder%` | The name of the folder of the file |
| `%_directory%` | The full path of the folder of the file |
| `%_length%` | The length as "m:ss" |
| `%_length_seconds%` | The length in seconds |
| `%_bitrate%`, `%_samplerate%`, `%_channels%`, `%_bitspersample%` | The audio properties |
| `%_filesize%` | The size in bytes |

### Functions

| Function | Result |
| --- | --- |
| `$upper(x)`, `$lower(x)` | x in upper case or lower case |
| `$caps(x)` | x with a capital letter at the start of each word |
| `$trim(x)` | x without spaces at the start and the end |
| `$len(x)` | The number of characters of x |
| `$left(x,n)`, `$right(x,n)` | The first or the last n characters of x |
| `$num(x,n)` | The number at the start of x, with zeros to n digits. `$num(3/12,2)` is "03" |
| `$pad(x,n,c)` | x with c on the left to n characters. c is a space when you do not give it |
| `$replace(x,a,b,...)` | x with each a replaced by b. Give more pairs to replace more texts |
| `$if(c,a,b)` | a when c is not empty, else b. b is optional |
| `$if2(a,b)` | a when a is not empty, else b |
| `$ifgreater(x,y,a,b)` | a when the number x is greater than the number y, else b |
| `$add(x,y)`, `$sub(x,y)` | The sum or the difference of two whole numbers |

Case mapping changes ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic letters.

### Examples

| Format string | Result |
| --- | --- |
| `%artist% - %title%` | Air - Sexy Boy |
| `$num(%track%,2). %title%` | 02. Sexy Boy |
| `$if2(%albumartist%,%artist%) - %album%` | Air - Moon Safari |
| `%title% [%_length%]` | Sexy Boy [4:58] |
| `$upper(%artist%)', '%title%` | AIR, Sexy Boy |

## File-name patterns

A pattern reads fields from a file name for **File name - Tag**. The extension is not part of the name.

- Each field takes the text up to the first place where the text after the field occurs. The last field takes the rest.
- `%dummy%` takes text and ignores it.
- `/` or `\` in the pattern reads folder names. `%artist%/%album%/%title%` reads the last two folder names and the file name.
- Two fields must have text between them.

| Pattern | File | Fields |
| --- | --- | --- |
| `%artist% - %title%` | `Air - Sexy Boy.flac` | ARTIST "Air", TITLE "Sexy Boy" |
| `%track%. %dummy% - %title%` | `02. Air - Sexy Boy.mp3` | TRACK "02", TITLE "Sexy Boy" |
