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

### Asking for a version

`game.api_version` is the version of the script functions, now 1. It goes up when scripts can use
something new. Start a script with the version that it needs:

```lua
game.require_version(1)
```

In an older game, the match then does not start and the message names both versions.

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
| `trigger` | A map trigger runs its actions | `name`, `code`, `house`, `object`, `cell` |
| `answer` | A question from this script is answered | `house`, `question`, `answer`, `by` |
| `button` | A player presses a button from this script | `house`, `button`, `cell` |
| `before_build` | Before a house starts or queues a production | `house`, `type`, `price` |
| `production_started` | A factory starts on an object | `house`, `type`, `price` |
| `production_finished` | An object is complete, before it leaves the factory or is placed | `house`, `type`, `price` |
| `production_cancelled` | An object in a factory is given up and its money returned | `house`, `type`, `price` |
| `superweapon_fired` | A house uses a superweapon | `house`, `name`, `cell` |
| `crate_taken` | A unit picks up a crate | `house`, `object`, `cell`, `content` |
| `before_capture` | Before infantry captures a building or a vehicle | `object`, `house`, `by` |
| `before_superweapon` | Before a house uses a superweapon | `house`, `name`, `cell` |
| `before_crate` | Before a unit picks up a crate; a handler can choose the content | `house`, `object`, `cell` |
| `area_entered`, `area_left` | A unit enters or leaves an area of this script; see [Areas](#areas) | `area`, `object`, `house` |
| `promoted` | An object becomes veteran or elite during the match | `object`, `house`, `rank` |
| `entered_transport`, `left_transport` | A unit gets into or out of a transport | `object`, `transport`, `house` |
| `sold` | A building or vehicle is sold | `object_id`, `type`, `house`, `cell`, `price`, `data` |
| `repaired` | Repairs bring an object back to full strength | `object`, `house` |
| `power_low`, `power_restored` | A house needs more power than it makes, or has enough again | `house` |
| `alliance_made`, `alliance_broken` | A house allies with another, or ends the alliance | `house`, `other` |

`source` and `killer_house` are `nil` when nothing in particular caused the event. Selling or
capturing an object is not a `destroyed` event. An object that was in the map file when the
match started has no `created` event.

In a `trigger` event, `name` is the trigger's name in the map editor and `code` is its ID in the
map file. `object` and `cell` say what set the trigger off and where, and are `nil` when nothing
in particular did. To let a map call a script, give a trigger any action and check its name:

```lua
on("trigger", function(e)
  if e.name == "Ambush" then
    e.house:run_action(106, { house = e.house, p3 = 500 })  -- give 500 credits
  end
end)
```

`production_cancelled` can follow `production_finished`, because a player can give up a building
that is ready to place. Removing a unit that still waits in the queue has no event.

In a `superweapon_fired` event, `name` is the superweapon's INI name, and `cell` is `nil` for a
superweapon without a target, such as the firestorm defense. `world.ion_cannon` and the other
`world` effects are not superweapons and have no event.

In a `crate_taken` event, `content` is the crate's name in the `[Powerups]` section, such as
`"Money"` or `"Veteran"`. A `"Unit"` crate pays money when its unit cannot appear. The object can
be dead when the handler runs, because some crates explode.

`rank` is `"veteran"` or `"elite"`. A unit that arrives with a rank, such as a reinforcement, has
no `promoted` event. A carryall counts as a transport for the vehicle it lifts. A passenger that
dies inside its transport has no `left_transport` event. `price` in a `sold` event is the money
that the house got back; selling a wall or a building's upgrade has no event.

When one house allies with another, only that side has made the alliance, so `alliance_made` comes
once for each side. `alliance_broken` comes once and ends it for both.

Every event except those that start with `before_` is handled after the frame's game logic. An event
that a script causes is handled in the next frame.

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

### Changing production

A `before_build` handler can use the same three calls. `e:add(n)` and `e:percent(n)` change the
price of this one object with the same formula, and `e:cancel(reason)` refuses the production.
The reason is optional, at most 200 bytes long, and shown to that house's player only.

```lua
on("before_build", function(e)
  if e.type == "GAPLUG" and e.house:credits() < 5000 then
    e:cancel("An upgrade center needs 5000 credits in the bank")
  elseif e.type == "MMCH" then
    e:percent(-25)
  end
end)
```

- A unit that goes into the queue asks twice: when the player orders it and when the factory
  starts on it. The second answer sets the price. When the second answer is a refusal, the unit
  leaves the queue and the next one gets its turn.
- Resuming a paused production does not ask again.
- Giving up a production returns what was paid for it. Selling a finished object still pays by
  the normal price, so a large discount lets a player earn money by selling.
- The sidebar shows the normal price, and a refused object keeps its picture there.
- A computer house asks too. When its next base building is refused, it keeps trying that building
  and does not go on to the next one, so do not refuse buildings to a computer house for long.

`economy.lua` is a complete example with these prices, crates and superweapons.

### Refusing captures, superweapons and crates

A handler of `before_capture`, `before_superweapon` or `before_crate` can only call
`e:cancel(reason)`. The house's own player sees the reason.

- A refused capture leaves the infantry unharmed beside the target, without orders. `by` is that
  soldier and `house` is its house. A hijacker that stands in the way of the vehicle it hunts is
  run over instead. Captures by map triggers and `:set_owner()` do not ask.
- A refused superweapon stays ready. Switching the firestorm defense off does not ask.
- A refused crate stays on the map, and the unit walks over it.

A `before_crate` handler can also call `e:choose(content)` with a name from the `[Powerups]` section,
such as `"Money"` or `"Veteran"`. The crate then holds that instead of a random content. The first
choice counts when several handlers choose. A name that does not exist is written to the debug log,
and the content stays random.

```lua
on("before_superweapon", function(e)
  if game.frame() < 9000 then
    e:cancel("Superweapons are not allowed yet")
  end
end)
```

### Areas

| Function | Result |
| --- | --- |
| `world.add_area(name, { cell = c, radius = r })` | A circle of cells; without `radius`, one cell |
| `world.add_area(name, { from = a, to = b })` | A rectangle between two cells |
| `world.area_units(name)` | The units inside, ordered by ID, or `nil` without such an area |
| `world.remove_area(name)` | `true` when there was such an area; no `area_left` events follow |

`add_area` returns `false` when the script already has 64 areas. Adding an area with a name that
exists moves it, and only units for which that makes a difference have events.

The game checks areas every 4 frames, so a fast unit can cross the corner of an area without an
event. Vehicles, infantry and landed aircraft count. Passengers, aircraft in flight and buildings do
not. A unit that dies, boards a transport or takes off leaves the area, so `e.object` can be dead in
`area_left`. When a unit in the area changes owner, it leaves for the old house and enters for the
new one, and `house` says which.

`outpost.lua` is a complete example with an area, a button with a target and a refused capture.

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

## Questions and buttons

A script can ask a player a question and give a player buttons. Both appear in a small panel at the
left edge of the map, on that player's screen only. The match keeps running, in a skirmish as in a
network game.

```lua
on("match_start", function()
  for _, house in ipairs(game.houses()) do
    house:ask("bonus", {
      text = "Choose your starting bonus",
      answers = {
        { id = "money", text = "5000 credits" },
        { id = "tanks", text = "Two Titans" },
      },
      default = "money",
      frames = 900,
    })
  end
end)

on("answer", function(e)
  if e.question == "bonus" and e.answer == "money" then
    e.house:add_credits(5000)
  end
end)
```

`choices.lua` is a complete example with a question and a button.

| Method | Result |
| --- | --- |
| `house:ask(name, options)` | `true` when the question is open or waits for its turn |
| `house:cancel_question(name)` | `true` when it was open or waiting; no `answer` event follows |
| `house:add_button(name, options)` | `true` when the button is there; a second call changes it |
| `house:set_button(name, options)` | `true` when there is such a button; leaves out what does not change |
| `house:remove_button(name)` | `true` when there was such a button |

A question has these options:

| Option | Meaning |
| --- | --- |
| `text` | The question, up to 500 bytes |
| `answers` | 2 to 8 answers, each with an `id` for the script and a `text` of up to 64 bytes |
| `default` | The `id` that counts when nobody answers; without it, the first answer |
| `frames` | How long the question stays open; without it, until it is answered |

A button has `text`, up to 64 bytes, and optionally `tip`, the text that appears when the pointer
rests on it, `enabled`, which is `true` or `false`, and `target`.

With `target = "cell"`, a press does not reach the script yet. The player first clicks a cell on the
map, and the `button` event then has it as `cell`. A right click or a second press on the button
stops that. The player can choose a cell under the shroud, so check `cell:is_shrouded(house)` when
that matters. `target = false` makes it an ordinary button again.

Players can bind keys to the buttons in the keyboard options, as Mod Button 1 to 8 from the top of
the panel down. No key is bound at first, because a script cannot know which keys a player uses. The
panel shows the key beside the button's text.

`by` in the `answer` event says who decided:

| `by` | When |
| --- | --- |
| `"player"` | The player clicked the answer |
| `"computer"` | The house has no human player, so an answer was picked at random |
| `"timeout"` | The time was over, so the default counts |
| `"defeat"` | The house was defeated, so the default counts |

A house sees one question at a time. Up to 8 more wait, and the time of a question starts when it
opens. A house can have up to 8 buttons. At these limits, and for an observer or a defeated house,
`ask` and `add_button` return `false`. Asking a question that is still open or waiting also returns
`false`.

A click reaches the scripts a moment later, on every machine in the same frame. Until then the
answer or button cannot be clicked again. A click on a question that has closed, or on a button that
was disabled in the meantime, does nothing. Computer players do not press buttons.

Two scripts can use the same names. Each gets only the answers and presses of its own questions and
buttons. Open questions, the time left and buttons are saved with the match.

A mod can change the look of the panel with its own `scriptpanel.rcss`; see
[UI files](../manual/content/systems/ui-files.md).

## Engine functions

These functions call the engine directly. They work only inside a handler, except `rules.type`,
which also works while the file loads. Where a table says "`true` when", the function returns
`false` and leaves the object as it was in every other case.

Alliances, `defeat`, `win`, `reveal_map`, `set_owner`, superweapons and production have not been
checked in a network game. Use them in skirmish until they have been. The same goes for the
functions that `apitest.lua` tries.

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
| `house:produce(type)` | `"ok"`, `"illegal"` when the house may not build it or a `before_build` handler refused, or `"cant"` when production did not start |
| `house:factory(type)` | The production of that type, or `nil` |
| `house:create_team(name)` | A team of that team type, or `nil` when the type's limit is reached |
| `house:superweapon(name)` | The superweapon with that INI name, or `nil` |
| `house:country()` | The house's country; see [Rules](#rules) |
| `house:enemy()` | The house that the computer fights first, or `nil` |
| `house:kills()`, `:losses()` | Units and buildings destroyed and lost |
| `house:cost()`, `:set_cost(percent)` | The price of what it builds, as a percentage of the rules |
| `house:build_time()`, `:set_build_time(percent)` | The time to build, as a percentage of the rules |
| `house:set_ai_triggers(on)` | Lets the computer create teams from its AI triggers |
| `house:set_base_building(on)` | Lets the computer build its base |
| `house:hunt()` | Sends all of the house's units to attack |
| `house:sell_all()` | Sells all of the house's buildings |
| `house:shroud_map()` | Hides the map again; `false` for a house that always sees the whole map |
| `house:base_plan()` | What a computer house builds, in order: a list of tables with `type`, `cell` and `built` |
| `house:next_building()` | The first entry of that list that is not built, or `nil` |
| `house:add_to_plan(type, cell, position)` | Adds a building to that list; without a cell the computer picks the place, and without a position it comes last |
| `house:remove_from_plan(position)` | `true` when the list had such an entry; the first is 1 |
| `house:ai_choice(type)` | What a computer house builds next in the queue that the type uses, or `nil` |
| `house:can_build(type)` | `true` when the house has what it needs to build the type |
| `house:factory_count(type)` | How many factories the house has for that type's queue |
| `house:total_built(type)`, `:total_destroyed(type)`, `:total_captured(type)` | How many of the type the house has built, destroyed and captured so far; only buildings are counted as captured |
| `house:has_radar()` | `true` with a powered radar building or free radar |
| `house:threat(cell)` | How dangerous the area around the cell is for the house, as the computer counts it; 0 is safe |
| `house:pause_teams(priority)` | Frees the units of the house's teams below that priority, as when its base needs help |
| `house:player_name()` | The player's name, as the match shows it |
| `house:show_message(text, { frames = n, color = h })` | Like `message`, with its own duration, in the color of the house `h` |
| `game.mode()` | `"campaign"`, `"skirmish"` or `"network"` |
| `game.speed()` | The speed setting of the match, where 0 is the fastest |
| `game.campaign()` | The INI name of the campaign, or `nil` outside a campaign |
| `game.settings()` | A table of `true` and `false`: `fog_of_war`, `shroud_grows`, `tiberium_grows`, `tiberium_spreads`, `harvester_truce`, `bridges_destroyable`, `meteorites`, `ion_storms`, `visceroids`, `alliances_fixed`, `bases` |

A type is an INI name or a value from `rules.type`. An unknown name raises an error.

The difficulty and the country set the percentages that a house starts with, so `cost` and
`build_time` are not always 100.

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
| `object:mission()` | The current mission, such as `"Guard"` |
| `object:target()`, `unit:destination()` | An object, a cell or `nil` |
| `object:facing()` | 0 to 7, clockwise from north |
| `object:armor()`, `:firepower()`, `unit:speed()` | The percentages that the `set_` functions change |
| `object:sensor_radius()` | In cells |
| `object:group()`, `:set_group(n)` | The group number that map triggers and teams use |
| `unit:in_team()`, `:is_harvesting()` | `true` or `false` |
| `unit:can_reach(cell)` | `true` when the ground connects them for this unit |
| `unit:stop()`, `:scatter()` | `true` when the unit can take orders |
| `unit:clear_route()` | Removes the cells that `add_waypoint` added |
| `object:flash(frames)` | Makes it flash for that time, or stops it with 0; `true` when it is on the map |
| `object:stun(frames)` | Switches it off for that time; `false` for aircraft |
| `unit:can_deploy()`, `:deploy()` | `deploy` is `true` when the order was given; the unit may still find no room |
| `object:passengers()` | A list of the units inside |
| `transport:load(unit)` | `true` when the unit is inside; it must be on the ground, belong to an ally and fit |
| `transport:unload()` | `true` when the order was given |
| `object:altitude()`, `:in_air()` | The height above the ground in levels, and whether it flies or falls |
| `object:distance(target)` | The distance in cells to an object or a cell, rounded down |
| `unit:is_moving()`, `:turn(facing)` | `turn` is `true` when a unit that stood still starts to turn; 0 to 7, as in `facing` |
| `infantry:fear()`, `:set_fear(n)` | 0 to 255; from 10 the soldier lies down, and it wears off; `nil` or `false` for others |
| `infantry:is_prone()` | `true` when it lies down |
| `aircraft:crash()` | `true` when an aircraft in the air starts to crash |
| `aircraft:paradrop()` | Drops one soldier from an aircraft in the air; `true` when it jumped |
| `object:tiberium()`, `:tiberium_value()` | The Tiberium in it: a table of amounts by name, and the credits it is worth |
| `unit:empty_tiberium()` | Removes that Tiberium and returns the amount |
| `object:experience()`, `:set_experience(n)` | 100 is veteran and 200 is elite; the rules set the maximum |
| `object:contact()` | The building or unit that it is docked with, or `nil` |
| `object:loop_sound(name)` | Plays a sound again and again at the object, for players near enough to hear it; without a name, it stops |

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
| `factory:queue()` | The names of the units that wait behind this one |
| `factory:remove(type)` | `true` when one of them left the queue |

Call `house:produce` with the same type to continue a paused production.

| Method | Result |
| --- | --- |
| `building:power_output()`, `:power_drain()` | Whole numbers |
| `building:upgrades()` | A list of the names of its upgrades |
| `building:add_upgrade(type)` | `true` when the upgrade was installed, free of charge |
| `building:remove_upgrade()` | `true` when the latest upgrade was removed |
| `building:is_gate_open()`, `:open_gate()` | `false` for a building that is not a gate |
| `building:rally_point()`, `:set_rally_point(cell)` | Where new units go |
| `building:undeploy()` | `true` when it is turning back into a vehicle |
| `building:searchlight()`, `:set_searchlight(mode)` | `"still"`, `"sweep"`, `"circle"` or `"follow"`; `nil` or `false` for a building without a searchlight |

### Teams

| Function | Result |
| --- | --- |
| `game.team(id)` | A team that a script created, or `nil` when it has disbanded |
| `team:is_valid()`, `:is_empty()` | A team can disband at any time, so check `is_valid` first |
| `team:members()` | A list ordered by ID |
| `team:add(unit)` | `true` when the unit joined; the team type must have a place for it |
| `team:remove(unit)` | `true` when the unit was a member |
| `team:set_target(object)` | `true` when the object is on the map |
| `team:type()` | The name of its team type |
| `team:start()` | Starts without waiting for missing members; `false` for a team without members |
| `team:regroup()` | Stops the team's orders and gathers it near a building; `false` when a member is not on the map |
| `team:order()`, `:step()` | The order it follows, as text, and its place in the team's list of orders, or `nil` |
| `team:set_step(n)` | Goes on with that order; the first is 1 |
| `rules.team(name)` | A table with the team type's `name`, `limit`, `priority`, `tech_level`, `script`, `steps` and `members`, or `nil` |
| `rules.ai_triggers()` | A list of the triggers that computer houses pick teams from, with `name`, `weight`, `team` and `second_team` |

The orders of a team come from the map's or the rules' own team scripts, not from Lua. In
`members`, each key is a type and each value is how many the team wants. A higher `weight` makes a
trigger more likely, and it changes as its teams do well or badly.

### Cells

| Function | Result |
| --- | --- |
| `world.cell(x, y)`, `world.cell(cell)` | The cell with its methods, or `nil` outside the map |
| `world.waypoint(n)` | The map's waypoint, or `nil` |
| `world.free_cell(cell)` | A clear cell near this one, or `nil` |
| `world.random_cell()` | A cell on the map, or in rare cases `nil` |
| `world.place_crate(cell)` | `true` when a crate was placed; without a cell, in a random place |
| `cell:land()` | The land type, such as `"Clear"` or `"Water"` |
| `cell:unit()`, `:building()` | The object there, or `nil` |
| `cell:is_buildable()` | `true` when a building could stand there |
| `cell:tiberium_value()` | The credits it is worth |
| `cell:place_tiberium(name, amount)` | `true` when it was placed |
| `cell:reduce_tiberium(amount)` | The amount that was removed |
| `cell:height()` | The level of the ground |
| `cell:has_bridge()`, `:has_tunnel()`, `:has_wall()` | `true` or `false` |
| `cell:is_shrouded(house)`, `:is_fogged(house)` | What that house sees |
| `cell:destroy_wall()` | `true` when there was a wall |
| `cell:place_wall(type, house)` | `true` when the wall stands there; the type is the wall's building type |
| `cell:overlay()` | The name of the wall, crate, Tiberium or other overlay there, or `nil` |
| `cell:tile()` | A table with the terrain tile's `id`, `name`, `allows_burrowing` and `allows_tiberium` |
| `cell:tunnel_exit()` | The other end of the tunnel that starts there, or `nil` |
| `world.theater()` | The theater, such as `"TEMPERATE"` or `"SNOW"` |
| `world.terrain_near(cell, radius)` | The trees and other terrain objects within up to 64 cells, ordered by ID |
| `world.terrain(id)` | The terrain object with that ID, or `nil` when it is gone |
| `terrain:type()`, `:cell()`, `:is_valid()` | The terrain object's properties |
| `terrain:burn()`, `:destroy()` | `true` when it caught fire or falls; some terrain is immune |
| `world.veinholes()` | A list of tables with each veinhole's `cell`, `veins` and `health` |
| `world.grow_veins(cell)`, `world.shrink_veins(cell)` | One step for the veinhole on that cell; `true` when there is one |
| `cell:damage_bridge()` | `true` when the bridge was hit; one call can leave it standing |
| `cell:repair_bridge()` | `true` when there was a broken bridge to repair |
| `cell:crack_ice()` | The first call cracks the ice and the next one breaks it |
| `world.is_connected(a, b)` | `true` when a normal ground vehicle can drive between the cells |

A cell kept in `state` loses its methods. Get them back with `world.cell(state.spot)`.

### Map triggers

| Function | Result |
| --- | --- |
| `game.trigger(name)` | The trigger with that ID or name, or `nil` |
| `trigger:fire()` | Runs its actions without waiting for its events; `true` when one of them worked |
| `trigger:enable()`, `:disable()` | `false` when the trigger is no longer in the match |
| `trigger:is_enabled()`, `trigger.name`, `trigger.code` | The trigger's properties |
| `object:tag()` | The name of the tag on it, or `nil` |
| `object:set_tag(name)`, `cell:set_tag(name)` | Puts the tag on it, or takes the tag off without a name |
| `house:run_action(number, options)` | Runs a trigger action for that house |
| `game.get_global(v)`, `game.set_global(v, on)` | A global variable, by number or name |
| `game.get_local(v)`, `game.set_local(v, on)` | A local variable, by number or name |
| `game.mission_timer()` | The frames left, or `nil` when the timer is off |
| `game.start_mission_timer(frames)`, `game.stop_mission_timer()` | Shows or hides the timer |
| `game.set_free_radar(on)` | Gives everyone radar without a radar building |
| `world.reinforce(team, waypoint)` | `true` when the reinforcements arrive; the waypoint is optional |
| `world.light()`, `world.set_light(n)` | The light level from 0 to 200, where 100 is normal; the map changes to it step by step, and during an ion storm only after the storm |

A disabled trigger does not run when a script fires it.

`run_action` takes the action's number in the map editor and the values that the editor asks for:

| Option | For actions that need |
| --- | --- |
| `value` | A number, `true` or `false`, or the name of an animation, weapon, sound, voice, song, movie, superweapon or mission |
| `waypoint` | A place |
| `house` | A house |
| `team`, `trigger`, `tag` | The name of one |
| `building` | The building type of the "create building" action |
| `p3`, `p4`, `p5`, `p6` | The extra numbers, such as the amount of credits |

It raises an error when a value is missing or wrong. It also refuses the actions that work on the
object the trigger is attached to, because the object has functions for that, and the actions for
full-screen movies, zooming and the size of the map. A voice, song or movie that a player does
not have is skipped for that player.

### Rules

`rules.type(name)` returns a type, or `nil`. Scripts can read these values but not change them.

| Value | Fields and methods |
| --- | --- |
| Type | `name`, `kind`, `cost`, `max_health`, `armor`, `speed`, `sight`, `ammo`, `passengers`, `tech_level`, `build_limit`, `flight_level`, `deploys_into`, `category`, `prerequisites()`, `weapon(slot)` |
| Any type | Also `is_selectable`, `is_target`, `is_immune`, `is_crushable` |
| Infantry type | Also `is_engineer`, `is_cyborg`, `is_agent`, `is_hijacker`, `is_civilian`, `is_jumpjet`; other types have `nil` there |
| Vehicle type | Also `is_harvester`, `is_naval`, `deploys_to_fire`; other types have `nil` there |
| Aircraft type | Also `is_carryall`, `can_land`; other types have `nil` there |
| Building type | Also `power`, `power_drain`, `width`, `height`, `upgrades`, `is_factory`, `is_refinery`, `is_radar`, `is_wall`; other types have `nil` there |
| Weapon | `name`, `damage`, `reload` in frames, `range` and `minimum_range` with 256 to a cell, `warhead`, `burst`, `projectile`, `projectile_speed`, `hits_air`, `hits_ground`, `is_laser`, `is_railgun`, `is_sonic`, `is_suicide` |
| Warhead | `name`, `spread`, `is_fire`, `is_emp`, `destroys_walls`, `destroys_tiberium`, `hits_allies`, `percent_against(type)` |
| Superweapon | `name`, `kind`, `recharge_time` in frames, `needs_power` |
| `rules.general` | `ion_cannon_damage`, `lightning_damage`, `atom_damage`, `tiberium_explosion_damage`, `minimum_damage`, `maximum_damage`, `crate_money`, `crate_minimum`, `crate_maximum`, `queue_limit`, `gravity`, and as percentages `refund`, `repair_cost`, `condition_yellow`, `condition_red`, `crew_escape`, `veteran_combat`, `veteran_armor`, `veteran_speed`, `veteran_sight` |
| Country | `name`, `full_name`, `side`, `armor`, `firepower`, `cost`, `build_time`, `can_build(type)` |
| Side | `name`, `power_plant`, `crew`, `engineer`, `technician`, `hunter_seeker` |

`rules.country(name)` returns a country and `rules.superweapon(name)` a superweapon, or `nil`. A
country's four bonuses are percentages, and `can_build` reads only the type's `Owner=` line.
`prerequisites()` lists building names, and group names such as `"POWER"`.

These functions return a plain table, or `nil` for an unknown name:

| Function | Fields |
| --- | --- |
| `rules.tiberium(name)` | `name`, `value`, `power`, `growth_delay`, `spread_delay`, `maximum` for one cell |
| `rules.projectile(name)` | `name`, `turn_rate`, `cluster`, `hits_air`, `hits_ground`, `is_homing`, `is_arcing`, `is_invisible`, `is_inaccurate` |
| `rules.overlay(name)` | `name`, `is_wall`, `is_crate`, `is_tiberium`, `is_veins`, `is_rock`, `is_explosive` |
| `rules.terrain(name)` | `name`, `max_health`, `is_flammable`, `is_immune`, `spawns_tiberium`, `is_veinhole` |
| `rules.smudge(name)` | `name`, `width`, `height`, `is_crater`, `is_scorch` |
| `rules.debris(name)` | `name`, `duration`, `damage`, `damage_radius`, `is_meteor` |
| `rules.particle(name)` | `name`, `damage`, `radius`, `wind_effect` |
| `rules.crates()` | The shares of every crate content by name; a content's chance is its part of the total |
| `rules.production_categories()` | A list of the names that a type's `category` can have |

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
| `superweapon:time_left()` | The frames until it is ready |
| `superweapon:set_paused(on)` | Stops or continues the charging; `true` when it is as asked |
| `superweapon:fire(cell)` | `true` when it was ready and in range |
| `world.explosion(cell, { damage = n, warhead = name, radius = r })` | Without `warhead`, uses the C4 warhead; `radius`, up to 32 cells, spreads it over a wide area |
| `world.ion_cannon(cell)` | Needs no superweapon |
| `world.ion_storm(frames)` | `true` when a storm started, `false` when one is already active |
| `world.end_ion_storm()` | Ends the storm |
| `world.animation(name, cell)` | Plays an animation that does no damage |
| `world.emp(cell, radius, frames)` | An EMP blast, with the radius in cells |
| `world.fire(weapon, cell, target)` | Launches the weapon's projectile from the cell at an object or a cell; `false` when it cannot reach |
| `world.drop_pod(type, { house = h, cell = c })` | Lands a new soldier or vehicle in a drop pod; the unit, or `nil` when it cannot stand there |
| `world.laser(from, to, color, frames)` | Draws a beam that does no damage; the color is a number such as `0xFF0000` |
| `world.particles(name, cell)` | Starts a particle system from the rules, such as smoke or gas |
| `world.flash(cell, size)` | A flash of light, with a size from 1 to 63 |
| `world.wave(from, to, big)` | The shimmer that a laser leaves in the air; it does no damage |
| `world.debris(name, cell)` | Throws a piece of debris from the rules, which can do the damage that its type has |
| `world.smudge(name, cell)` | Puts a crater or scorch mark on the ground, where the ground allows one |
| `world.add_light(cell, { radius = r, brightness = n, red = n, green = n, blue = n })` | A lasting light; `radius` is in cells and the others are percentages from -200 to 200 |
| `world.light_source(id)` | The light with that `id`, or `nil` |
| `light:remove()`, `:is_valid()` | Takes the light away |
| `house:center_view(cell, speed)` | Moves that player's view to the cell; 1 is slow and 5 is fast |
| `house:follow(object)` | Lets that player's view follow the object; without one, it stops |
| `house:caption(text)` | Shows up to 63 bytes of text in the middle of that player's screen until the next call; without a text, it goes away |
| `house:play_sound(name, cell)` | Plays a sound for that house's player only; the cell is optional |
| `house:speak(name)` | Plays an EVA voice for that house's player only |
| `house:radar_ping(cell, kind)` | `"combat"`, `"noncombat"`, `"dropzone"`, `"base_attacked"`, `"harvester_attacked"` or `"enemy_sensed"` |

A sound or voice that does not exist is written to the debug log and raises no error.

`set_paused` works only for a superweapon that a building gives. The house charges it again as soon
as its buildings or its power change, so pause it again after such an event.

`world.fire` launches only the projectile. The beam of a laser or railgun and the fire of a
flamethrower come from the unit that shoots, so use `world.laser` or `world.particles` beside it.
Nobody gets credit for what the projectile destroys.

## Testing the functions

`apitest.lua` tries most of the engine functions in a real match. List it alone under `[Scripts]`,
start a skirmish against one computer player and wait until that player is defeated, after about
3,200 frames. The debug log then has a line such as `API TEST passengers: PASS` for every test. A
test that has neither `PASS` nor `FAIL` stopped with an error, which is in the log too.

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
| Instructions in one frame | 1,000,000 | The remaining handlers run in the next frame; handlers of `before_` events are skipped |
| Errors in one handler | 5 | The handler is switched off |
| Values in `state` and `data`, all scripts | 65,536 | The handler fails |
| Waiting timers | 4,096 | The handler fails |
| Length of one text | 16,384 bytes | The handler fails |
| Waiting events | 8,192 | All scripts stop |
| Memory, all scripts | 64 MB | All scripts stop |

A handler that fails keeps the changes it already made to the game and to `state`. A failed
handler of a `before_` event changes nothing. The debug log has the error with its file,
line and frame.

When all scripts stop, the match continues without them and shows a message. If that happens on
one machine only, the game goes out of sync.

## Finding a desync

The [out-of-sync report](../manual/content/using/out-of-sync-reports.md) has a `Mod scripts`
section with the script checksum, the latest 256 calls that changed the game, and every value in
`state` and `data`. The first line that differs between two reports shows the script and line to look at.
