---
title: Lua events
summary: "What a mod's scripts can react to, and what they can refuse or change before it happens."
category: maps-scenarios
keys: []
related:
  - type: system
    id: lua-scripts
  - type: system
    id: lua-functions
  - type: system
    id: trigger-springing
  - type: system
    id: production
  - type: system
    id: capture
  - type: system
    id: crates
---

A [Lua script](/systems/lua-scripts/) calls `on(event, handler)` while it loads, and the game then runs the handler each time that event happens. The handler gets one value with the fields below.

## Events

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

`source` and `killer_house` are `nil` when nothing in particular caused the event. Selling or capturing an object is not a `destroyed` event. An object that was in the map file when the match started has no `created` event.

In a `trigger` event, `name` is the trigger's name in the map editor and `code` is its ID in the map file. `object` and `cell` say what set the trigger off and where, and are `nil` when nothing in particular did. To let a map call a script, give a trigger any action and check its name:

```lua
on("trigger", function(e)
  if e.name == "Ambush" then
    e.house:run_action(106, { house = e.house, p3 = 500 })  -- give 500 credits
  end
end)
```

`production_cancelled` can follow `production_finished`, because a player can give up a building that is ready to place. Removing a unit that still waits in the queue has no event.

In a `superweapon_fired` event, `name` is the superweapon's INI name, and `cell` is `nil` for a superweapon without a target, such as the firestorm defense. `world.ion_cannon` and the other `world` effects are not superweapons and have no event.

In a `crate_taken` event, `content` is the crate's name in the `[Powerups]` section, such as `"Money"` or `"Veteran"`. A `"Unit"` crate pays money when its unit cannot appear. The object can be dead when the handler runs, because some crates explode.

`rank` is `"veteran"` or `"elite"`. A unit that arrives with a rank, such as a reinforcement, has no `promoted` event. A carryall counts as a transport for the vehicle it lifts. A passenger that dies inside its transport has no `left_transport` event. `price` in a `sold` event is the money that the house got back; selling a wall or a building's upgrade has no event.

When one house allies with another, only that side has made the alliance, so `alliance_made` comes once for each side. `alliance_broken` comes once and ends it for both.

Every event except those that start with `before_` is handled after the frame's game logic. An event that a script causes is handled in the next frame.

`on(event, handler, { priority = 1 })` returns a subscription with `:off()` and `:resume()`. Handlers with a higher priority run first. Equal priorities run in the order of `SCRIPTS.INI`, then the scripts inside the map, and within a script in the order they were registered.

## Changing damage

A `before_damage` handler can call `e:add(n)`, `e:percent(n)` and `e:cancel()`. The game adds up the changes of every handler and applies them once:

    damage = (amount + all add) * (100 + all percent) / 100, rounded down

The result does not depend on which script ran first. Two handlers that each call `e:percent(-50)` therefore cancel all damage. `amount` is the damage after armor. Damage that the game forces, such as `:destroy()`, does not reach these handlers, and a handler cannot change the game in any other way.

## Changing production

A `before_build` handler can use the same three calls. `e:add(n)` and `e:percent(n)` change the price of this one object with the same formula, and `e:cancel(reason)` refuses the production. The reason is optional, at most 200 bytes long, and shown to that house's player only.

```lua
on("before_build", function(e)
  if e.type == "GAPLUG" and e.house:credits() < 5000 then
    e:cancel("An upgrade center needs 5000 credits in the bank")
  elseif e.type == "MMCH" then
    e:percent(-25)
  end
end)
```

- A unit that goes into the queue asks twice: when the player orders it and when the factory starts on it. The second answer sets the price. When the second answer is a refusal, the unit leaves the queue and the next one gets its turn.
- Resuming a paused production does not ask again.
- Giving up a production returns what was paid for it. Selling a finished object still pays by the normal price, so a large discount lets a player earn money by selling.
- The sidebar shows the normal price, and a refused object keeps its picture there.
- A computer house asks too. When its next base building is refused, it keeps trying that building and does not go on to the next one, so do not refuse buildings to a computer house for long.

`economy.lua` is a complete example with these prices, crates and superweapons.

## Refusing captures, superweapons and crates

A handler of `before_capture`, `before_superweapon` or `before_crate` can call `e:cancel(reason)`. The house's own player sees the reason.

- A refused capture leaves the infantry unharmed beside the target, without orders. `by` is that soldier and `house` is its house. A hijacker that stands in the way of the vehicle it hunts is run over instead. Captures by map triggers and `:set_owner()` do not ask.
- A refused superweapon stays ready. Switching the firestorm defense off does not ask.
- A refused crate stays on the map, and the unit walks over it.

A `before_crate` handler can also call `e:choose(content)` with a name from the `[Powerups]` section, such as `"Money"` or `"Veteran"`. The crate then holds that instead of a random content. The first choice counts when several handlers choose. A name that does not exist is written to the debug log, and the content stays random.

```lua
on("before_superweapon", function(e)
  if game.frame() < 9000 then
    e:cancel("Superweapons are not allowed yet")
  end
end)
```

## Areas

| Function | Result |
| --- | --- |
| `world.add_area(name, { cell = c, radius = r })` | A circle of cells; without `radius`, one cell |
| `world.add_area(name, { from = a, to = b })` | A rectangle between two cells |
| `world.area_units(name)` | The units inside, ordered by ID, or `nil` without such an area |
| `world.remove_area(name)` | `true` when there was such an area; no `area_left` events follow |

`add_area` returns `false` when the script already has 64 areas. Adding an area with a name that exists moves it, and only units for which that makes a difference have events.

The game checks areas every 4 frames, so a fast unit can cross the corner of an area without an event. Vehicles, infantry and landed aircraft count. Passengers, aircraft in flight and buildings do not. A unit that dies, boards a transport or takes off leaves the area, so `e.object` can be dead in `area_left`. When a unit in the area changes owner, it leaves for the old house and enters for the new one, and `house` says which.

`outpost.lua` is a complete example with an area, a button with a target and a refused capture.
