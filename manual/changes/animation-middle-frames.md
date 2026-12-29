---
title: Choose the frames on which an animation scorches, craters and burns
category: feature
release: 0.3.0
targets:
- type: key
  id: MiddleFrame
  effect: added
- type: system
  id: destruction-and-debris
  effect: changed
credit: [mvdhout1992, ZivDero]
---

`MiddleFrame=` in an animation's `art.ini` section lists the frames on which the animation leaves scorch marks and craters and starts fires, in place of its largest frame. `-1` stands for the halfway frame of the shape, and `MiddleFrame=none` turns these effects off.

ZivDero is credited for the Vinifera behavior the setting follows.
