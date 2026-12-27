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

The game runs a mod's [Lua scripts](/systems/lua-scripts/) from the list in this file. Without the file, a match runs no scripts.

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

A map can name scripts but cannot contain any. The match does not start when a script is missing, has an error while loading, or is not listed by the mod. A network game also stops at its start when the players have different scripts, and the debug log's start state table then has a row for each script file.

## Scripts for one map

A script under `[MapScripts]` runs only on a map that names it in a `[MapScripts]` section of its own:

```ini title="In the map file"
[MapScripts]
0=hill.lua
```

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
