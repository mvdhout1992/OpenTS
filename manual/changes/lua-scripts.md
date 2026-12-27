---
title: Run Lua scripts from a mod or a map
category: feature
release: 0.3.0
targets:
- type: format
  id: scripts-ini
  effect: added
- type: system
  id: lua-scripts
  effect: added
- type: system
  id: lua-events
  effect: added
- type: system
  id: lua-functions
  effect: added
- type: system
  id: lua-questions-and-buttons
  effect: added
credit:
- mvdhout1992
---

A mod can change a match with Lua scripts that it lists in `SCRIPTS.INI`, and a map can hold scripts of its own. A script reacts to events such as a destroyed unit or a taken crate, changes or refuses damage, production, captures and superweapons, and calls the engine to create units, give orders and start effects. It can also ask a player a question or give a player buttons on the screen.

Scripts run in campaigns, skirmishes and network games, and their data is part of saved games. Players with different scripts cannot start a network game together.
