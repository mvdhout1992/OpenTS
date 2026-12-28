---
title: Add settings for the explosion edge and landed aircraft
category: feature
release: 0.3.0
targets:
- type: key
  id: ExplosionIncludesEdge
  effect: added
- type: key
  id: LandedAircraftHalfDistance
  effect: added
- type: system
  id: warheads
  effect: changed
credit: [mvdhout1992, ZivDero]
---

Two new `[CombatDamage]` settings in `rules.ini` change which distances an explosion uses. `ExplosionIncludesEdge=yes` lets an explosion damage an object exactly at the limit of its range. `LandedAircraftHalfDistance=no` measures the true distance to an aircraft on the ground, which otherwise counts at half its distance and takes more damage.

ZivDero is credited for the Vinifera behavior the settings follow.
