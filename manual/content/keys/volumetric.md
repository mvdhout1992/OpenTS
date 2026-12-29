---
key: Volumetric
summary: Whether a blast at or below ground level can damage objects in the air.
see_also: [JumpJet, Jellyfish, "system:warheads"]
when_omitted:
  kind: value
  value: "no"
---

With `Volumetric=yes`, a blast from this warhead can damage nearby aircraft, [`JumpJet=yes`](/keys/jumpjet/) infantry and [`Jellyfish=yes`](/keys/jellyfish/) vehicles in the air even when it goes off at or below ground level. With `no`, only a blast above the ground can.

```ini title="rules.ini"
[MyShellWH] ; example WarheadType
Volumetric=yes
```

The object must be less than one cell (256 leptons) from the blast, with height counted in the distance. A blast on the ground therefore reaches an aircraft that is taking off, landing or flying low, but not one that cruises 256 leptons or more above it. [`FlightLevel`](/keys/flightlevel/#scope-global-rules) and [`CruiseHeight`](/keys/cruiseheight/) set the cruising heights of aircraft and jumpjets.

The blast can also damage the aircraft, jumpjet or jellyfish that fired the shot, if it is that close.

The setting does not change a blast above the ground, or how much damage an object takes at a given distance. [The airborne sweep](/systems/warheads/#the-airborne-sweep) covers how a blast finds these objects.
