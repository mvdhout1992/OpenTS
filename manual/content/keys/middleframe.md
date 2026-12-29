---
key: MiddleFrame
summary: The frames on which the animation leaves its scorch marks and craters and starts its fires.
see_also: ["Crater", "Scorch", "Flamer", "Start", "End", "LoopStart", "LoopCount", "Reverse", "RandomLoopDelay"]
when_omitted:
  kind: computed
  note: The frame with the largest artwork.
---

The value is a comma-separated list of frame numbers in the shape, counted from `0`. On each listed frame the animation runs whichever of the [`Crater`](/keys/crater/#scope-animtype), [`Scorch`](/keys/scorch/) and [`Flamer`](/keys/flamer/) effects its section turns on. `MiddleFrame` only sets when they run: an animation with none of the three leaves nothing.

`-1` stands for the halfway frame. It is the number of frames in the shape file divided by two, rounded down, however many of those frames the animation plays.

```ini title="art.ini"
[MYBLAST]             ; an animation of a 30-frame shape
Scorch=yes
MiddleFrame=0,4,-1    ; when it starts, on frame 4 and on frame 15
```

The artwork on the listed frame sets the size of the mark. Marks that cover more than one cell are normally chosen only when that frame is large enough, as [`Crater`](/keys/crater/#scope-animtype) describes. The number `0` always measures frame `0` of the shape, even when the animation opens on another frame.

`MiddleFrame=none` turns the effects off. The [`Report`](/keys/report/#scope-animtype) sound still plays. An empty value after the `=` changes nothing: a list that an earlier art file set, such as `art.ini` before `artfs.ini`, stays in force.

## When a listed frame counts

The number `0` in the list stands for the start of the animation, whichever frame it opens on. Its effects run once at the start. Later loops do not run them again, even when they return to frame `0`. To leave a mark on every loop, list a frame inside the loop other than `0`. When the animation switches type through [`Next`](/keys/next/), the effects run again if the new type's list has `0`.

Any other number counts each time the animation reaches that frame, playing forward or backward. The effects run once per arrival, however long the frame stays on screen. An entry for a frame the animation never reaches does nothing.

```ini title="art.ini"
[MYLOOP]              ; frames 0 to 11, played three times
Crater=yes
LoopCount=3
MiddleFrame=0,5       ; four times: at the start, then on frame 5 of each pass
```

Three frames at the ends of a pass are easy to miss:

- The frame the animation opens on counts. With `Start=3` and `MiddleFrame=0,3`, the effects run twice at the start, so list only one of the two for a single mark.
- A [`LoopStart`](/keys/loopstart/) frame other than `0` counts each time a loop returns to it. After a [`RandomLoopDelay`](/keys/randomloopdelay/) pause, it counts when the pause ends.
- The frame that ends a pass counts, although the animation leaves it before it is drawn. With `Start=0`, that is the [`LoopEnd`](/keys/loopend/) frame on every pass but the last, and the frame numbered [`End`](/keys/end/) on the last.

A [`Bouncer=yes`](/keys/bouncer/) or [`IsMeteor=yes`](/keys/ismeteor/#scope-animtype) animation runs the effects only for `0`, if it is listed. The marks appear where the animation was created, not where it lands.

## Entries that are ignored

An entry is ignored when it is not a whole number, is below `-1`, or is not a frame of the shape. The last frame of a 30-frame shape is `29`, so `30` is ignored even though it is the frame that ends the last pass. The debug log names each ignored entry. If every entry is ignored, the animation has none of these effects, as with `none`. Entries that name the same frame count as one.

If the shape file is missing, `-1` names no frame and the other entries still apply.
