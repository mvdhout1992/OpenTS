-- Gives a shield to every type with a Lua.Shield= line in its rules section, for example:
--
--   [MMCH]
--   Lua.Shield=200
--
-- The shield absorbs damage until it is used up. It does not recharge.

on("before_damage", function(e)
  local target = e.target
  local shield = target.data.shield or rules.type(target:type()):ini("Shield") or 0
  if shield > 0 then
    local absorbed = math.min(shield, e.amount)
    target.data.shield = shield - absorbed
    e:add(-absorbed)
  end
end)
