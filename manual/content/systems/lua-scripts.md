---
title: Lua scripts
summary: "How the scripts of a mod or map run, what they can remember, and what stops them."
category: maps-scenarios
keys: []
related:
  - type: format
    id: scripts-ini
  - type: system
    id: lua-events
  - type: system
    id: lua-functions
  - type: system
    id: lua-questions-and-buttons
  - type: system
    id: network-synchronization
---

A mod or a map can change a match with Lua scripts. A mod lists its scripts in [`SCRIPTS.INI`](/formats/scripts-ini/), and a map can [hold its own](/formats/scripts-ini/#scripts-inside-a-map). Every machine in a network game runs the same scripts in the same order, so a script changes the game for everyone at once.

## Writing a script

The file runs once, when the match loads. Register every handler there; `on` and `timer` do not work later. Global variables can be set only while the file loads.

```lua
on("match_start", function()
  state.kills = 0
end)

on("destroyed", function(e)
  state.kills = state.kills + 1
end)
```

[Lua events](/systems/lua-events/) lists what `on` can react to, and [Lua functions](/systems/lua-functions/) lists what a handler can do. The `docs/mod-scripts` folder of the OpenTS source has complete example scripts, which these pages name by their file.

## Asking for a version

`game.api_version` is the version of the script functions, now 1. It goes up when scripts can use something new. Start a script with the version that it needs:

```lua
game.require_version(1)
```

In a game with an older version, the match does not start, and the message names both versions.

## Keeping data

Only `state` is saved. It holds whole numbers, text, `true`, `false`, and tables of these. Local variables are lost when a saved match loads, so anything the script must remember belongs in `state`.

Storing a table in `state` copies it. Change the copy through `state`:

```lua
local list = { 1, 2 }
state.list = list
table.insert(list, 3)        -- does not change state.list
table.insert(state.list, 3)  -- does
```

An object or house cannot be stored. Store its `.id` and get it back with `game.object(id)` or `game.house(id)`.

## Data for one object or house

Every object and house has a table called `data` for the script's own values. It is saved, and it holds the same kinds of values as `state`:

```lua
on("created", function(e)
  e.object.data.shield = 200
end)

on("damaged", function(e)
  if e.target:is_valid() then
    e.target.data.hits = (e.target.data.hits or 0) + 1
  end
end)
```

Each script has its own `data`, so two scripts can use the same name for different values. Setting `object.data` to a new table replaces everything in it, and setting it to `nil` clears it.

| What happens to the object | Its data |
| --- | --- |
| It changes owner, or enters or leaves a transport | Stays |
| It deploys into a building, or undeploys | Moves to the new object |
| It is destroyed or sold | Is in `e.data` during `destroyed` or `sold`, and is then removed |
| It leaves the game in another way | Is removed |

A house keeps its data for the whole match.

## What Lua leaves out

Scripts have `assert`, `error`, `getmetatable`, `ipairs`, `pairs`, `select`, `setmetatable`, `tonumber`, `tostring` and `type`, and these library functions:

- `math`: `abs`, `ceil`, `floor`, `max`, `maxinteger`, `min`, `mininteger`, `tointeger`, `type`, `ult`
- `string`: `byte`, `char`, `find`, `format`, `len`, `lower`, `rep`, `reverse`, `sub`, `upper`
- `table`: `concat`, `insert`, `pack`, `remove`, `sort`, `unpack`

`string.find` looks for exact text and has no patterns. `pairs` visits keys in order: `false`, `true`, numbers, then text. It raises an error when a key is a fraction.

An object, a table or a function cannot be a table key, and storing one raises an error. Use an object's or house's `.id` as the key.

`table.sort` keeps the order of values that compare as equal.

## Limits

| Limit | Value | At the limit |
| --- | --- | --- |
| Instructions in one handler | 100,000 | The handler fails |
| Instructions in one frame | 1,000,000 | The remaining handlers run in the next frame; handlers of `before_` events are skipped |
| Errors in one handler | 5 | The handler is switched off |
| Values in `state` and `data`, all scripts | 65,536 | The handler fails |
| Waiting timers | 4,096 | The handler fails |
| Length of one text | 16,384 bytes | The handler fails |
| Waiting events | 8,192 | All scripts stop |
| Memory, all scripts | 64 MB | All scripts stop |

A handler that fails keeps the changes it already made to the game and to `state`. A failed handler of a `before_` event changes nothing. The debug log has the error with its file, line and frame.

When all scripts stop, the match continues without them and shows a message. If that happens on one machine only, the game goes out of sync.

## Finding a desync

The [out-of-sync report](/using/out-of-sync-reports/) has a `Mod scripts` section with the script checksum, the latest 256 calls that changed the game, and every value in `state` and `data`. The first line that differs between two reports shows the script and line to look at.
