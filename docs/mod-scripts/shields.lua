-- Units and buildings within five cells of their own GDI barracks take a quarter less damage.

local GENERATOR = "GAPILE"
local RANGE = 5

on("before_damage", function(e)
  local filter = { house = e.target:house(), type = GENERATOR }
  if #world.objects_near(e.target:cell(), RANGE, filter) > 0 then
    e:percent(-25)
  end
end)
