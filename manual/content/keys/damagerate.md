---
key: DamageRate
summary: How often an animation adds its Damage, separately from its playback speed.
see_also: ["Damage", "Rate", "Next"]
when_omitted:
  kind: context-dependent
  note: The animation adds its Damage each time it advances a frame, so its playback speed sets the pace.
---

`DamageRate` sets how many times per minute of game time an animation adds its [`Damage`](/keys/damage/#scope-animtype), whatever its playback speed. The game converts it to a wait of `900` divided by the rate, rounded down to whole game frames. `DamageRate=900` adds the damage every game frame, and `DamageRate=60` every 15 game frames.

```ini title="art.ini"
[MYFIRE]      ; example animation
Rate=450      ; a new animation frame every second game frame
Damage=1
DamageRate=60 ; the Damage is added every 15 game frames
```

`DamageRate=0` turns this damage off. So does any other rate below `0` or above `900`, except `-1`, which counts as no setting at all.

An animation that changes into another type through [`Next`](/keys/next/) starts a full wait with the new type's `DamageRate`.

[`RandomRate`](/keys/randomrate/) and [`Normalized`](/keys/normalized/#scope-animtype) change only the playback speed, not this wait. The key does not affect the damage a [`Bouncer=yes`](/keys/bouncer/) or [`IsMeteor=yes`](/keys/ismeteor/#scope-animtype) animation deals when it lands.
