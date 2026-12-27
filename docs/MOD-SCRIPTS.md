# Mod scripts

The manual explains how to write Lua scripts for a mod:

| Page | What it covers |
| --- | --- |
| [SCRIPTS.INI](../manual/content/formats/scripts-ini.md) | Installing scripts, scripts inside a map, and your own values in the rules |
| [Lua scripts](../manual/content/systems/lua-scripts.md) | How scripts run, keeping data, limits, finding a desync |
| [Lua events](../manual/content/systems/lua-events.md) | What scripts can react to, change or refuse, and areas |
| [Lua questions and buttons](../manual/content/systems/lua-questions-and-buttons.md) | Asking a player something |
| [Lua functions](../manual/content/systems/lua-functions.md) | Every function |

`mod-scripts` holds `addtomap.py`, which puts a script into a map file, example scripts, and the
`SCRIPTS.INI` that lists them:

| Script | What it shows |
| --- | --- |
| `bounty.lua` | Paying a house for kills |
| `shields.lua`, `unitshield.lua` | Changing damage, and values from the rules |
| `hill.lua` | A map objective |
| `choices.lua` | A question and a button |
| `economy.lua` | Prices, crates and superweapons |
| `outpost.lua` | An area, a button with a target and a refused capture |
| `apitest.lua`, `savetest.lua` | The tests below |

## Testing the functions

`apitest.lua` tries most of the engine functions in a real match. List it alone under `[Scripts]`,
start a skirmish against one computer player and wait until that player is defeated, after about
3,200 frames. The debug log then has a line such as `API TEST passengers: PASS` for every test. A
test that has neither `PASS` nor `FAIL` stopped with an error, which is in the log too.

The functions have not been checked in a network game. Use them in skirmish until they have been.

## Testing saved matches

`savetest.lua` checks that a match continues after a load. List it under `[Scripts]`, start a
skirmish, save after the message `Save test: ready, save now`, and load that save. After 60
frames it shows `Save test: PASS`, or `FAIL` with the values that changed. The debug log has the
same line.
