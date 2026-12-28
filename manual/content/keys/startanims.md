---
key: StartAnims
summary: The animations created when this animation starts.
see_also: ["system:animation-spawns", "MiddleAnims", "EndAnims", "Report"]
when_omitted:
  kind: value
  value: none
---

When the animation starts, it creates animations of each type in this list at its center. They play on their own and do not follow it.

```ini title="art.ini"
[MYBLAST] ; an animation type listed in [Animations]
StartAnims=MYFLASH,MYSPARK
StartAnimsCount=1,3
```

An animation created with a delay starts when the delay runs out. The animations are created again after each [`RandomLoopDelay`](/keys/randomloopdelay/) pause, and also when an animation changes to this type through [`Next`](/keys/next/).

[`StartAnimsCount`](/keys/startanimscount/) sets how many of each type to create, or [`StartAnimsMinimum`](/keys/startanimsminimum/) and [`StartAnimsMaximum`](/keys/startanimsmaximum/) set a random number. Without them, one of each is created. [`StartAnimsDelay`](/keys/startanimsdelay/) makes them wait.

Separate the names with commas and no spaces; a space becomes part of the name. A name that matches no animation type creates a new type, which reads the `art.ini` section of that name. [Animations that create animations](/systems/animation-spawns/) covers lists of different lengths and types that create themselves.
