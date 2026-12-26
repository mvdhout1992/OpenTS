-- Destroying an enemy object pays the killer's house a tenth of its cost. The payout doubles
-- for 900 frames after the house captures its first building.

on("match_start", function()
  state.bonus = {}
end)

on("captured", function(e)
  local id = e.new_house.id
  if state.bonus[id] == nil then
    state.bonus[id] = true
    after(900, "bonus_over", { house = id })
  end
end)

timer("bonus_over", function(data)
  state.bonus[data.house] = false
end)

on("destroyed", function(e)
  if e.killer_house == nil or e.killer_house.id == e.house.id then return end
  local pay = e.cost // 10
  if state.bonus[e.killer_house.id] then pay = pay * 2 end
  e.killer_house:add_credits(pay)
end)
