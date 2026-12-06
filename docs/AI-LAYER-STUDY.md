# GT4's own AI layer — study

Scope: how the guest driver model already passes, which profile fields can be
written safely, and what the lab experiment used. Evidence is from
`src/core/physics/ai.c`; line numbers are current at this commit.

## 1. Profile fields: writer and consumers

The profile row is per car:
`profile(obj) = session + 0x10024 + CAR_PLAYER*4` (`ai.c:239-242`).
`gt4_ai_profile_init` writes it (`ai.c:2823-2887`).

| offset | written at | consumed at | controls |
|---|---|---|---|
| `prof+0x00` | `ai.c:2839` (`GT4_F32(prof)=RB(0)*hundredth`) | `ai.c:318` (`trim = GT4_F32(prof)`), `ai.c:380-381` (`need/=trim`) | brake trim: increases reduce the computed braking distance (later braking). |
| `prof+0x04` | `ai.c:2840` (`RB(1)*hundredth`) | `ai.c:2359` (`trim = GT4_F32(prof+4)`), `ai.c:2390-2396` (`v = trim*f + base`) | target-speed trim in `section_speed`. |
| `prof+0x08` | `ai.c:2841` (`(class-100)*f4`) | `ai.c:2358` (`base=GT4_F32(prof+8)`), `ai.c:2390` | target-speed additive base. |
| `prof+0x0c` | `ai.c:2833` (`row[3]*5`) | `ai.c:1122` (`gain = GT4_F32(prof+0xc)`) | steering PID gain (slip error to steer). |
| `prof+0x10` | `ai.c:2842` | `ai.c:1379` (`k = 1 - prof+0x10 * over`) | over-speed throttle cut. |
| `prof+0x14` | `ai.c:2843` | `ai.c:1384` (`v = OF(0x38) + o*prof+0x14`) | over-speed brake add. |
| `prof+0x18` | `ai.c:2837` | `ai.c:454-465` (`aim_distance`) | aim-distance speed scale. |
| `prof+0x1c` | `ai.c:2834` | `ai.c:461/465` | minimum aim distance. |
| `prof+0x20` | `ai.c:2835` | `ai.c:464/465` | maximum aim distance. |
| `a3 = prof+0x24` | `ai.c:2851-2874` | no reader in the native `ai.c`; the model's steering PID reads `AI_SETTINGS` (`ai.c:1150-1210`) | written per car for the original profile block; not consumed by our native steering path. |
| `prof+0x58` | `ai.c:2844` (`RB(0xe)`) | `ai.c:538`, `ai.c:2309` (`bal = GT4_F32(profile+0x58)`) | front/rear grip balance in `section_speed` and `gt4_ai_lab_corner`. |
| `prof+0x5c` | `ai.c:2845` (`RB(0xf)*f4`) | `ai.c:1321` (`v = v + GT4_F32(prof+0x5c)`) | corner-exit target-speed add. |
| `prof+0x60` | `ai.c:2846` (`row[0x10]*10`) | `ai.c:590` (`step = prof+0x60*dt`), `ai.c:1171` (`lim = prof+0x60`) | steering rate limit (`steer_to`) and PID rate clamp. |
| `prof+0x64` | `ai.c:2848` | `ai.c:1269`, `ai.c:1276` | cruise/pit target speed. |
| `prof+0x68` | `ai.c:2847` | `ai.c:1320` (`obj+0x22 < prof+0x68`) | seconds before the corner-exit speed bonus applies. |
| `prof+0x6c` | `ai.c:2836` (`1.0`) | `ai.c:428-433` (`k=prof+0x6c`; used only when `k<1`) | throttle/target-speed ceiling. Values >=1 are a no-op. |
| `prof+0x70` | written by init rows, not `gt4_ai_profile_init` | `ai.c:2354` (`g2 = prof+0x70*f*f + 1 + add`) | corner-speed iteration gain. |
| `prof+0x74` | written by init rows | `ai.c:2350` (`add = prof+0x74`) | corner-speed additive term. |
| `prof+0x78/0x7c/0x80` | `ai.c:2876-2882` | `ai.c:1322-1325` | per-corner target-speed bonus when turning (`prof+0x78` enables). |
| `prof+0xa8..` | surface grip rows | `ai.c:550` | grip by surface in `section_speed`. |

