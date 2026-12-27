-- Prices that follow the match: every tank a house already has makes the next one dearer,
-- a crate pays for the next production, and everyone hears about a superweapon.

on("before_build", function(e)
  local kind = rules.type(e.type).kind
  if kind == "vehicle" then
    e:percent(5 * math.min(e.house:count(e.type), 10))
  end
  if e.house.data.voucher then
    e:add(-e.house.data.voucher)
  end
end)

on("production_started", function(e)
  e.house.data.voucher = nil
end)

on("production_cancelled", function(e)
  e.house:message(e.type .. " cancelled, " .. e.price .. " was its price")
end)

on("crate_taken", function(e)
  e.house.data.voucher = 200
  e.house:message("Voucher: 200 off your next production")
  if e.object:is_valid() then
    e.object:flash(30)
  end
end)

on("superweapon_fired", function(e)
  for _, house in ipairs(game.houses()) do
    house:message(e.name .. " was used")
    if e.cell then
      house:radar_ping(e.cell)
    end
  end
end)
