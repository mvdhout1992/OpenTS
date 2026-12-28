---
title: Read overlay types with an index above 254 from maps
category: feature
release: 0.3.0
breaking: true
migration:
- In a map that sets `NewINIFormat` to 5 or higher but stores one byte for each cell in `[OverlayPack]`, set `NewINIFormat=4`.
targets:
- type: format
  id: scenario-terrain
  effect: changed
- type: key
  id: NewINIFormat
  effect: changed
credit: [mvdhout1992, ZivDero]
---

A map with `NewINIFormat=5` in `[Basic]` stores two bytes for each cell in `[OverlayPack]`, so it can place overlay types with an index up to 65534. Values above `4` used to be read like `4`.

A map whose overlay data names an overlay type that does not exist now fails to load with a message that its map data is damaged. With `NewINIFormat=5` or higher, so does one whose overlay data ends early.

ZivDero is credited for the Vinifera format this follows.
