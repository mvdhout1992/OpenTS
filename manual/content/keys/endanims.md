---
key: EndAnims
summary: The animations created when this animation finishes its last pass.
see_also: ["system:animation-spawns", "StartAnims", "MiddleAnims", "Next"]
when_omitted:
  kind: value
  value: none
---

When the last pass set by [`LoopCount`](/keys/loopcount/) ends, the animation creates animations of each type in this list at its center. They play on their own.

```ini title="art.ini"
[MYBLAST] ; an animation type listed in [Animations]
EndAnims=MYSMOKE,MYEMBER
EndAnimsMinimum=1,0
EndAnimsMaximum=1,4
```

If the type also sets [`Next`](/keys/next/), the animations are created before the animation changes type. An animation that never ends, or that is removed before its last pass ends, creates none. A thrown animation that lands is removed this way.

[`EndAnimsCount`](/keys/endanimscount/) sets how many of each type to create, or [`EndAnimsMinimum`](/keys/endanimsminimum/) and [`EndAnimsMaximum`](/keys/endanimsmaximum/) set a random number. Without them, one of each is created. [`EndAnimsDelay`](/keys/endanimsdelay/) makes them wait.

Separate the names with commas and no spaces; a space becomes part of the name. A name that matches no animation type creates a new type, which reads the `art.ini` section of that name. [Animations that create animations](/systems/animation-spawns/) covers lists of different lengths and types that create themselves.
