---
title: Animations that create animations
summary: "Creates other animations when an animation starts, reaches its largest frame, or finishes its last pass."
category: rendering-presentation
keys:
  - StartAnims
  - StartAnimsCount
  - StartAnimsMinimum
  - StartAnimsMaximum
  - StartAnimsDelay
  - MiddleAnims
  - MiddleAnimsCount
  - MiddleAnimsMinimum
  - MiddleAnimsMaximum
  - MiddleAnimsDelay
  - EndAnims
  - EndAnimsCount
  - EndAnimsMinimum
  - EndAnimsMaximum
  - EndAnimsDelay
  - LoopCount
  - Next
  - RandomLoopDelay
  - Rate
related:
  - type: system
    id: destruction-and-debris
---

An animation can create other animations at three points of its sequence. Each point has a list of animation types and four lists of numbers:

| When | Types | Fixed number | Random number | Wait |
| --- | --- | --- | --- | --- |
| The animation starts | [`StartAnims`](/keys/startanims/) | [`StartAnimsCount`](/keys/startanimscount/) | [`StartAnimsMinimum`](/keys/startanimsminimum/), [`StartAnimsMaximum`](/keys/startanimsmaximum/) | [`StartAnimsDelay`](/keys/startanimsdelay/) |
| It reaches its largest frame | [`MiddleAnims`](/keys/middleanims/) | [`MiddleAnimsCount`](/keys/middleanimscount/) | [`MiddleAnimsMinimum`](/keys/middleanimsminimum/), [`MiddleAnimsMaximum`](/keys/middleanimsmaximum/) | [`MiddleAnimsDelay`](/keys/middleanimsdelay/) |
| Its last pass ends | [`EndAnims`](/keys/endanims/) | [`EndAnimsCount`](/keys/endanimscount/) | [`EndAnimsMinimum`](/keys/endanimsminimum/), [`EndAnimsMaximum`](/keys/endanimsmaximum/) | [`EndAnimsDelay`](/keys/endanimsdelay/) |

```ini title="art.ini"
[MYBLAST]                ; an animation type listed in [Animations]
StartAnims=MYFLASH,MYSPARK
StartAnimsCount=1,3      ; one MYFLASH and three MYSPARK
EndAnims=MYSMOKE,MYEMBER
EndAnimsMinimum=1,0
EndAnimsMaximum=1,4      ; one MYSMOKE and up to four MYEMBER
EndAnimsDelay=0,5        ; MYEMBER waits five frames of MYBLAST
```

Each created animation appears at the center of the animation that creates it. It is an ordinary animation of its type, with that type's sound, damage and other effects. It does not follow the first animation, and one that waits appears where the first animation was when it created it.

## When each list is used

`StartAnims` are created every time the animation runs its start effects:

- when it first appears, or when the delay it was created with runs out;
- after each [`RandomLoopDelay`](/keys/randomloopdelay/) pause;
- when an animation changes to this type through [`Next`](/keys/next/).

`MiddleAnims` are created each time the animation advances onto the largest frame of its shape, so a looping animation creates them on every pass that reaches it. If the largest frame is frame 0, or the type has no artwork, they are created when the animation starts instead, just before `StartAnims`. A [`Bouncer=yes`](/keys/bouncer/) or [`IsMeteor=yes`](/keys/ismeteor/#scope-animtype) animation creates them only in that case.

`EndAnims` are created once the last pass set by [`LoopCount`](/keys/loopcount/) ends. If the type also sets `Next`, they are created first, and then the animation changes type and runs the start effects of the new one.

An animation that is removed before its last pass ends creates no `EndAnims`. Examples are a thrown animation that lands and an animation whose object is destroyed. An animation that never ends, such as one with `LoopCount=-1`, creates none either.

## How the lists line up

The first number in each list belongs to the first animation type, the second number to the second type, and so on.

| In the lists | Result |
| --- | --- |
| A count list is set | It sets the number for every type. The minimum and maximum lists are ignored, and a type with no count gets `1`. |
| No count list | The number is picked at random from the type's minimum to its maximum. A type with no minimum or no maximum uses `1` for it. |
| A minimum above its maximum | The two are swapped. |
| A number of `0` or below | No animation of that type is created. |
| A type with no delay, or one below `0` | Its animations start at once. |
| More numbers than types | The extra numbers are ignored. |

Delays count frames of the animation that creates the others, not game frames. If [`Rate`](/keys/rate/#scope-animtype) makes that animation wait three game frames between frames, a delay of `5` lasts 15 game frames. An animation with a wait of `0` between frames gives no delay.

A type name that matches no animation type creates a new type of that name, which reads the `art.ini` section of that name. Without that section and without artwork, its animations show nothing and end almost at once. A `none` in a list of several names is skipped and takes no position, so the numbers line up with the names that remain.

## Types that create themselves

A type can name itself, or two types can name each other. When an animation starting would create a second animation of a type that is still starting, with no delay, the second one is not created. Without this rule, each copy would create the next without end.

:::caution[Copies can still multiply]
The rule covers only animations that start in the same instant. A type that creates two or more copies of itself after a delay, at a later largest frame, or in `EndAnims` multiplies until the game slows to a halt. Keep the number at `1` or below for a type that leads back to itself.
:::
