---
key: WaterAlt
summary: Draws a voxel vehicle with a separate model while it is on water.
see_also: ["Voxel", "Image", "Turret", "ShareTurretData"]
when_omitted:
  kind: context-dependent
  note: The type whose rules section is named exactly APC starts at yes. Every other type starts at no.
---

`WaterAlt=yes` loads a second body model, `<Image ID>W.VXL` with its `<Image ID>W.HVA` motion file, and draws the vehicle with it on water. The vehicle must be drawn from a voxel model, with [`Voxel=yes`](/keys/voxel/) in its art section.

```ini title="rules.ini"
[MYHOVER]    ; a UnitType registered in [VehicleTypes]
Image=MYHOVER
WaterAlt=yes ; draws MYHOVERW.VXL and MYHOVERW.HVA on water
```

The water model shows while all of these hold:

- The [land type](/reference/enums/land-type/) of the vehicle's cell is `Water`. A beach or ice cell does not count.
- The vehicle is not on a bridge. A vehicle passing under a bridge still shows its water model.
- The vehicle is less than one height level above the ground.

Only the body changes. A turret and barrel are drawn on the water model as they are on the normal one, and the vehicle keeps the shadow of its normal model.

If either water file is missing or cannot be read in full, the vehicle keeps its normal model on water. Set `WaterAlt=no` on `APC` to use the normal model everywhere.
