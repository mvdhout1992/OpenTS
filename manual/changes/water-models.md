---
title: Give any voxel vehicle a water model
category: feature
release: 0.3.0
targets:
- type: key
  id: WaterAlt
  effect: added
- type: format
  id: vxl-hva
  effect: changed
credit: [mvdhout1992, ZivDero]
---

Set `WaterAlt=yes` on a voxel vehicle type in `rules.ini` to draw it with its `<Image ID>W` model on water, with or without a turret. `APC` has the setting on by default.

A vehicle whose voxel turret, barrel or water model is missing or broken is now drawn without that model. Before, such a file could remove the vehicle's body or crash the game.

ZivDero is credited for the Vinifera implementation this follows.
