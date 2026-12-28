---
key: MiddleAnimsMinimum
summary: The smallest number of animations of each MiddleAnims type to create.
see_also: ["system:animation-spawns", "MiddleAnims", "MiddleAnimsMaximum", "MiddleAnimsCount"]
when_omitted:
  kind: value
  value: "1"
---

The first number belongs to the first type in [`MiddleAnims`](/keys/middleanims/), the second to the second type, and so on. When the animation reaches its largest frame, it picks a random number of animations for each type, from this value to the one in [`MiddleAnimsMaximum`](/keys/middleanimsmaximum/). Both ends are included.

A type with no number here uses `1`, and extra numbers are ignored. If the minimum is above the maximum, the two are swapped. A picked number of `0` or below creates none.

[`MiddleAnimsCount`](/keys/middleanimscount/) replaces both lists when it is set.
