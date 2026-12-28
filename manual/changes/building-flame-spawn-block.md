---
title: Add a delay before a damaged structure can catch fire again
category: feature
release: 0.3.0
targets:
- type: key
  id: BuildingFlameSpawnBlockFrames
  effect: added
credit: [mvdhout1992, Rampastring]
---

Set `BuildingFlameSpawnBlockFrames=` in `[CombatDamage]` of `rules.ini` to the number of frames after a structure catches fire during which further damage sets no new flames on it. This keeps a structure that is repeatedly repaired and damaged from gathering more and more flames.

Rampastring is credited for the Vinifera feature this follows.
