---
key: ExplosionIncludesEdge
summary: Whether an explosion damages an object exactly at the limit of its range.
see_also: [LandedAircraftHalfDistance, "system:warheads"]
when_omitted:
  kind: value
  value: "no"
---

An explosion's range is 384 leptons, a cell and a half. With `ExplosionIncludesEdge=yes`, an explosion can damage an object exactly 384 leptons away. With `no`, the object must be closer.

```ini title="rules.ini"
[CombatDamage]
ExplosionIncludesEdge=yes
```

The setting does not change [which objects an explosion collects](/systems/warheads/#what-a-blast-reaches) or how damage falls with distance. An object at the edge must still pass the [other damage tests](/systems/warheads/#which-candidates-are-damaged). For an aircraft that counts at [half its distance](/keys/landedaircrafthalfdistance/), the halved distance is compared with the range.
