# Moon Engine — the opponent AI, broken down (measured 2026-12-04, HEAD f1b5373)

Everything below is read from `src/core/physics/ai.c` (2,917 lines, a recompilation of GT4's own
driver model — the `func_00xxxxxx` comments are the original addresses). Nothing here is remembered.

## 1. The per-frame chain

`gt4_ai_model(obj)` (ai.c:787) runs once per car per frame. `obj` is the driver model, and three
fields define the car's world:

- `obj+0xe8` → the car (the physics block)
- `obj+0xe4` → the session (the conductor). **This is what makes a second conductor a separate world.**
- `obj+0xec` → the racing lines

The model is always state-driven: `obj+0x1B` = how the car is going (0 on the line, 1 turning back
to it, 2 reversing out), `obj+0x1C` = which line it is on (0..4, 3 = pit in/out, 4 = pit lane),
`obj+0x1D` = the section index along that line.

Order inside the model: pit state → `corner_speed()` ratio → aim distance → aim point → lateral
offset → steering → pedals.

## 2. Aim point

- `aim_distance(prof, speed)` (ai.c:457): `prof+0x18 * speed`, clamped between `prof+0x1c` and
  `prof+0x20`. So how far ahead it looks is a profile field, scaled by speed.
- `aim_point()` (ai.c:214) walks the line at `course_distance + ahead` and nudges `ahead` up by 1 m
  (up to 10 times) until the aim is at least 5 m away — it never aims at its own nose.
- `second_line()` (ai.c:470) blends the aim toward a second line at a rate from `AI_SETTINGS+0x74`,
  only when `AI_SETTINGS+4 == 1`.
- Lateral offset (ai.c:854-907): three independent sources added together, then clamped by
  `AI_SETTINGS+0x84` (and derated by lateral g when `AI_SETTINGS+8` is set):
  flags bit 1 = follow the line's own sideways offset, bit 2 = move away from cars at `obj+0x58`/
  `obj+0x5c`, bit 4 = **avoid off-track surfaces** (only when `ai_level(session)` is 0).

## 3. Steering

