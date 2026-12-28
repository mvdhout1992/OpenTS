---
key: MiddleAnimsDelay
summary: How long the animations of each MiddleAnims type wait before they start.
see_also: ["system:animation-spawns", "MiddleAnims", "Rate"]
when_omitted:
  kind: value
  value: "0"
---

The first number belongs to the first type in [`MiddleAnims`](/keys/middleanims/), the second to the second type, and so on. A type with no number, or a number below `0`, starts at once. Extra numbers are ignored.

The delay counts frames of the animation that creates the others. If its [`Rate`](/keys/rate/#scope-animtype) or [`RandomRate`](/keys/randomrate/) gives a wait of three game frames between frames, a delay of `5` lasts 15 game frames. An animation with a wait of `0` gives no delay.

A waiting animation is not drawn. It appears where the first animation was when it created it, even if that animation has moved since.
