---
title: Bring other INI files into an INI file
category: feature
release: 0.3.0
targets:
- type: format
  id: ini-syntax
  effect: changed
- type: format
  id: keyboard-ini
  effect: changed
credit:
- mvdhout1992
- ZivDero
---

An INI file, including a map, the settings file and `KEYBOARD.INI`, can now name other INI files. Files listed under `[$Inherit]` supply values the file itself can override, and files listed under `[$Include]` override it.

Settings and hotkeys saved from the game go into the player's own file, which keeps those two sections and gains only the values that changed.

ZivDero is credited for the Vinifera feature this follows.
