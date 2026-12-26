# Mod scripts

A mod can change a match with Lua scripts. Every machine in a network game runs the same
scripts in the same order, so a script changes the game for everyone at once.

`docs/mod-scripts` holds example scripts and the file that lists them.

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

### Data for one object or house

Every object and house has a table called `data` for the script's own values. It is saved, and it
holds the same kinds of values as `state`:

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

Each script has its own `data`, so two scripts can use the same name for different values. Setting
`object.data` to a new table replaces everything in it, and setting it to `nil` clears it.

| What happens to the object | Its data |
| --- | --- |
| It changes owner, or enters or leaves a transport | Stays |
| It deploys into a building, or undeploys | Moves to the new object |
| It is destroyed | Is in `e.data` during `destroyed`, and is then removed |
| It is sold or leaves the game in another way | Is removed |

A house keeps its data for the whole match.

### Events

| Event | When | Fields |
| --- | --- | --- |
| `match_start` | The first frame of a new match | |
| `match_loaded` | The first frame after a saved match loads | |
| `before_damage` | Before damage is applied | `target`, `source`, `amount`, `warhead` |
| `damaged` | After damage | `target`, `source`, `amount` |
| `destroyed` | After an object is destroyed | `object_id`, `type`, `house`, `cell`, `cost`, `killer_house`, `data` |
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

