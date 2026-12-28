---
key: MiddleAnimsCount
summary: How many animations of each MiddleAnims type to create.
see_also: ["system:animation-spawns", "MiddleAnims", "MiddleAnimsMinimum", "MiddleAnimsMaximum"]
when_omitted:
  kind: computed
  note: A random number from MiddleAnimsMinimum to MiddleAnimsMaximum, which is 1 when both are also omitted.
---

The first number belongs to the first type in [`MiddleAnims`](/keys/middleanims/), the second to the second type, and so on. When the animation reaches its largest frame, it creates that many animations of the type. A number of `0` or below creates none.

Setting this list turns off [`MiddleAnimsMinimum`](/keys/middleanimsminimum/) and [`MiddleAnimsMaximum`](/keys/middleanimsmaximum/) for every type in `MiddleAnims`. A type with no number of its own then gets `1`. Extra numbers are ignored.
