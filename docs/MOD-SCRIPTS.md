# Mod scripts

A mod can change a match with Lua scripts. Every machine in a network game runs the same
scripts in the same order, so a script changes the game for everyone at once.

`docs/mod-scripts` holds two working examples and the file that lists them.

## Installing scripts

The game reads `SCRIPTS.INI` and the scripts it names through the same file lookup as the
rules files, from a folder or a MIX file. A script name uses lower-case letters, digits, `-`,
`_` and `.`, and ends in `.lua`.

| Section of `SCRIPTS.INI` | Scripts that run |
| --- | --- |
| `[Scripts]` | In every match |
| `[MapScripts]` | On maps whose own `[MapScripts]` section names them |

A map can name scripts but cannot contain any. The match does not start when a script is
missing, has an error while loading, or is not listed by the mod. A network game also stops at
its start when the players have different scripts, and the debug log's start state table then
has a row for each script file.

## Writing a script

The file runs once, when the match loads. Register every handler there; `on` and `timer` do
not work later. Global variables can be set only while the file loads.

```lua
on("match_start", function()
  state.kills = 0
end)

on("destroyed", function(e)
  state.kills = state.kills + 1
end)
```

### Keeping data

Only `state` is saved. It holds whole numbers, text, `true`, `false`, and tables of these.
Local variables are lost when a saved match loads, so anything the script must remember belongs
in `state`.

Storing a table in `state` copies it. Change the copy through `state`:

```lua
local list = { 1, 2 }
state.list = list
table.insert(list, 3)        -- does not change state.list
table.insert(state.list, 3)  -- does
```

An object or house cannot be stored. Store its `.id` and get it back with `game.object(id)` or
`game.house(id)`.

### Events

| Event | When | Fields |
| --- | --- | --- |
| `match_start` | The first frame of a new match | |
| `match_loaded` | The first frame after a saved match loads | |
| `before_damage` | Before damage is applied | `target`, `source`, `amount`, `warhead` |
| `damaged` | After damage | `target`, `source`, `amount` |
| `destroyed` | After an object is destroyed | `object_id`, `type`, `house`, `cell`, `cost`, `killer_house` |
| `created` | The first time an object is on the map | `object`, `house` |
| `captured` | A building changes owner | `object`, `old_house`, `new_house` |
| `house_defeated` | A house is defeated | `house` |

`source` and `killer_house` are `nil` when nothing in particular caused the event. Selling or
capturing an object is not a `destroyed` event. An object that was in the map file when the
match started has no `created` event.

Every event except `before_damage` is handled after the frame's game logic. An event that a
script causes is handled in the next frame.

`on(event, handler, { priority = 1 })` returns a subscription with `:off()` and `:resume()`.
Handlers with a higher priority run first. Equal priorities run in the order of `SCRIPTS.INI`,
then in the order they were registered.

### Changing damage

A `before_damage` handler can call `e:add(n)`, `e:percent(n)` and `e:cancel()`. The game adds up
the changes of every handler and applies them once:

    damage = (amount + all add) * (100 + all percent) / 100, rounded down

The result does not depend on which script ran first. Two handlers that each call
`e:percent(-50)` therefore cancel all damage. `amount` is the damage after armor. Damage that
the game forces, such as `:destroy()`, does not reach these handlers, and a handler cannot
change the game in any other way.

### Functions

| Function | Result |
| --- | --- |
| `after(frames, name, data)` | Runs the timer once, and returns a number for `cancel` |
| `cancel(number)` | `true` when the timer was still waiting |
| `timer(name, handler)` | Registers a timer that `after` can start |
| `random(low, high)` | A whole number, the same on every machine |
| `print(...)` | Writes to the debug log |
| `game.frame()` | The frame number |
| `game.object(id)`, `game.house(id)` | The object or house with that ID |
| `game.houses()` | Every house that plays, without observers and neutral houses |
| `world.spawn(type, { house = h, cell = c })` | The new object, or `nil` when it does not fit there |
| `world.objects_near(cell, radius, { house = h, type = t })` | Matching objects, ordered by ID; the filter is optional |

A cell is a table such as `{ x = 40, y = 52 }`.

| Method | Result |
| --- | --- |
| `object:is_valid()` | `false` once the object is dead |
| `object:type()`, `:house()`, `:cell()`, `:health()` | The object's properties |
| `object:set_health(n)` | Sets the strength, up to the type's maximum |
| `object:order(mission, target)` | `true` when the order was given; the target is an object, a cell or nothing |
| `object:destroy()` | Destroys the object |
| `house:credits()`, `:is_human()`, `:is_defeated()` | The house's properties |
| `house:add_credits(n)` | Pays the house, or charges it when `n` is negative |
| `house:message(text)` | Shows the text to that house's player only |

A dead object raises an error in every method except `is_valid`.

### What Lua leaves out

Scripts have `assert`, `error`, `getmetatable`, `ipairs`, `pairs`, `select`, `setmetatable`,
`tonumber`, `tostring` and `type`, and these library functions:

- `math`: `abs`, `ceil`, `floor`, `max`, `maxinteger`, `min`, `mininteger`, `tointeger`, `type`, `ult`
- `string`: `byte`, `char`, `find`, `format`, `len`, `lower`, `rep`, `reverse`, `sub`, `upper`
- `table`: `concat`, `insert`, `pack`, `remove`, `sort`, `unpack`

`string.find` looks for exact text and has no patterns. `pairs` visits keys in order: `false`,
`true`, numbers, then text. It raises an error when a key is an object or another table; use the
object's `.id` as the key.

## Limits

| Limit | Value | At the limit |
| --- | --- | --- |
| Instructions in one handler | 100,000 | The handler fails |
| Instructions in one frame | 1,000,000 | The remaining handlers run in the next frame; `before_damage` handlers are skipped |
| Errors in one handler | 5 | The handler is switched off |
| Values in `state`, all scripts | 65,536 | The handler fails |
| Waiting timers | 4,096 | The handler fails |
| Length of one text | 16,384 bytes | The handler fails |
| Waiting events | 8,192 | All scripts stop |
| Memory, all scripts | 64 MB | All scripts stop |

A handler that fails keeps the changes it already made to the game and to `state`. A failed
`before_damage` handler does not change the damage. The debug log has the error with its file,
line and frame.

When all scripts stop, the match continues without them and shows a message. If that happens on
one machine only, the game goes out of sync.

## Finding a desync

The [out-of-sync report](../manual/content/using/out-of-sync-reports.md) has a `Mod scripts`
section with the script checksum, the latest 256 calls that changed the game, and every value in
`state`. The first line that differs between two reports shows the script and line to look at.
