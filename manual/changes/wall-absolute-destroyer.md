---
title: Add warheads that remove a wall in one hit
category: feature
release: 0.3.0
targets:
- type: key
  id: WallAbsoluteDestroyer
  effect: added
- type: system
  id: walls-and-gates
  effect: changed
- type: system
  id: warheads
  effect: changed
credit: [mvdhout1992, CCHyper]
---

An explosion from a warhead with `WallAbsoluteDestroyer=yes` removes the wall segment in its cell, whatever the wall's strength and damage stage. An explosion with zero damage leaves the wall alone.

CCHyper is credited for the Vinifera implementation this follows.
