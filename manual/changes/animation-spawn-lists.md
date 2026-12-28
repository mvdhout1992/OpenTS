---
title: Let animations create other animations as they play
category: feature
release: 0.3.0
targets:
- type: key
  id: StartAnims
  effect: added
- type: key
  id: StartAnimsCount
  effect: added
- type: key
  id: StartAnimsMinimum
  effect: added
- type: key
  id: StartAnimsMaximum
  effect: added
- type: key
  id: StartAnimsDelay
  effect: added
- type: key
  id: MiddleAnims
  effect: added
- type: key
  id: MiddleAnimsCount
  effect: added
- type: key
  id: MiddleAnimsMinimum
  effect: added
- type: key
  id: MiddleAnimsMaximum
  effect: added
- type: key
  id: MiddleAnimsDelay
  effect: added
- type: key
  id: EndAnims
  effect: added
- type: key
  id: EndAnimsCount
  effect: added
- type: key
  id: EndAnimsMinimum
  effect: added
- type: key
  id: EndAnimsMaximum
  effect: added
- type: key
  id: EndAnimsDelay
  effect: added
- type: system
  id: animation-spawns
  effect: added
credit: [mvdhout1992, CCHyper]
---

An animation type in `art.ini` can now create other animations when it starts, when it reaches its largest frame, and when its last pass ends, with `StartAnims=`, `MiddleAnims=` and `EndAnims=`. For each listed type, matching lists set a fixed or random number of animations and a delay before they appear.

CCHyper is credited for the Vinifera feature the keys follow.
