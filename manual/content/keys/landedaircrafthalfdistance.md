---
key: LandedAircraftHalfDistance
summary: Whether an aircraft on the ground counts at half its distance from an explosion.
see_also: [ExplosionIncludesEdge, "system:warheads"]
when_omitted:
  kind: value
  value: "yes"
---

With `LandedAircraftHalfDistance=no`, an explosion uses the true distance to an aircraft that is not in the air, as it does for a vehicle. The aircraft then usually takes less damage from an explosion beside it. With `yes`, the aircraft counts at half its distance.

```ini title="rules.ini"
[CombatDamage]
LandedAircraftHalfDistance=no
```

An aircraft in the air counts at half its distance with either value. An aircraft is in the air when it is at least one terrain level (104 leptons) above the ground, or above the bridge deck it stands on. One that is taking off or landing below that height counts as landed, and so does an aircraft with a hover locomotor at any height.

The setting applies only to aircraft, so jumpjet infantry always count at their true distance. It does not change [which objects an explosion collects](/systems/warheads/#what-a-blast-reaches).
