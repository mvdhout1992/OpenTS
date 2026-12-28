---
title: Set how often an animation deals damage
category: feature
release: 0.3.0
targets:
- type: key
  id: DamageRate
  effect: added
credit: [mvdhout1992]
---

`DamageRate=` in an animation's `art.ini` section sets how often the animation adds its `Damage=`, separately from its playback speed. A higher rate adds the damage more often, and `0` turns it off.

The key follows Vinifera.
