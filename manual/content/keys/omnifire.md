---
key: OmniFire
summary: Whether a vehicle fires the weapon without turning its turret or body toward the target.
see_also: [Turret, NoMovingFire, ROT, "system:projectile-flight"]
when_omitted:
  kind: value
  value: "no"
---

```ini title="rules.ini"
[MyBroadside]        ; example WeaponType carried by a vehicle
OmniFire=yes
```

A vehicle fires an `OmniFire=yes` weapon at a target in any direction, including behind it. It does not wait for a turning [turret](/keys/turret/) to stop, and neither the turret nor the body turns to aim.

While the vehicle has a target for this weapon, its turret finishes any turn it had started and then keeps pointing the same way, even if the body turns under it. The body still turns to drive. The one exception is a vehicle with the Fly [`Locomotor`](/keys/locomotor/), whose turret can still turn toward the target within a cell of its destination.

When a vehicle has two weapons, only the [weapon it would use on the target](/systems/target-selection/#which-weapon-the-score-assumes) counts. The vehicle still turns to aim a weapon without the key.

Every other limit on firing still applies, such as range, ammunition, the reload delay and [`NoMovingFire`](/keys/nomovingfire/).

The shot still starts from where the gun points, as [The mounting and the muzzle](/systems/firing-geometry/#the-mounting-and-the-muzzle) describes. A projectile that is homing or [`Dropping=yes`](/keys/dropping/) also [leaves in that direction](/systems/projectile-flight/#what-the-shot-leaves-with), so a homing missile fired at a target behind the vehicle has to turn around in flight. Any other projectile is aimed at the target.

Infantry, aircraft and structures ignore the key.