A cell is a table such as `{ x = 40, y = 52 }`. Cells that the game returns also have the methods
under [Cells](#cells).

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

## Engine functions

These functions call the engine directly. They work only inside a handler, except `rules.type`,
which also works while the file loads. Where a table says "`true` when", the function returns
`false` and leaves the object as it was in every other case.

Alliances, `defeat`, `win`, `reveal_map`, `set_owner`, superweapons and production have not been
checked in a network game. Use them in skirmish until they have been.

### Houses

| Method | Result |
| --- | --- |
| `house:power_output()`, `:power_drain()`, `:score()` | Whole numbers |
| `house:base_cell()` | The middle of the base; without buildings, the start position or a unit's cell; `nil` when there is none |
| `house:count(type)` | How many the house has, with passengers and without objects in production |
| `house:is_ally(other)` | `true` when this house treats the other as an ally |
| `house:make_ally(other)` | `true` when both sides are allies afterwards; it never leaves a one-sided alliance |
| `house:make_enemy(other)` | `true` when the alliance is over |
| `house:defeat()` | Destroys everything the house owns; `true` when the house was still playing |
| `house:win()` | Defeats every house that is not an ally both ways; `true` when the house was still playing |
| `house:reveal_map()` | Shows the whole map to the house |
| `house:produce(type)` | `"ok"`, `"illegal"` when the house may not build it, or `"cant"` when production did not start |
| `house:factory(type)` | The production of that type, or `nil` |
| `house:create_team(name)` | A team of that team type, or `nil` when the type's limit is reached |
| `house:superweapon(name)` | The superweapon with that INI name, or `nil` |

A type is an INI name or a value from `rules.type`. An unknown name raises an error.

### Objects

| Method | Result |
| --- | --- |
| `object:kind()` | `"building"`, `"infantry"`, `"vehicle"` or `"aircraft"` |
| `object:max_health()` | The type's full strength |
| `object:rank()`, `:set_rank(name)` | `"rookie"`, `"veteran"` or `"elite"` |
| `object:set_owner(house)` | `true` when the house owns it afterwards; an object inside a transport cannot change owner |
| `object:set_armor(percent)`, `:set_firepower(percent)` | 100 is normal; armor at 200 halves the damage taken |
| `unit:set_speed(percent)` | 100 is normal |
| `object:ammo()`, `:set_ammo(n)` | `ammo` is `nil` when the type never runs out, and `set_ammo` then raises an error |
| `object:cloak()`, `:uncloak()` | `true` when the object is on the map; a type that cloaks by itself cloaks again after `uncloak` |
| `unit:add_waypoint(cell)` | Adds a cell to the unit's route; `true` when the unit is on the map |
| `unit:teleport(cell)` | `true` when the unit moved; infantry and vehicles only |

`teleport` returns `false` when the cell is blocked, or when the unit is in a transport, in the
air, underground, or still inside a factory. A unit that moved has lost its earlier orders.

### Buildings and production

| Method | Result |
| --- | --- |
| `building:turn_on()`, `:turn_off()` | `true` when the switch is in that position afterwards |
| `building:is_powered()` | `true` when it is switched on and has power |
| `building:repair(on)` | `true` when repairs are on, or off, as asked |
| `building:sell()` | `true` when the sale started |
| `building:set_primary()` | `true` when it is the primary factory |
| `factory:is_valid()` | `false` once the production has ended |
| `factory:progress()` | 0 to 100 |
| `factory:pause()`, `:cancel()` | `true` when it worked; `false` for a computer building's own production |

Call `house:produce` with the same type to continue a paused production.

### Teams

| Function | Result |
| --- | --- |
| `game.team(id)` | A team that a script created, or `nil` when it has disbanded |
| `team:is_valid()`, `:is_empty()` | A team can disband at any time, so check `is_valid` first |
| `team:members()` | A list ordered by ID |
| `team:add(unit)` | `true` when the unit joined; the team type must have a place for it |
| `team:remove(unit)` | `true` when the unit was a member |
| `team:set_target(object)` | `true` when the object is on the map |

### Cells

| Function | Result |
| --- | --- |
| `world.cell(x, y)`, `world.cell(cell)` | The cell with its methods, or `nil` outside the map |
| `world.waypoint(n)` | The map's waypoint, or `nil` |
| `world.free_cell(cell)` | A clear cell near this one, or `nil` |
| `world.random_cell()` | A cell on the map, or in rare cases `nil` |
| `world.place_crate()` | `true` when a crate was placed |
| `cell:land()` | The land type, such as `"Clear"` or `"Water"` |
| `cell:unit()`, `:building()` | The object there, or `nil` |
| `cell:is_buildable()` | `true` when a building could stand there |
| `cell:tiberium_value()` | The credits it is worth |
| `cell:place_tiberium(name, amount)` | `true` when it was placed |
| `cell:reduce_tiberium(amount)` | The amount that was removed |

A cell kept in `state` loses its methods. Get them back with `world.cell(state.spot)`.

### Rules

`rules.type(name)` returns a type, or `nil`. Scripts can read these values but not change them.

| Value | Fields and methods |
| --- | --- |
| Type | `name`, `cost`, `max_health`, `sight`, `ammo`, `passengers`, `tech_level`, `weapon(slot)` |
| Weapon | `name`, `damage`, `reload` in frames, `range` with 256 to a cell, `warhead` |
| Warhead | `name`, `percent_against(type)` |

Types, weapons and warheads also have `ini(key)`, which reads a value that you add to their section
of the rules. Start the line with `Lua.`, and leave that out in the script:

```ini
[MMCH]
Lua.Shield=200
```

```lua
local shield = rules.type("MMCH"):ini("Shield")  -- 200
```

The result is a whole number, `true` or `false` for `yes`, `no`, `true` and `false`, text for
anything else, and `nil` when the line is missing. A map can override the value like any other
rule. Players with different values cannot start a network game together, and a saved match keeps
the values it started with.

`weapon(slot)` takes 1 to 3 and returns `nil` for an empty slot. A weapon without a warhead has
`nil` in `warhead`.

### Superweapons and effects

| Function | Result |
| --- | --- |
| `superweapon:grant(once)` | `true` when the house did not have it; `once` gives a single charged shot |
| `superweapon:remove()` | `true` when the house had it |
| `superweapon:charge()`, `:is_ready()` | `true` when it can fire |
| `superweapon:fire(cell)` | `true` when it was ready and in range |
| `world.explosion(cell, { damage = n, warhead = name })` | Without `warhead`, uses the C4 warhead |
| `world.ion_cannon(cell)` | Needs no superweapon |
| `world.ion_storm(frames)` | `true` when a storm started, `false` when one is already active |
| `world.end_ion_storm()` | Ends the storm |

## Testing saved matches

`savetest.lua` checks that a match continues after a load. List it under `[Scripts]`, start a
skirmish, save after the message `Save test: ready, save now`, and load that save. After 60
frames it shows `Save test: PASS`, or `FAIL` with the values that changed. The debug log has the
same line.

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
| Values in `state` and `data`, all scripts | 65,536 | The handler fails |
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
`state` and `data`. The first line that differs between two reports shows the script and line to look at.
