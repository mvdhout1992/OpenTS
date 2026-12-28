---
key: WallAbsoluteDestroyer
summary: Whether an explosion from this warhead removes the wall in its cell in one hit.
see_also: ["system:walls-and-gates", "Wall", "Wood"]
when_omitted:
  kind: value
  value: "no"
---

With `WallAbsoluteDestroyer=yes`, an explosion removes the wall segment in the cell it lands in, whatever the wall's [`Strength`](/keys/strength/#scope-overlaytype) and [damage stage](/systems/walls-and-gates/#stepping-through-the-stages). The explosion's damage only has to be other than zero, so a healing weapon, whose damage is negative, also removes walls with this flag.

```ini title="rules.ini"
[SomeWarhead]
Wall=yes
WallAbsoluteDestroyer=yes
```

Also set [`Wall=yes`](/keys/wall/#scope-warheadtype) on a warhead meant for attacking walls. `WallAbsoluteDestroyer` removes a wall without it, but does not make objects attack walls: the attack cursor, the computer's search for walls to shoot, and the check for a wall blocking an object's path do not read this flag.

Removing a segment can still [damage its neighbors](/systems/walls-and-gates/#stepping-through-the-stages). The flag has no effect on the walls a [sonic wave](/keys/issonic/) passes over, or on bridges and ice.
