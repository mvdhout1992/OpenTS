-- Checks that a scripted match continues correctly after a save is loaded. List it under
-- [Scripts], start a skirmish, save after the "ready" message, and load that save. The result
-- is shown on screen and written to the debug log.

local STEP = 15

local function report(house, text)
  print("SAVE TEST " .. text)
  house:message("Save test: " .. text)
end

local function expect(name, ok)
  if not ok then state.failed = (state.failed or "") .. " " .. name end
end

on("match_start", function()
  state.list = { 1, -2, { name = "nested", flag = false } }
  after(150, "prepare")
end)

timer("prepare", function()
  for _, house in ipairs(game.houses()) do
    if house:is_human() then
      for _, unit in ipairs(world.objects_near(house:base_cell(), 40, { house = house })) do
        if state.unit == nil and unit:kind() == "vehicle" then
          unit:set_rank("elite")
          unit.data = { mark = "elite", list = { 1, 2 } }
          house.data.mark = -5
          state.unit = unit.id
          state.house = house.id
          state.spot = unit:cell()
        end
      end
    end
  end
  if state.unit == nil then
    print("SAVE TEST needs a vehicle near the base")
    return
  end
  state.due = game.frame() + STEP
  after(STEP, "beat", { count = 1 })
  report(game.house(state.house), "ready, save now")
end)

-- A timer that a save loses, repeats or shifts changes the count or the frame.
timer("beat", function(data)
  expect("timer frame", game.frame() == state.due)
  expect("timer data", data.count == (state.beats or 0) + 1)
  state.beats = data.count
  state.due = game.frame() + STEP
  after(STEP, "beat", { count = data.count + 1 })
end)

on("match_loaded", function()
  if state.unit == nil then return end
  state.failed = nil
  local list = state.list
  expect("list", #list == 3 and list[2] == -2 and list[3].name == "nested" and list[3].flag == false)
  expect("cell", world.cell(state.spot) ~= nil)
  local unit = game.object(state.unit)
  if unit:is_valid() then
    expect("rank", unit:rank() == "elite")
    expect("owner", unit:house().id == state.house)
    expect("unit data", unit.data.mark == "elite" and #unit.data.list == 2)
  end
  expect("house data", game.house(state.house).data.mark == -5)
  after(STEP * 4, "finish")
end)

timer("finish", function()
  local result = state.failed == nil and "PASS" or "FAIL:" .. state.failed
  report(game.house(state.house), result)
end)
