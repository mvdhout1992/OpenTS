---
title: Explode anti-air projectiles near every target in the air
category: feature
release: 0.3.0
targets:
- type: key
  id: AA
  effect: changed
- type: system
  id: projectile-flight
  effect: changed
credit: [mvdhout1992, ZivDero]
---

An [`AA=yes`](/keys/aa/) projectile now also explodes within half a cell of any other target in the air, such as a flying vehicle or infantry falling by parachute. Before, only aircraft and jumpjet infantry set it off early. Infantry falling by parachute usually take less damage as a result. Which flying objects a blast can damage is unchanged.

ZivDero is credited for the Vinifera behavior the change follows.
