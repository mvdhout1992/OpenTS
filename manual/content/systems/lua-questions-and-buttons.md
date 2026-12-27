---
title: Lua questions and buttons
summary: "How a mod's scripts ask a player a question, give a player buttons, and let a player pick a target on the map."
category: maps-scenarios
keys: []
related:
  - type: system
    id: lua-scripts
  - type: system
    id: lua-events
  - type: system
    id: ui-files
  - type: command
    id: ScriptButton_1
  - type: command
    id: ScriptButton_2
  - type: command
    id: ScriptButton_3
  - type: command
    id: ScriptButton_4
  - type: command
    id: ScriptButton_5
  - type: command
    id: ScriptButton_6
  - type: command
    id: ScriptButton_7
  - type: command
    id: ScriptButton_8
---

A script can ask a player a question and give a player buttons. Both appear in a small panel at the left edge of the map, on that player's screen only. The match keeps running, in a skirmish as in a network game.

```lua
on("match_start", function()
  for _, house in ipairs(game.houses()) do
    house:ask("bonus", {
      text = "Choose your starting bonus",
      answers = {
        { id = "money", text = "5000 credits" },
        { id = "tanks", text = "Two Titans" },
      },
      default = "money",
      frames = 900,
    })
  end
end)

on("answer", function(e)
  if e.question == "bonus" and e.answer == "money" then
    e.house:add_credits(5000)
  end
end)
```

`choices.lua` is a complete example with a question and a button.

| Method | Result |
| --- | --- |
| `house:ask(name, options)` | `true` when the question is open or waits for its turn |
| `house:cancel_question(name)` | `true` when it was open or waiting; no `answer` event follows |
| `house:add_button(name, options)` | `true` when the button is there; a second call changes it |
| `house:set_button(name, options)` | `true` when there is such a button; leaves out what does not change |
| `house:remove_button(name)` | `true` when there was such a button |

A question has these options:

| Option | Meaning |
| --- | --- |
| `text` | The question, up to 500 bytes |
| `answers` | 2 to 8 answers, each with an `id` for the script and a `text` of up to 64 bytes |
| `default` | The `id` that counts when nobody answers; without it, the first answer |
| `frames` | How long the question stays open; without it, until it is answered |

A button has `text`, up to 64 bytes, and optionally `tip`, the text that appears when the pointer rests on it, `enabled`, which is `true` or `false`, and `target`.

With `target = "cell"`, a press does not reach the script yet. The player first clicks a cell on the map, and the `button` event then has it as `cell`. A right click or a second press on the button stops that. The player can choose a cell under the shroud, so check `cell:is_shrouded(house)` when that matters. `target = false` makes it an ordinary button again.

Players can bind keys to the buttons in the keyboard options, as Mod Button 1 to 8 from the top of the panel down. No key is bound at first, because a script cannot know which keys a player uses. The panel shows the key beside the button's text.

`by` in the `answer` event says who decided:

| `by` | When |
| --- | --- |
| `"player"` | The player clicked the answer |
| `"computer"` | The house has no human player, so an answer was picked at random |
| `"timeout"` | The time was over, so the default counts |
| `"defeat"` | The house was defeated, so the default counts |

A house sees one question at a time. Up to 8 more wait, and the time of a question starts when it opens. A house can have up to 8 buttons. At these limits, and for an observer or a defeated house, `ask` and `add_button` return `false`. Asking a question that is still open or waiting also returns `false`.

A click reaches the scripts a moment later, on every machine in the same frame. Until then the answer or button cannot be clicked again. A click on a question that has closed, or on a button that was disabled in the meantime, does nothing. Computer players do not press buttons.

Two scripts can use the same names. Each gets only the answers and presses of its own questions and buttons. Open questions, the time left and buttons are saved with the match.

A mod can change the look of the panel with its own `scriptpanel.rcss`; see [UI files](/systems/ui-files/).
