---
format_id: ini-syntax
title: INI syntax
summary: Defines the section, key, value, and comment syntax accepted by the OpenTS INI parser.
kind: syntax
applies_to:
  - OpenTS INI files
source_files:
  - code/ini.cpp
  - code/ccini.cpp
  - code/inicompose.cpp
  - code/ccinicomp.cpp
  - code/inihost.cpp
related:
  - type: format
    id: opents-ini
  - type: using
    id: porting-vinifera-mods
---

A section begins with `[`, ends at the first `]`, and is named by the text between them. An assignment uses the first `=` to separate its key from its value. Whitespace around the key and around the value is removed.

```ini title="example.ini"
[General]
Name=Example ; text after the semicolon is a comment
```

Section and key names are case-sensitive: `[GAPOWR]` and `[gapowr]` are different sections, and `Strength=` does not set `strength`.

A semicolon starts a comment that runs to the end of the line, wherever it appears, so a value cannot contain one.

These lines are ignored:

- lines before the first section;
- lines without `=`;
- assignments with an empty key or an empty value.

An empty value therefore cannot clear a value that an earlier file set.

Text is UTF-8, and a byte order mark at the start of a file is ignored. A line that is not valid UTF-8 is read as Windows-1252, so a file written in that code page keeps its accented characters. When the game saves an INI file, it writes UTF-8 without a byte order mark.

A line may be any length. When a setting stores its value in fixed-size storage, the value is cut to fit, and the debug log records the cut once per key.

## Line breaks in text

An at sign (`@`) starts a new line in the text of a sidebar or map tooltip, a mission's written briefing, and the map selection screens. Write `\@` to print an at sign there, and `\\` to print a backslash. Any other backslash prints as written. For example, `Drop at LZ\@2@Hold` prints `Drop at LZ@2` and then `Hold` on the next line, and `C:\\@Next` prints `C:\` and then `Next`. In a tooltip or a written briefing, each at sign starts its own line, so `Ready.@@Fire.` leaves a blank line between `Ready.` and `Fire.`.

The rule covers everything those places print, such as a unit's name in its tooltip. The same text shown anywhere else, such as a name under a cameo, prints `@` and `\` as written.

## Repeats and later files

A repeated section header continues the section already read, and a repeated key replaces the value read earlier. The same happens when a file is loaded on top of an earlier one. A section the earlier file lacks is added, and an existing section gains or replaces keys. With Firestorm enabled, for example, `ARTFS.INI` is loaded on top of `ART.INI`.

A replaced key moves to the end of its section. This changes its position in a section read in order, such as a type list.

A repeat within one file is written to the debug log with the file, section and key. The log does not show a value that a later file replaces, so check the later files to find which one set a value.

## Files that name other files

An INI file can bring in other INI files by naming them in two sections. Files under `[$Inherit]` load before the file that names them, so that file overrides them. Files under `[$Include]` load after it and override it.

```ini title="RULES.INI"
[$Inherit]
1=mods/base-rules.ini

[$Include]
1=mods/tanks.ini
2=mods/balance.ini

[General]
BuildSpeed=.8
```

Here a value in `tanks.ini` replaces the one in `RULES.INI`, and a value in `balance.ini` replaces both.

In either section, the file listed last wins. Only the order of the lines counts: the keys, `1` and `2` above, can be anything, but each must differ from the others in its section, because a [repeated key](#repeats-and-later-files) replaces the earlier line. The two sections can stand anywhere in the file. A file brought in this way can name others itself; its own `[$Inherit]` and `[$Include]` files load right before and right after it.

The result is the same as loading each file on top of the last, so keys replaced by a later file also move to the end of their section. The combined file then takes the place of the one that was asked for. A file loaded after it, such as a map loaded after the rules, still overrides everything it brought in.

This works in every INI file a player or mod author supplies, including maps, settings and hotkeys, with one exception: [`OPENTS.INI`](/formats/opents-ini/) is read on its own.

### Which names are accepted

A name is a file name, or folders and a file name separated by `/` or `\`. The game looks for it in the [usual search order](/formats/opents-ini/#the-order-files-are-searched-for-in), then in the MIX archives. The settings file is read before any archive is opened, so the files it names must be loose.

A name with a folder in it starts from each searched folder, not from the folder of the file that names it. These names are refused:

- a full path, a drive letter or a network path;
- a path with a `.` or `..` step;
- a name with a character Windows does not allow, a part that starts with a space, or a part that ends in a space or a dot;
- a device name such as `CON` or `NUL`.

One load has these limits:

| Limit | Value |
| --- | --- |
| Files deep, counting from the first file named | 32 |
| Files brought in, counting a file each time it is named | 256 |
| Combined size, including the file that was asked for | 16 MiB |

A file that leads back to itself, under any of its names, is also refused.

### When a file cannot be used

If any file named is missing, refused or over a limit, nothing is loaded, not even the file that names it. The debug log says which name was at fault and why. What happens next depends on the file:

- The game does not start when this happens to the rules, art, AI or language rules files, or to the expansion's rules, art or AI file. A language rules expansion file or a [multiplayer rules](/formats/multiplayer-rules/) file is skipped.
- A map cannot be played, and a loose multiplayer map is left out of the map list.
- The settings file and `KEYBOARD.INI` are read without the files they name.
- Any other file is skipped.

### Settings and hotkeys the game saves

Saving settings or hotkeys changes only the player's own file. If that file has either section, the save keeps the section and writes only the values the player changed. Values that came from the other files are not copied into it.

A value in an `[$Include]` file overrides the saved one the next time the game starts, so a player cannot change it from inside the game. When a changed setting is overridden this way, the debug log names the file. Put defaults a player may change in an `[$Inherit]` file.

### Maps

A map can bring in files that hold any of its sections. Keep each packed section, such as `[IsoMapPack5]`, whole in one file, because its lines are read in order and lines from two files would mix.

A map's `[Digest]` covers only the map file itself, and a `[Digest]` in a file it brings in is ignored.

In the game's own network lobby, the host sends a missing map but not the files it names. A player whose copies of those files are missing or give a different result is told that the map cannot be played, and leaves the game. Matches started by a [launch file](/formats/spawn-ini/) are not checked, so the client must supply the same files to every player.

A [copy of the scenario file in a save](/formats/opents-ini/#what-a-save-carries) holds only the map file. Restarting the mission reads the files it names from disk again.

## Malformed values

What happens to a value the game cannot read depends on the kind of value its key expects.

| Kind of value | How it is read | When it cannot be read |
| --- | --- | --- |
| Yes or no | By its first character, in either case. `Y`, `T` or `1` means yes; `N`, `F` or `0` means no. `On` is not recognized. | The setting keeps its default. |
| Whole number | From its leading digits, so `12abc` reads as `12`. A value that starts with `$` or ends in `h`, in either case, is read as hexadecimal instead, so `$10` and `10h` both read as `16`. | The value reads as `0`. A value read as hexadecimal keeps the default when no hexadecimal digit starts the number, as in `$G` or `high`. |
| Decimal number | From the start of the value, so `1.5x` reads as `1.5`. A percent sign anywhere in the value divides the number by 100, so `50%` reads as `0.5`. | The setting keeps its default. |
| Point, offset, vector, color or rectangle | As two, three or four comma-separated numbers, as the key requires. Spaces around the commas are allowed, and anything after the last number is ignored. | The setting keeps its default; no part of the value is kept. |

A decimal number cannot be read when the value does not start with a number. A group of numbers cannot be read when it has fewer numbers than the key requires, or something other than a number where one is expected. For these two kinds, the debug log records the file, section, key and value.

An omitted key is not malformed: it reads as its default.
