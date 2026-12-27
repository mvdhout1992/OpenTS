-- Tries the engine functions in a real match and writes one line per test to the debug log.
-- List it alone under [Scripts] and start a skirmish against one computer player, with a
-- construction vehicle or a base. It changes the match, so use it only for testing.
--
-- The log has "API TEST name: PASS" or "FAIL" for every test. A test without either line
-- stopped with an error, which the log shows with its line number.

game.require_version(1)

local tests = {}

local function test(name, run)
  tests[#tests + 1] = { name = name, run = run }
end

local function me() return game.house(state.me) end
local function foe() return game.house(state.foe) end

-- Returns a free cell some way from the base, on the side where the map has room.
local function away(distance)
  local x, y = state.base.x, state.base.y
  local spot = world.cell(x + distance, y) or world.cell(x - distance, y) or world.cell(x, y + distance) or world.cell(x, y - distance)
  return spot and world.free_cell(spot)
end

local function spawn(type, house, near)
  local cell = near and world.free_cell(near)
  return cell and world.spawn(type, { house = house, cell = cell })
end

-- Each check returns true, or the part that went wrong.
local function all(checks)
  for _, name in ipairs(checks.order) do
    if not checks[name] then return name end
  end
  return true
end

test("unit reads", function()
  local unit = spawn("E1", me(), state.base)
  unit:set_armor(150)
  unit:set_firepower(75)
  unit:set_speed(120)
  unit:set_group(3)
  state.soldier = unit.id
  return all { order = { "armor", "firepower", "speed", "group", "facing", "mission", "team" },
    armor = unit:armor() == 150, firepower = unit:firepower() == 75, speed = unit:speed() == 120,
    group = unit:group() == 3, facing = unit:facing() >= 0 and unit:facing() <= 7,
    mission = type(unit:mission()) == "string", team = unit:in_team() == false }
end)

test("orders", function()
  local unit = game.object(state.soldier)
  local goal = away(6)
  unit:order("move", goal)
  local moving = unit:destination() ~= nil
  local stopped = unit:stop()
  return all { order = { "moving", "stopped", "cleared", "reach" }, moving = moving, stopped = stopped,
    cleared = unit:destination() == nil, reach = unit:can_reach(goal) }
end)

test("teleport", function()
  local unit = game.object(state.soldier)
  local goal = away(8)
  local moved = unit:teleport(goal)
  local cell = unit:cell()
  return all { order = { "moved", "there" }, moved = moved, there = cell.x == goal.x and cell.y == goal.y }
end)

test("change owner", function()
  local unit = spawn("E1", foe(), state.base)
  unit.data.mark = 7
  local taken = unit:set_owner(me())
  local result = all { order = { "taken", "house", "data" }, taken = taken, house = unit:house() == me(), data = unit.data.mark == 7 }
  unit:destroy()
  return result
end)

test("passengers", function()
  local transport = spawn("APC", me(), state.base)
  if not transport then return "no APC could be placed" end
  local unit = game.object(state.soldier)
  local loaded = transport:load(unit)
  local list = transport:passengers()
  state.transport = transport.id
  return all { order = { "loaded", "listed", "unloading" }, loaded = loaded, listed = #list == 1 and list[1] == unit,
    unloading = transport:unload() }
end)

test("passengers got out", function()
  return all { order = { "empty", "alive" }, empty = #game.object(state.transport):passengers() == 0,
    alive = game.object(state.soldier):is_valid() }
end)

test("stun", function()
  return game.object(state.transport):stun(30)
end)

test("deploy", function()
  local mcv = spawn("MCV", me(), away(10))
  if not mcv then return "no MCV could be placed" end
  mcv.data.mark = 9
  state.mcv = mcv.id
  return mcv:deploy()
end)

test("deployed with its data", function()
  if game.object(state.mcv):is_valid() then return "the MCV did not deploy; there may be no room" end
  for _, object in ipairs(world.objects_near(state.base, 60, { house = me() })) do
    if object:kind() == "building" and object.data.mark == 9 then
      state.yard = object.id
      return true
    end
  end
  return "no building has the MCV's data"
end)

test("building", function()
  local yard = state.yard and game.object(state.yard)
  if not yard or not yard:is_valid() then return "no construction yard" end
  yard:set_rally_point(state.base)
  local point = yard:rally_point()
  return all { order = { "rally", "power", "upgrades", "gate" }, rally = point and point.x == state.base.x,
    power = yard:power_output() >= 0 and yard:power_drain() >= 0, upgrades = #yard:upgrades() == 0,
    gate = yard:open_gate() == false }
end)

test("house", function()
  local house = me()
  local cost = house:cost()
  house:set_cost(50)
  local half = house:cost()
  house:set_cost(cost)
  return all { order = { "cost", "restored", "kills", "country", "side" }, cost = half == 50, restored = house:cost() == cost,
    kills = house:kills() >= 0 and house:losses() >= 0, country = house:country().name ~= nil,
    side = house:country().side ~= nil }
end)

test("shroud", function()
  local house = me()
  house:reveal_map()
  local revealed = not world.cell(state.base):is_shrouded(house)
  return all { order = { "revealed", "shrouded" }, revealed = revealed, shrouded = house:shroud_map() }
end)

test("cells", function()
  local cell = world.cell(state.base)
  return all { order = { "height", "bridge", "wall", "connected" }, height = cell:height() >= 0,
    bridge = type(cell:has_bridge()) == "boolean", wall = cell:destroy_wall() == false,
    connected = world.is_connected(cell, cell) }
end)

test("game data", function()
  local mcv, plant = rules.type("MCV"), rules.type("GAPOWR")
  return all { order = { "speed", "deploys", "kind", "armor", "size", "power", "not a building" }, speed = mcv.speed > 0,
    deploys = mcv.deploys_into ~= nil and mcv.deploys_into.kind == "building", kind = mcv.kind == "vehicle",
    armor = mcv.armor ~= nil, size = plant.width > 0 and plant.height > 0, power = plant.power > 0,
    ["not a building"] = mcv.power == nil }
end)

test("variables and timer", function()
  game.set_global(3, true)
  local set = game.get_global(3)
  game.set_global(3, false)
  game.start_mission_timer(300)
  local left = game.mission_timer()
  game.stop_mission_timer()
  return all { order = { "set", "cleared", "timer", "stopped" }, set = set, cleared = not game.get_global(3),
    timer = left ~= nil and left > 290, stopped = game.mission_timer() == nil }
end)

test("trigger actions", function()
  me():run_action(106, { house = foe(), p3 = 100 })
  me():run_action(21, { value = 1 })
  return game.trigger("a trigger that is not there") == nil
end)

test("effects", function()
  local house = me()
  world.animation("TWLT070", state.base)
  world.emp(away(14), 2, 45)
  house:radar_ping(state.base)
  house:play_sound("CLICKY1")
  house:speak("a voice that is not there")
  local before = world.light()
  world.set_light(80)
  local dark = world.light() == 80
  world.set_light(before)
  return dark
end)

on("answer", function(e)
  state.answer = e.answer
  state.by = e.by
end)

test("question and button", function()
  state.answer = nil
  local asked = foe():ask("pick", { text = "Pick one", answers = { { id = "a", text = "A" }, { id = "b", text = "B" } } })
  local added = me():add_button("test", { text = "API test button", tip = "It does nothing" })
  local changed = me():set_button("test", { text = "Disabled", enabled = false })
  return all { order = { "asked", "added", "changed" }, asked = asked, added = added, changed = changed }
end)

test("computer answer", function()
  return all { order = { "answer", "by", "removed" }, answer = state.answer == "a" or state.answer == "b",
    by = state.by == "computer", removed = me():remove_button("test") }
end)

-- What the events and the hook of the next tests report.
-- The computer player builds too, so they look only at the player's own house.
local function mine(e) return e.house.id == state.me end

on("before_build", function(e)
  if not mine(e) then return end
  if state.refuse then e:cancel("API test: refused") else e:percent(-50) end
end)

on("production_started", function(e)
  if mine(e) then state.started, state.paid = e.type, e.price end
end)

on("production_cancelled", function(e)
  if mine(e) then state.given_up = e.type end
end)

on("superweapon_fired", function(e)
  if mine(e) then state.fired = e.name end
end)

-- The next three tests need a GDI construction yard, because only a house that may build the type
-- gets this far.
test("refused production", function()
  state.refuse = true
  local refused = me():produce("GAPOWR")
  state.refuse = nil
  state.started = nil
  local allowed = me():produce("GAPOWR")
  return all { order = { "a GDI construction yard", "refused", "allowed" }, ["a GDI construction yard"] = allowed ~= "illegal",
    refused = refused == "illegal", allowed = allowed == "ok" }
end)

test("half price", function()
  local factory = me():factory("GAPOWR")
  return all { order = { "started", "paid", "cancel" }, started = state.started == "GAPOWR",
    paid = state.paid > 0 and state.paid < rules.type("GAPOWR").cost, cancel = factory ~= nil and factory:cancel() }
end)

test("production cancelled", function()
  return state.given_up == "GAPOWR"
end)

test("superweapon and flash", function()
  local weapon = me():superweapon("IonCannonSpecial")
  weapon:grant(true)
  weapon:charge()
  return all { order = { "flash", "fire" },
    flash = spawn("E1", me(), state.base):flash(30), fire = weapon:fire(away(14)) }
end)

test("superweapon event", function()
  return state.fired == "IonCannonSpecial"
end)

for _, name in ipairs { "area_entered", "area_left", "promoted", "entered_transport", "left_transport",
  "alliance_made", "alliance_broken" } do
  on(name, function(e) state["saw_" .. name] = state["saw_" .. name] or mine(e) end)
end

on("before_superweapon", function(e)
  if state.no_weapons and mine(e) then e:cancel("API test: refused") end
end)

test("cause events", function()
  local spot = away(5)
  world.add_area("api test", { cell = spot, radius = 2 })
  local unit = spawn("E1", me(), spot)
  local carrier = spawn("APC", me(), spot)
  unit:set_rank("veteran")
  state.allied = not me():is_ally(foe()) and me():make_ally(foe())
  state.no_weapons = true
  local weapon = me():superweapon("IonCannonSpecial")
  weapon:grant(true)
  weapon:charge()
  local fired = weapon:fire(away(14))
  state.no_weapons = nil
  state.walker, state.carrier = unit.id, carrier.id
  return all { order = { "refused weapon", "still ready" }, ["refused weapon"] = fired == false, ["still ready"] = weapon:is_ready() }
end)

test("see events", function()
  local inside = #world.area_units("api test")
  local loaded = game.object(state.carrier):load(game.object(state.walker))
  me():make_enemy(foe())
  return all { order = { "area_entered", "inside", "promoted", "alliance_made", "loaded" }, area_entered = state.saw_area_entered,
    inside = inside == 2, promoted = state.saw_promoted, alliance_made = state.saw_alliance_made or not state.allied, loaded = loaded }
end)

test("see more events", function()
  game.object(state.carrier):unload()
  return all { order = { "area_left", "entered_transport", "alliance_broken", "removed" }, area_left = state.saw_area_left,
    entered_transport = state.saw_entered_transport, alliance_broken = state.saw_alliance_broken or not state.allied, removed = world.remove_area("api test") }
end)

test("passenger left", function()
  return state.saw_left_transport == true
end)

test("soldier details", function()
  local unit = spawn("E1", me(), away(4))
  unit:set_fear(120)
  return all { order = { "fear", "ground", "distance", "still", "turn", "empty", "no crash" }, fear = unit:fear() == 120,
    ground = not unit:in_air() and unit:altitude() == 0, distance = unit:distance(unit) == 0 and unit:distance(state.base) >= 1,
    still = not unit:is_moving(), turn = type(unit:turn((unit:facing() + 4) % 8)) == "boolean", empty = unit:tiberium_value() == 0,
    ["no crash"] = unit:crash() == false }
end)

test("projectile and lights", function()
  local spot = away(10)
  world.laser(state.base, spot, 0x00FF00, 30)
  world.flash(spot)
  local light = world.add_light(spot, { radius = 4, red = 50 })
  local again = world.light_source(light.id)
  return all { order = { "fired", "light", "removed" }, fired = world.fire("120mm", state.base, spot),
    light = again ~= nil and again:is_valid(), removed = light:remove() and not light:is_valid() }
end)

test("drop pod", function()
  local unit = world.drop_pod("E1", { house = me(), cell = away(5) })
  return unit ~= nil and unit:type() == "E1"
end)

test("crate and wall", function()
  local crate, wall = away(12), away(7)
  return all { order = { "crate", "crate there", "wall", "wall there" }, crate = world.place_crate(crate), ["crate there"] = crate:overlay() ~= nil,
    wall = wall:place_wall("GAWALL", me()), ["wall there"] = wall:has_wall() }
end)

test("houses and rules", function()
  local plan, general, storm = foe():base_plan(), rules.general, rules.superweapon("IonCannonSpecial")
  me():show_message("API test: a red message", { frames = 60, color = foe() })
  me():center_view(state.base)
  return all { order = { "mode", "name", "plan", "general", "superweapon", "engineer", "weapon", "ai" }, mode = game.mode() == "skirmish",
    name = me():player_name() ~= "", plan = type(plan) == "table", general = general.refund > 0 and general.ion_cannon_damage > 0,
    superweapon = storm.kind == "ion_cannon" and storm.recharge_time > 0, engineer = rules.type("ENGINEER").is_engineer == true,
    weapon = rules.type("MMCH"):weapon(1).burst >= 1, ai = #rules.ai_triggers() > 0 }
end)

test("experience and totals", function()
  local unit = game.object(state.soldier) or spawn("E1", me(), away(4))
  unit:set_experience(150)
  unit:loop_sound("CLICKY1")
  unit:loop_sound()
  return all { order = { "experience", "rank", "contact", "totals", "can build", "threat" }, experience = unit:experience() == 150,
    rank = unit:rank() == "veteran", contact = unit:contact() == nil, totals = me():total_built("GAPOWR") >= 0 and me():total_captured("GAPOWR") >= 0,
    ["can build"] = type(me():can_build("GAPOWR")) == "boolean", threat = me():threat(state.base) >= 0 }
end)

test("base plan", function()
  local before = #foe():base_plan()
  local added = foe():add_to_plan("GAPOWR", nil, 1)
  local first = foe():base_plan()[1]
  local removed = foe():remove_from_plan(1)
  return all { order = { "added", "first", "removed", "same" }, added = added, first = first.type == "GAPOWR",
    removed = removed, same = #foe():base_plan() == before }
end)

test("world details", function()
  local spot, settings = away(11), game.settings()
  local trees = world.terrain_near(state.base, 64)
  world.wave(state.base, spot)
  world.smudge("CRATER01", spot)
  me():caption("API test")
  me():caption()
  me():follow()
  return all { order = { "theater", "settings", "speed", "campaign", "tile", "trees", "veins", "crates", "tiberium", "category" },
    theater = type(world.theater()) == "string", settings = type(settings.fog_of_war) == "boolean", speed = game.speed() >= 0,
    campaign = game.campaign() == nil, tile = spot:tile() ~= nil, trees = #trees == 0 or world.terrain(trees[1].id) ~= nil,
    veins = type(world.veinholes()) == "table", crates = rules.crates().Money ~= nil, tiberium = rules.tiberium("Riparius").value > 0,
    category = rules.type("GAPOWR").category ~= nil and #rules.production_categories() > 0 }
end)

test("defeat", function()
  return foe():defeat()
end)

for index, entry in ipairs(tests) do
  timer("test " .. index, function()
    if tests[index + 1] then after(90, "test " .. index + 1) end
    local result = entry.run()
    print("API TEST " .. entry.name .. ": " .. (result == true and "PASS" or "FAIL " .. tostring(result)))
    if index == #tests then print("API TEST finished") end
  end)
end

on("match_start", function() after(150, "setup") end)

timer("setup", function()
  for _, house in ipairs(game.houses()) do
    if house:is_human() then state.me = state.me or house.id else state.foe = state.foe or house.id end
  end
  local base = state.me and state.foe and me():base_cell()
  if not base then
    print("API TEST needs a player, a computer opponent and a base")
    return
  end
  state.base = base
  me():message("API test started; see the debug log")
  after(1, "test 1")
end)
