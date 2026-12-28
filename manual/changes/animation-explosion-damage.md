---
title: Let an animation explode at its largest frame
category: feature
release: 0.3.0
targets:
- type: key
  id: ExplosionDamage
  effect: added
- type: key
  id: Warhead
  scope: animtype
  effect: changed
credit: [mvdhout1992, ZivDero, Rampastring]
---

An animation with `ExplosionDamage=` above `0` in its `art.ini` section now sets off one explosion of that damage each time it reaches its largest frame. The explosion uses the animation's own `Warhead=`, goes off at any height, and credits no one with its kills.

ZivDero and Rampastring are credited for the Vinifera feature the setting follows.