Verbatim brake trim consumer (`ai.c:378-382`):

```c
need = need * f;
if (1.0f < trim)
    need = need / trim;
```

Verbatim target-speed consumer (`ai.c:2358-2359`, `2390-2396`):

```c
base = GT4_F32(prof + 8);
trim = GT4_F32(prof + 4);
...
v = trim * f + base;
```

## 2. AI_SETTINGS fields used by the aim/offset path

Loaded from the executable's data at `ai.c:2741-2816`. Runtime values on a
Tsukuba lab run (`MOON_AI_SETTINGS_TRACE=1`):

```
ai settings: flags5=7 enable8=1 aim78=0.099 aim7c=0.999 rate80=3.999 cap84=0.499 lo88=0.499 hi8c=0.799
```

| field | value | consumer / meaning |
|---|---|---|
| `+5` bit0 | 1 | line-shape lateral offset: `offset += k * (sin(h)*lx + cos(h)*ly)`, `k = +0x7c` for line 3/4 else `+0x78` (`ai.c:908-920`). |
| `+5` bit1 | 1 | clearance offset from the model's own sectors: `OF(0x58)` left, `OF(0x5c)` right, below 2 m (`ai.c:922-933`). |
| `+5` bit2 | 1 | off-road side nudge from the surface under each wheel (`ai.c:935-951`). |
| `+8` | 1 | grip-based aim cap; uses `OF(0x58c)`, `+0x88`, `+0x8c` (`ai.c:952-967`). |
| `+0x78` | 0.099 | aim-offset scale for ordinary sections. |
| `+0x7c` | 0.999 | aim-offset scale for line indexes 3/4. |
| `+0x80` | 3.999 | aim-offset rate toward the target (`ai.c:960-976`). |
| `+0x84` | 0.499 | absolute aim-offset cap. |
| `+0x88` | 0.499 | lower grip threshold for the cap. |
| `+0x8c` | 0.799 | upper grip threshold for the cap. |

The guest applies the offset to the aim point before steering, and its own
clearance fields are refreshed by `nearby_sectors` (`ai.c:1985-2025`).

## 3. Where the guest commits to a pass

`nearby_follow` (`ai.c:2118-2148`) is the decision point:

```c
if ((int8_t)OU8(0x51) != id && 0 < closing && gap < K(0x40a00000u)) {
    w = K(0x40000000u);
    follow = id;
} else if (K(0x40b1c71bu) < closing) {
    w = ONE_F;
} else if (K(0x3ce38e37u) < closing && gap / closing < K(0x40a00000u)) {
    w = K(0x3f000000u);
}
...
OU8(0x51) = (uint8_t)follow;
OF(0x44) = ONE_F;
```

`0x40a00000` is 5.0 m. So a car only records a `follow` rival and
`want-to-pass = 1` when it is closing and the gap is under 5 m.

`lane_change` (`ai.c:2507-2585`) then uses that weight:

```c
want = (int16_t)GT4_U16(obj + 0x18) > 0 ? 0 : OF(0x44);
...
if (pass > 0 && 0 < want) {
    int l2 = lane_left(lines, line), r2 = lane_right(lines, line), to = -1, t;
    ...
    if (OU8(0x1f) == 1 && l2 >= 0) to = l2;
    else if (OU8(0x1f) == 2 && r2 >= 0) to = r2;
    ...
    gt4_ai_line_switch(obj, to, 0);
    GT4_U16(obj + 0x18) = 180;       /* holds the pass 180 steps */
    want = 0;
}
```

The `calm`, `lead` and `ahead` terms (`ai.c:889-906`) only change the
look-ahead distance; `OU8(0x52)` adds a countdown lead (`* 0.6667 m`). They do
not commit a pass.

