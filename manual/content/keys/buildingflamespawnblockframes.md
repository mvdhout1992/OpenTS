---
key: BuildingFlameSpawnBlockFrames
summary: The frames after a structure catches fire before damage can set new flames on it.
see_also: [SmallFire, OnFire, Sparky, ConditionRed]
when_omitted:
  kind: value
  value: "0"
---

```ini title="rules.ini"
[CombatDamage]
BuildingFlameSpawnBlockFrames=150 ; 10 seconds at 15 frames a second
```

A structure can catch fire each time a hit [knocks it down a damage level](/keys/sparky/). If it is repaired and hit again, it can gather more flames each time, and flames whose animation has [`Damage`](/keys/damage/#scope-animtype) hurt it further. With a value above zero, a structure that has just caught fire gets no new flames from damage for that many frames. The first hit after that to knock it down a damage level can set it on fire again.

The count starts only when a hit creates at least one flame, and a hit during the count does not extend it. Each structure has its own count.

A value of zero or less turns the limit off. The limit does not affect flames already burning, smoke, or the fires and explosions of a destroyed structure.
