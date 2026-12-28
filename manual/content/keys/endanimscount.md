---
key: EndAnimsCount
summary: How many animations of each EndAnims type to create.
see_also: ["system:animation-spawns", "EndAnims", "EndAnimsMinimum", "EndAnimsMaximum"]
when_omitted:
  kind: computed
  note: A random number from EndAnimsMinimum to EndAnimsMaximum, which is 1 when both are also omitted.
---

The first number belongs to the first type in [`EndAnims`](/keys/endanims/), the second to the second type, and so on. When the animation finishes its last pass, it creates that many animations of the type. A number of `0` or below creates none.

Setting this list turns off [`EndAnimsMinimum`](/keys/endanimsminimum/) and [`EndAnimsMaximum`](/keys/endanimsmaximum/) for every type in `EndAnims`. A type with no number of its own then gets `1`. Extra numbers are ignored.
