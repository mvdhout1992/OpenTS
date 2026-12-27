---
format_id: scripts-ini
title: SCRIPTS.INI
summary: Lists the Lua scripts that a mod runs, in every match or on the maps that ask for them.
kind: file
source_files:
  - code/modscript.cpp
filenames:
  - SCRIPTS.INI
related:
  - type: system
    id: lua-scripts
  - type: system
    id: lua-events
  - type: system
    id: lua-functions
---

The game runs a mod's [Lua scripts](/systems/lua-scripts/) from the list in this file. Without the file, only the scripts [inside the map](#scripts-inside-a-map) run.

```ini title="SCRIPTS.INI"
[Scripts]
0=bounty.lua
1=economy.lua

[MapScripts]
0=hill.lua
```

The entry names on the left can be anything, and the scripts run in the order of the list.

The game reads `SCRIPTS.INI` and the scripts it names through the same file lookup as the rules files, from a folder or a MIX file. A script name uses lower-case letters, digits, `-`, `_` and `.`, and ends in `.lua`.

| Section of `SCRIPTS.INI` | Scripts that run |
| --- | --- |
| `[Scripts]` | In every match |
| `[MapScripts]` | On maps whose own `[MapScripts]` section names them |

The match does not start when a script is missing or has an error while loading, or when a map names a script that neither the map nor the mod has. A network game also stops at its start when the players have different scripts, and the debug log's start state table then has a row for each script file.

## Scripts for one map

A script under `[MapScripts]` runs only on a map that names it in a `[MapScripts]` section of its own:

```ini title="In the map file"
[MapScripts]
0=hill.lua
```

## Scripts inside a map

A map can hold its own scripts, and then needs no mod and no `SCRIPTS.INI`. Players who do not have the map get it from the host with its scripts.

The map names the script in `[MapScripts]` and has a section with the script's name. Each entry of that section is one numbered line:

```ini title="In the map file"
[MapScripts]
0=hello.lua

[hello.lua]
1=on("match_start", function()
2=  for _, house in ipairs(game.houses()) do
3=    house:message("Welcome to my map")
4=  end
5=end)
```

`addtomap.py` in the `docs/mod-scripts` folder of the OpenTS source does this for a script file. It needs Python 3 and keeps the old map with `.bak` added to its name. Run it again after changing the script:

    python addtomap.py hello.lua mymap.map

When you write the lines yourself:

- Number them from 1. The order in the file does not matter, and an error in the debug log gives this number.
- Do not use a semicolon, because the map file cuts the line off there. Write `\059` for a semicolon in a text.
- Keep a text on one line, because spaces at the start and end of a line are lost.
- Give the map a new file name when you share a changed version. A player who has a map with the same name, size and `[Digest]` section keeps the old one, and the match then stops at its start. `addtomap.py` renews that section.

A script inside the map replaces a script with the same name under `[MapScripts]` of the mod. When the mod has that name under `[Scripts]`, the match does not start. The scripts inside a map run after the mod's scripts, and a map can have several.

A saved match contains the scripts of its map, so changing the map does not affect it.

:::caution
A map from another player runs its scripts on your computer without asking. Scripts cannot reach files, the network or other programs, but a bug in the game could let a harmful script do more. Play maps from people you trust.
:::

## Your own values in the rules

Types, weapons and warheads also have `ini(key)`, which reads a value that you add to their section of the rules. Start the line with `Lua.`, and leave that out in the script:

```ini
[MMCH]
Lua.Shield=200
```

```lua
local shield = rules.type("MMCH"):ini("Shield")  -- 200
```

The result is a whole number, `true` or `false` for `yes`, `no`, `true` and `false`, text for anything else, and `nil` when the line is missing. A map can override the value like any other rule. Players with different values cannot start a network game together, and a saved match keeps the values it started with.
