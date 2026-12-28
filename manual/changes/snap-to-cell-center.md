---
title: Measure explosion damage from the center of the cell
category: feature
release: 0.3.0
targets:
- type: key
  id: SnapToCellCenter
  effect: added
- type: system
  id: warheads
  effect: changed
credit: [mvdhout1992, ZivDero]
---

Set `SnapToCellCenter=yes` in a warhead's section in `rules.ini` to measure its explosion damage from the center of the cell it hits. Hits at different points of one cell then deal the same damage. The explosion animation stays at the point of impact.

ZivDero is credited for the Vinifera setting this follows.
