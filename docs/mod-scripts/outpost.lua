-- An outpost in the middle of the map. The house whose units hold it alone earns money and may
-- call an ion strike on any cell. Engineers can't capture buildings during the first minutes.

local AREA = "outpost"
local INCOME = 50
local STRIKE_WAIT = 2700
local PEACE = 4500

local function owner()
  local only
  for _, unit in ipairs(world.area_units(AREA)) do
    local house = unit:house()
    if only and only.id ~= house.id then return nil end
    only = house
  end
  return only
end

local function update()
  local holder = owner()
  local id = holder and holder.id
  if id == state.holder then return end
  if state.holder then game.house(state.holder):remove_button("strike") end
  state.holder = id
  if holder then
    holder:message("You hold the outpost")
    holder:add_button("strike", { text = "Ion strike", tip = "Then click the target on the map", target = "cell",
      enabled = game.frame() >= (state.ready or 0) })
  end
end

on("match_start", function()
  local x, y, count = 0, 0, 0
  for _, house in ipairs(game.houses()) do
    local base = house:base_cell()
    if base then x, y, count = x + base.x, y + base.y, count + 1 end
  end
  if count > 0 then
    world.add_area(AREA, { cell = { x = x // count, y = y // count }, radius = 5 })
    after(150, "income")
  end
end)

on("area_entered", update)
on("area_left", update)

timer("income", function()
  if state.holder then game.house(state.holder):add_credits(INCOME) end
  after(150, "income")
end)

on("button", function(e)
  if e.button == "strike" and game.frame() >= (state.ready or 0) then
    world.ion_cannon(e.cell)
    state.ready = game.frame() + STRIKE_WAIT
    e.house:set_button("strike", { enabled = false })
    after(STRIKE_WAIT, "ready")
  end
end)

timer("ready", function()
  if state.holder then game.house(state.holder):set_button("strike", { enabled = true }) end
end)

on("before_capture", function(e)
  if game.frame() < PEACE and e.object:kind() == "building" then
    e:cancel("Buildings can't be captured in the first five minutes")
  end
end)
