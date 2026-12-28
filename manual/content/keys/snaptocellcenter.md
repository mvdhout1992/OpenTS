---
key: SnapToCellCenter
summary: Whether an explosion measures damage from the center of the cell it hits.
see_also: [Spread, "system:warheads"]
when_omitted:
  kind: value
  value: "no"
---

With `SnapToCellCenter=yes`, an explosion with this warhead measures the distance to each object from the center of the cell it hits. Explosions at the same height above the ground then deal the same damage wherever in the cell they go off. With `no`, distances are measured from the point of impact.

```ini title="rules.ini"
[MyShellWH] ; example WarheadType
SnapToCellCenter=yes
```

Only the position along the ground moves. An explosion keeps its height above the ground, so an airburst stays an airburst and a hit on a bridge deck stays on the deck. The explosion animation and the [other effects of the blast](/systems/warheads/#what-one-blast-does-besides-damage) stay at the point of impact. A barrel that the blast sets off explodes with [`C4Warhead`](/keys/c4warhead/), so that second explosion follows the setting on that warhead.

:::caution[Infantry stand away from the center]
Vehicles stop at the center of a cell, but infantry can stand about 90 leptons from it. A direct hit on such an infantryman then counts as a hit 90 leptons away, and deals less damage unless the warhead's [`Spread`](/keys/spread/#scope-warheadtype) is `16` or more. Do not set the key on a warhead that [heals](/systems/warheads/#healing) infantry: a healing shot reaches only 8 leptons, so it would miss them.
:::
