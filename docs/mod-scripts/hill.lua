-- Hold the hill alone for 2,700 frames to win. The hill is map waypoint 10.
local HILL = 10
local RADIUS = 6
local GOAL = 2700
local STEP = 15

local function holder()
  local found
  for _, house in ipairs(game.houses()) do
    if #world.objects_near(world.waypoint(HILL), RADIUS, { house = house }) > 0 then
      if found then return nil end
      found = house
    end
  end
  return found
end

on("match_start", function()
  state.held = {}
  after(STEP, "check")
end)

timer("check", function()
  local house = holder()
  if house then
    local held = (state.held[house.id] or 0) + STEP
    state.held[house.id] = held
    if held >= GOAL then
      house:win()
      return
    end
    if held % 450 == 0 then
      house:message("Hill held: " .. held * 100 // GOAL .. "%")
    end
  end
  after(STEP, "check")
end)
