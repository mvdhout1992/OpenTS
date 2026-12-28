---
key: StartAnimsCount
summary: How many animations of each StartAnims type to create.
see_also: ["system:animation-spawns", "StartAnims", "StartAnimsMinimum", "StartAnimsMaximum"]
when_omitted:
  kind: computed
  note: A random number from StartAnimsMinimum to StartAnimsMaximum, which is 1 when both are also omitted.
---

The first number belongs to the first type in [`StartAnims`](/keys/startanims/), the second to the second type, and so on. When the animation starts, it creates that many animations of the type. A number of `0` or below creates none.

Setting this list turns off [`StartAnimsMinimum`](/keys/startanimsminimum/) and [`StartAnimsMaximum`](/keys/startanimsmaximum/) for every type in `StartAnims`. A type with no number of its own then gets `1`. Extra numbers are ignored.
