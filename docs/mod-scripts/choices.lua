-- Asks every player for a starting bonus and gives them a button that calls a squad.
-- A computer player picks its bonus at random and has no use for the button.

local PRICE = 1500
local WAIT = 1800

on("match_start", function()
  for _, house in ipairs(game.houses()) do
    house:ask("bonus", {
      text = "Choose your starting bonus",
      answers = {
        { id = "money", text = "5000 credits" },
        { id = "tanks", text = "Two Titans" },
        { id = "cheap", text = "Everything 10% cheaper" },
      },
      default = "money",
      frames = 900,
    })
    if house:is_human() then
      house:add_button("squad", { text = "Call squad", tip = "Three infantry at your base for " .. PRICE .. " credits" })
    end
  end
end)

local function place(house, type, count)
  local base = house:base_cell()
  local placed = 0
  for _ = 1, count do
    local cell = base and world.free_cell(base)
    if cell and world.spawn(type, { house = house, cell = cell }) then
      placed = placed + 1
    end
  end
  return placed
end

on("answer", function(e)
  if e.answer == "money" then
    e.house:add_credits(5000)
  elseif e.answer == "tanks" then
    place(e.house, "MMCH", 2)
  else
    e.house:set_cost(e.house:cost() * 90 // 100)
  end
end)

on("button", function(e)
  if e.house:credits() < PRICE then
    e.house:message("The squad costs " .. PRICE .. " credits")
  elseif place(e.house, "E1", 3) > 0 then
    e.house:add_credits(-PRICE)
    e.house:set_button("squad", { enabled = false })
    after(WAIT, "ready", e.house.id)
  end
end)

timer("ready", function(id)
  game.house(id):set_button("squad", { enabled = true })
end)
