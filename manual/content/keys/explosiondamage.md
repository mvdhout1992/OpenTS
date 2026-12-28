---
key: ExplosionDamage
summary: The damage of the explosion an animation sets off when it reaches its largest frame.
see_also: ["Flamer", "Scorch", "TiberiumChainReaction"]
when_omitted:
  kind: value
  value: "0"
---

When the animation reaches the frame with the largest artwork, it sets off one explosion of this damage at its center, at any height. The explosion uses the animation's own [`Warhead`](/keys/warhead/#scope-animtype). At `0` or below, or on an animation with no `Warhead`, there is no explosion.

```ini title="art.ini"
[MYBLAST] ; an AnimType registered in [Animations]
Warhead=HE
ExplosionDamage=100 ; 100 points at the largest frame
```

The explosion damages objects as [any other blast](/systems/warheads/#what-a-blast-reaches) does, and it can damage the object the animation is attached to or the structure it belongs to. It has no source, so no one is credited with its kills and [`AffectsAllies=no`](/keys/affectsallies/) spares nobody. It adds no explosion animation, sound or flash of light.

## When it goes off

The largest frame is chosen from the whole shape file:

- When it is frame 0, the explosion goes off when the animation starts, and again after each [`RandomLoopDelay`](/keys/randomloopdelay/) pause.
- Otherwise, the explosion goes off each time the animation advances onto that frame, so a looping animation sets off one on each pass.

The timing is the same as for the fires of [`Flamer`](/keys/flamer/), which lists the cases in which the animation never reaches its largest frame.

A thrown animation, one with [`Bouncer=yes`](/keys/bouncer/) or [`IsMeteor=yes`](/keys/ismeteor/#scope-animtype), sets off this explosion only when its largest frame is frame 0. The explosion then goes off as the animation is thrown, not where it lands.

An animation placed by the [Play Anim At](/mapping/actions/taction-play-anim/) or [Drop Zone Flare](/mapping/actions/taction-dz/) trigger action sets off no explosion, with one exception. If its largest frame is frame 0, the explosion that comes with its creation still goes off, because the action marks the animation harmless only after it has started.

## Together with Damage

[`Damage`](/keys/damage/#scope-animtype) is a separate setting, and an animation can use both. An ordinary animation deals `Damage` little by little while it plays, through [`FlameDamage2`](/keys/flamedamage2/) and not through its own `Warhead`.