## 4. What the lab can write safely

Writable per car (profile row, no pointers, overwritten only by the difficulty
layer):

| address | field | effect |
|---|---|---|
| `prof+0x00` | brake trim | later/earlier braking |
| `prof+0x04` | target-speed trim | pace |
| `prof+0x0c` | steering gain | steer response |
| `prof+0x60` | steering rate | steer rate |
| `prof+0x6c` | throttle/target ceiling | effective only below 1.0 |

Optional but not used here: `prof+0x10/+0x14` (over-speed correction),
`prof+0x18/+0x1c/+0x20` (aim distance).

Read-only / do not write: the model's dynamic state
`obj+0x44` (want-to-pass), `obj+0x51` (rival), `obj+0x58`/`obj+0x5c`
(clearance), `obj+0x43` (corner state), `obj+0x52` (countdown lead),
`obj+0x1b..0x1f` (line/section/state/flags), `obj+0x18` (pass hold timer),
and the live line index `obj+0x1c`. These are recomputed by `gt4_cars_nearby`
and `lane_change` every frame.

Our earlier external steering write (`obj+0x30`) is **not** whitelisted: it
bypasses the guest aim offset (`OF(0x54)`) and was removed from the lab. The
lab now leaves the guest lane-change path in control.

## 5. Can a slower car pass a faster one?

No, pace is the precondition. `nearby_follow` only sets
`OF(0x44)=1` when `closing > 0` and `gap < 5 m`; `lane_change` only moves when
`OF(0x44) > 0` and a lane is free. A car that cannot close to under 5 m never
gets a pass commit. Profile `+0x04`, `+0x00` and `+0x6c` can make it close and
brake later, and the guest then commits and holds the pass for 180 steps.

## Experiment (lab only)

Hero car 0 profile (`ai lab hero profile: car=0 grip=2.28 brake=1.48
throttle=1.02 steer=1.92 target=1.15`) with field EASY, no external steering,
60 s Tsukuba, one-make R34:

```
ai lab swap: t=34.9 car=0 passed=1 from=6 to=5
ai lab swap: t=55.2 car=0 passed=1 from=5 to=4
```

Only the whitelisted profile trims were raised (target speed and brake trim);
the actual pass came from GT4's own `nearby_follow` -> `lane_change` path.

## Planner experiment (lab only, whitelist only)

Pace is a projected lap from each car's own course progress (falling back to
rolling real lap times). Every 0.5 s a car with `delta = my_avg3 - ahead_avg3
< -0.15 s`, `gap < 40 m`, and decision OVERTAKE/FOLLOW plans over two corners.
While planned, only `prof+0x04` and `prof+0x00` are touched:

```
prof+0x04 *= 1 + min(0.06, -delta*0.06)
prof+0x00 += min(0.03, -delta*0.03)
```

Tsukuba, 60 s, hero RUTHLESS vs field RUTHLESS, one-make R34:

```
ai plan: car=2 target=1 delta=-0.88 gap=20.4 side=right corners=2
ai plan: car=3 target=2 delta=-1.66 gap=22.0 side=left corners=2
ai plan: car=4 target=3 delta=-2.13 gap=21.1 side=right corners=2
ai plan: car=5 target=4 delta=-1.25 gap=22.4 side=left corners=2
ai plan: car=0 target=5 delta=-3.57 gap=21.4 side=right corners=2
ai lab swap: t=58.3 car=3 passed=0 from=3 to=4
ai lab swap: t=58.3 car=4 passed=1 from=4 to=3
ai plan restore: car=3 target=1.14 brake=1.48
ai plan restore: car=4 target=1.14 brake=1.48
```

The restore values are the pre-plan mode-scaled baseline (`prof+0x04=1.14`,
`prof+0x00=1.48`); the plan is cleared on the swap. The physical lane move
still comes from GT4's own `nearby_follow` -> `lane_change`.
