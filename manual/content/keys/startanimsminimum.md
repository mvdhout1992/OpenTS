---
key: StartAnimsMinimum
summary: The smallest number of animations of each StartAnims type to create.
see_also: ["system:animation-spawns", "StartAnims", "StartAnimsMaximum", "StartAnimsCount"]
when_omitted:
  kind: value
  value: "1"
---

The first number belongs to the first type in [`StartAnims`](/keys/startanims/), the second to the second type, and so on. When the animation starts, it picks a random number of animations for each type, from this value to the one in [`StartAnimsMaximum`](/keys/startanimsmaximum/). Both ends are included.

A type with no number here uses `1`, and extra numbers are ignored. If the minimum is above the maximum, the two are swapped. A picked number of `0` or below creates none.

[`StartAnimsCount`](/keys/startanimscount/) replaces both lists when it is set.