- Slow cars: `steer_to()` (ai.c:529) moves the wheel toward the aim at `prof+0x60` per second.
- Fast cars: a full PID (ai.c:1019-1150). Errors are slip angle, yaw against the slip target, line
  heading against velocity, lateral distance from the line, and heading against the line — each with
  its own gain from `AI_SETTINGS+0x10..0x40`. The result is clamped to `±prof+0x60` and to `±prof+0x49`
  in radians, then `steer` is finally clamped by `params+0x54` (the car's own steering lock).
- Over-limit correction (`steer` beyond `peak`) is **only applied when `ai_level(session)` is 0** —
  i.e. the lowest AI level still fights a slide, the higher levels let it go.

## 4. Corner speed — the pace authority

`corner_speed(obj)` (ai.c:269) returns a **ratio 0..1** that multiplies the throttle request at the
end of the model (`OF(0x34) * ratio`, ai.c:1300). It is the single most important function for pace:

1. Advance the section index (`obj+0x1D`) along the line from `CAR_FIELD_COURSE_DISTANCE`.
2. Take the section's target speed `OF(0x28)` and the current speed.
3. If a corner is coming (`obj+0x1F`) and `target < speed`:
   - grip cap: tyre params for the axle and surface (`gt4_tyre_params`) × surface factor × a curve of
     downforce/wheel-load × `params+0xff4+axle`, averaged over the load-bearing wheels
     (ai.c:331-356);
   - braking distance: `v0²` and `v1²` scaled by `prof+0x70`/`prof+0x74`, divided by the grip cap,
     multiplied by `1 - cos(corner angle)` (ai.c:357-375);
   - two extra metres are added per the line point's `+1` byte and divided out by the trim
     (ai.c:378-385);
   - extra `need` from `obj+0x6a`, `+10` when nothing is between it and the corner, `+8` more when a
     rival is detected ahead (ai.c:386-402);
   - `reach = distance_to_corner - need`; if `reach < spare + 25` the gap flag `obj+0x43` is set to 1.
4. **`obj+0x1E` becomes 3 (4 if it was already set) when it cannot make the corner** — that state
   feeds `pedals()`, which then brakes fully.
5. Multiply by `prof+0x6c`, blended with the engine's torque/brake ratio when that is under 1.

So pace is set by: the line's per-section target speeds, the tyre/grip model, and the profile fields
`+0x60/+0x64/+0x6c/+0x70/+0x74/+0x18/+0x1c/+0x20`. **Everything else is taste.**

## 5. Pedals

- `throttle_for(s, v, base, k)` (ai.c:548): `base + k*(speed - target)`, with the gap clamped to
  ±10 km/h and the result clamped to 0..1. Base is 0.75.
- `pedals()` (ai.c:565) converts a target speed into throttle/brake: throttle from 2 km/h under the
  target, brake when the throttle is 0 and the car is above it, part-throttle held at `obj+0x3c`.
- `gt4_ai_apply()` (ai.c:726) smooths the throttle against `AI_SETTINGS+0x24` and `+0x44` when the
  race has AI settings, otherwise at 1 per second. Brakes are applied to the pedal and every wheel.

## 6. Other cars — the single rival

The only influence of other cars on pace is `obj+0x51` (rival index) and ONE read:

```
rival = OU8(0x51);
if (rival != -1 && obj+0x18 < 0x78)
    v = <rival's speed>;          /* ai.c:1226, now gt4_phantom_rival_speed() */
    v -= 5.55 (if 0 < obj+0x43 < 3)  /  -2.78 then -1.39 otherwise;
    if (v < target) target = v;
```

`obj+0x43` is the gap bucket `corner_speed()` fills in. There is **no** steering avoidance of other
cars, no draft, no blocking: a rival only ever lowers the target speed. `driver_stats()` and
`lane_change()` (ai.c:2194, :2447) are the passing/blocking behaviour and they are driven by the race
clock (`session+0xf89c / 3`) plus `obj+0x18`, not by a rival's position.

## 7. Difficulty

`ai_level(session)` (ai.c:520) reads `session+0xcbdd`: 2 → 1, 3 → 2, anything else → 0. It only
changes the steering over-limit clamp and the off-track avoidance at level 0.

## 8. Driver profiles and AI settings

- `profile(obj)` (ai.c:239) = `GT4_U32(session + 0x10024 + CAR_PLAYER*4)` — a per-car pointer table.
  `init.c:627` sets each entry to `cond + 0xfb2c + i*0xd4`, i.e. **the profile structs live inside the
  conductor**, one 0xd4-byte block per car, and `gt4_car_init` fills them
  (`gt4_ai_profile_init`, `init.c:636`) plus the braking coefficients at `+0x70/+0x74` (`init.c:639-648`).
- `AI_SETTINGS` is a global at `0x00623e50` (`gt4_ai_settings_load`, `init.c:634`), loaded per race —
  the course's AI table, not per car.

## 9. What this means for the phantom conductor

The phantoms run the same `gt4_ai_model`, so any difference in behaviour has to come from one of:

1. **`profile(obj)`** — the phantom's profile struct and pointer table. `make_phantoms` zeroes the
   whole conductor and then `race_run.c:437` zeroes `PHANTOM_COND+0x10024` (the pointer table);
   `gt4_car_init` re-creates it per car at `:573`. **Unverified at runtime: dump `prof`, `prof+0x60`,
   `+0x64`, `+0x6c`, `+0x70`, `+0x74` per phantom and per official, plus `params+0x31`, and compare.**
   If the phantoms' `params+0x31` is 0 while the event's officials carry a real skill byte, the
   profiles differ and that alone explains a wrong pace ceiling.
2. **`obj+0x51` / `obj+0x43`** — the rival. With no rivals the target-speed cap never applies.
3. **`AI_SETTINGS`** — global, identical for both conductors unless something reloads it differently
   between the two `gt4_step` calls.
4. **`ai_level`** — `session+0xcbdd` is copied from COND into PHANTOM_COND by the `memcpy`, so equal.

Anything that is not one of those four cannot be a cause, and tuning constants before checking them is
how a real bug gets buried under a magic number.

## 10. Self-test hooks that already exist

`MOON_AI_THROTTLE_TRACE` (ai.c:767) prints `ai thr: car=… req=… thr=… t=… t34=… settings=…` per car per
frame. `MOON_PHANTOM_POS_TRACE` prints the merged `pos table:` every 30 frames, which
`tools/pace_check.py` turns into the official/phantom speed band.
