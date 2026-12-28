---
key: EndAnimsMinimum
summary: The smallest number of animations of each EndAnims type to create.
see_also: ["system:animation-spawns", "EndAnims", "EndAnimsMaximum", "EndAnimsCount"]
when_omitted:
  kind: value
  value: "1"
---

The first number belongs to the first type in [`EndAnims`](/keys/endanims/), the second to the second type, and so on. When the animation finishes its last pass, it picks a random number of animations for each type, from this value to the one in [`EndAnimsMaximum`](/keys/endanimsmaximum/). Both ends are included.

A type with no number here uses `1`, and extra numbers are ignored. If the minimum is above the maximum, the two are swapped. A picked number of `0` or below creates none.

[`EndAnimsCount`](/keys/endanimscount/) replaces both lists when it is set.
