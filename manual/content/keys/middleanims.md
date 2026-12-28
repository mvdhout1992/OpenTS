---
key: MiddleAnims
summary: The animations created when this animation reaches its largest frame.
see_also: ["system:animation-spawns", "StartAnims", "EndAnims", "Crater"]
when_omitted:
  kind: value
  value: none
---

Each time the animation advances onto the frame with the largest artwork, it creates animations of each type in this list at its center. They play on their own and do not follow it. This is the frame on which [`Crater`](/keys/crater/#scope-animtype) and [`Scorch`](/keys/scorch/) mark the ground.

```ini title="art.ini"
[MYBLAST] ; an animation type listed in [Animations]
MiddleAnims=MYSMOKE
MiddleAnimsDelay=2
```

If the largest frame is frame 0 of the shape, or the type has no artwork, the animations are created when the animation starts instead. A [`Bouncer=yes`](/keys/bouncer/) or [`IsMeteor=yes`](/keys/ismeteor/#scope-animtype) animation creates them only in that case.

[`MiddleAnimsCount`](/keys/middleanimscount/) sets how many of each type to create, or [`MiddleAnimsMinimum`](/keys/middleanimsminimum/) and [`MiddleAnimsMaximum`](/keys/middleanimsmaximum/) set a random number. Without them, one of each is created. [`MiddleAnimsDelay`](/keys/middleanimsdelay/) makes them wait.

Separate the names with commas and no spaces; a space becomes part of the name. A name that matches no animation type creates a new type, which reads the `art.ini` section of that name. [Animations that create animations](/systems/animation-spawns/) covers lists of different lengths and types that create themselves.
