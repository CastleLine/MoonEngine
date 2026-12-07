# GT4 AI vs our AI layer — evidence map and gap analysis

Read at HEAD `5a8b319` ("ai lab: plan passes from measured pace"). Every claim
below is tied to `file:line` and a verbatim snippet. Anything I could not
measure is marked **unknown — needs measurement**, with the measurement named.
No `src/` file was changed by this document.

Verdict key for Part C:

- **DUPLICATE** — ours does the same thing GT4 already does → delete.
- **WRAPS** — ours feeds GT4's own path → keep.
- **MISSING IN GT4** — our only real value.
- **CONFLICT** — ours fights GT4 → delete or re-point.

---

# PART A — GT4's own AI, end to end

## A.1 Entry points: what runs per AI car per frame, in what order, who calls it

The frame tick is `gt4_race_run_frame` (`src/core/physics/race_run.c:3439`).
It advances the official conductor with `gt4_step(r->cond, 0, STEP_BUF)`
(`race_run.c:3490`, `:3495`), then re-applies our profile writes at the end of
the frame (`race_run.c:3720`).

`gt4_step` (`src/core/physics/step.c:64`) runs each subsystem over all cars
before the next subsystem. The per-car chain that touches the AI is, in order:

```c
EACH(gt4_car_engine_update(car))      /* step.c:124 */
EACH(gt4_car_driver(car, buf))        /* step.c:125 */
...
if (!replay)
    gt4_cars_nearby(c);               /* step.c:150 */
...
EACH({
    float d;
    gt4_session(c, 0x108, car, 0, 0, 0, 0, &d);
    GT4_F32(car + CAR_FIELD_COURSE_DISTANCE) = d; /* step.c:163-167 */
})
```

So `gt4_cars_nearby` (the pair pass) runs **after** `gt4_car_driver`; the
driver model therefore reads the previous frame's nearby fields (sectors,
`obj+0x44`, `obj+0x51`, `obj+0x58/0x5c`).

`gt4_car_driver` (`driver.c:1257`) dispatches by control mode:

```c
mode = (int8_t)U8(CAR_56A);
if (mode == 1) {
    input_display(car, cmd);
    gt4_ai_drive(car, cmd);
    replay_controls(car);
    replay = 1;
} else if (mode == 0) {
    ...
        gt4_ai_drive(car, cmd);
        gt4_ai_gear(car + CAR_FIELD_DRIVER_MODEL);
        replay_controls(car);
    ...
        gt4_ai_player_aim(car + CAR_FIELD_DRIVER_MODEL); /* the driver model's aim */
        gt4_car_controls(car, cmd);
        gt4_ai_gear(car + CAR_FIELD_DRIVER_MODEL);
} else if (mode == 2) {
    gt4_ai_drive(car, cmd);
    replay_controls(car);
    replay = 1;
}
```

(`driver.c:1340-1362`).

`gt4_ai_drive` (`ai.c:1448`) is the model entry; it calls `gt4_ai_model`
(`ai.c:1463`, `:1472`, `:1482`, `:1513`) or `gt4_ai_pit_throttle`
(`ai.c:1490`). `gt4_ai_model` (`ai.c:845`, original `func_00465078`) is the
per-car, per-frame decision: pit state → `corner_speed` → aim distance → aim
point → lateral offset → steering → pedals → `lane_change`.

`replay_controls` (`driver.c:776-781`) is what pushes the model's pedal
requests onto the car:

```c
static void replay_controls(uint32_t car)
{
    gt4_ai_apply(car + CAR_FIELD_DRIVER_MODEL);
    if (U8(CAR_56B) == 8)
        F(CAR_HANDBRAKE) = 1.0f;
}
```

`gt4_ai_apply` (`ai.c:784`) writes `CAR_BLOCK_THROTTLE_REQ`,
`CAR_BLOCK_THROTTLE`, steering (`CAR_BLOCK_UNK_468`), the brake pedal and every
wheel's brake input (`ai.c:821-830`). `gt4_ai_gear` (`ai.c:1552`) sits between
the model and the gearbox for the player/ghost paths. `gt4_cars_nearby`
(`ai.c:2178`, original `func_003F4638`) is the only pass over car pairs.

## A.2 Data model — every car/model offset the AI reads or writes

`obj` in `ai.c` is the driver model, `obj = car + CAR_FIELD_DRIVER_MODEL`
(`CAR_FIELD_DRIVER_MODEL = 0x14`, `fields_car.h:19`). The car's physics block is
`car + CAR_POSITION` (`CAR_POSITION = 0x104`, `car.h:16`). The header comment
states the model block and its three anchors (`ai.c:7-10`):

```c
/* The model's block sits in the car at +0x14 ("obj" here): +0x1a..0x1f
   state bytes (0x1c line index, 0x1d section, 0x1e state), +0x28 target
   speed, +0x2c blend toward the second line (0x21), +0x30 steering, +0x54
   the aim's lateral offset, +0xe4 session, +0xe8 car, +0xec the lines. */
```

| offset | type | meaning | written at | read at |
|---|---|---|---|---|
| `obj+0x18` | u16 | pass hold/cooldown timer (180 = 3 s at 60 Hz) | `ai.c:2585` (`= 180`), `ai.c:2526` (decrement), `ai.c:1841` (start 0) | `ai.c:392`, `:1298`, `:2525`, `:2558` |
| `obj+0x1a` | u8 | "calm" flag (look-ahead profile) | `ai.c:906-907` | `ai.c:904` |
| `obj+0x1b` | u8 | how the car is going: 0 on line, 1 turning back, 2 reversing | `ai.c:1047-1078`, `ai.c:1818` | `ai.c:899-900`, `:1021`, `:1086`, `:1113` |
| `obj+0x1c` | u8 | line index (0..4; 3 pit in/out, 4 pit lane) | `ai.c:2467`, `:2487` (`line_set`/`line_switch`) | `ai.c:279`, `:425`, `:1265`, `:2527`, `:2597` |
| `obj+0x1d` | u8 | section index along the current line | `ai.c:286-295`, `:2416`, `:2442-2447` | `ai.c:284`, `:305`, `:922`, `:2416` |
| `obj+0x1e` | u8 | section state; 3/4 = braking for a corner | `ai.c:419` (`= 4` or `3`), `ai.c:2417` (`= old 0x1f`) | `ai.c:315-316`, `:628`, `:807`, `:1278` |
| `obj+0x1f` | u8 | section kind of the next line point (0 straight, 1/2 turn) | `ai.c:2427`, `:2457` | `ai.c:317`, `:2571-2578` |
| `obj+0x20` | u8 | pit/limited-speed active | `ai.c:1264-1288`, `:1829` | `ai.c:895`, `:1268` |
| `obj+0x22` | u16 | corner/cruise counter (caps at 0x1770) | `ai.c:1322`, `:1358`, `:1363`, `:1367` | `ai.c:1333`, `:1370` |
| `obj+0x24` | f32 | previous section target speed | `ai.c:2420` (`OF(0x24)=OF(0x28)`) | `ai.c:300`, `:1277`, `:1295`, `:1559` |
| `obj+0x28` | f32 | current target speed | `ai.c:2429-2431`, `:2458`, `:1820` | `ai.c:308`, `:1279`, `:1555` |
| `obj+0x2c` | f32 | blend toward second line (`second_line`) | `ai.c:2485`, `:479-484`, `:451-452` | `ai.c:923`, `:932`, `:2559` |
| `obj+0x30` | f32 | model steering input | `ai.c:444`, `:591-600`, `:1191-1200`, `:826` | `ai.c:589`, `:1146`, `:1181` |
| `obj+0x34` | f32 | throttle request | `ai.c:627`, `:699`, `:804-819`, `:1327`, `:1373` | `ai.c:790`, `:806`, `:1422` |
| `obj+0x38` | f32 | brake request | `ai.c:633`, `:708`, `:713`, `:727`, `:1263`, `:1397`, `:1384`, `:827` | `ai.c:710`, `:827` |
| `obj+0x3c` | u16 | part-throttle hold timer | `ai.c:637` | `ai.c:829-830` |
| `obj+0x3e` | u8 | reverse flag | `ai.c:446`, `:828`, `:1380` | `ai.c:828` |
| `obj+0x40` | u8 | gear the model wants (`0xff` none) | `ai.c:1558`, `:1565` | gear reader |
| `obj+0x41` | u8 | shift flag set in states 3/4 | `ai.c:1557`, `:1564` | `ai.c:1557` |
| `obj+0x43` | s8 | corner/gap bucket: 1 = room within 25 m of brake need, 2 = too fast, 3/4/5 = slip/side veto | `ai.c:278`, `:316`, `:415`, `:420` (corner_speed); `ai.c:1342-1356` | `ai.c:317`, `:1300-1305`, `:2544` |
| `obj+0x44` | f32 | want-to-pass weight (1.0 on a committed follow) | `ai.c:1901` (`nearby_clear`), `:2154-2160` (`nearby_follow`), `:1833` (start 0) | `ai.c:392`, `:2558` |
| `obj+0x48..0x4f` | u8×8 | sector marks: ahead, ahead-left/right, alongside L/R, behind L/R | `ai.c:1960-2039` (`nearby_sectors`), `:1902-1903` | `ai.c:2387`, `:2532-2535`, `:2594` |
| `obj+0x51` | s8 | rival index to follow (`0xff` none) | `ai.c:1843`, `:2107`, `:2158` | `ai.c:394`, `:1294`, `:2138-2140` |
| `obj+0x52` | u8 | countdown lead (0x78 = 120 steps) | `ai.c:1832`, `:2617`, `:725`, `:1419` | `ai.c:716`, `:918`, `:1407` |
| `obj+0x54` | f32 | aim's lateral offset (metres) | `ai.c:2466`, `:982-1001` | `ai.c:982`, `:1000` |
| `obj+0x58` | f32 | left clearance (start 1000) | `ai.c:1839`, `:1907`, `:2023-2024` | `ai.c:942`, `:397` |
| `obj+0x5c` | f32 | right clearance (start 1000) | `ai.c:1840`, `:1908`, `:2032-2033` | `ai.c:944-945` |
| `obj+0x60` | f32 | gap to car ahead (start 1000) | `ai.c:1838`, `:1906` | `ai.c:2124` (pair bookkeeping) |
| `obj+0x64` | f32 | gap behind (start -1000) | `ai.c:1837`, `:1905` | `ai.c:2124` |
| `obj+0x68` | u16 | RNG seed / difficulty spread | `ai.c:1811-1815`, `:2414` | `ai.c:325`, `:2380` |
| `obj+0x6a` | u8 | extra brake need addend | `ai.c:1842` | `ai.c:391` |
| `obj+0x6b` | u8 | line-change cooldown (0xb4 = 180) | `ai.c:1040-1041`, `:1079-1080`, `:1819` | `ai.c:1040` |
| `obj+0xb8` | f32 | skill factor (1.0) | `ai.c:2909`, `player_style` `:2979` | `ai.c:2370`, `:2388` |
| `obj+0xbc` | f32 | speed factor (1.0) | `ai.c:2910`, `player_style` `:2981` | `ai.c:318` |
| `obj+0xc0` | f32 | style factor (1.0) | `ai.c:2908`, `player_style` `:2983` | `ai.c:2388` |
| `obj+0xe4` | u32 | session / conductor | start `ai.c:1809` | `ai.c:241`, `:387`, `:555`, `:847`, `:1450` |
| `obj+0xe8` | u32 | car (physics block) | start `ai.c:1809` | `ai.c:271`, `:442`, `:847` |
| `obj+0xec` | u32 | lines object | start `ai.c:1809` | `ai.c:272`, `:525`, `:847` |

`CAR_BLOCK_*` fields the AI touches (relative to `car + CAR_POSITION`,
`fields_car.h`): `CAR_BLOCK_DRIVING_CONTROL_MODE` (`0x466`, `ai.c:867`,
`:1006`, `:1252`), `CAR_BLOCK_PIT_LANE_STATE` (`0x467`, `ai.c:874`, `:893`,
`:1248`), `CAR_BLOCK_PLAYER` (`0x440`, `ai.c:883`), `CAR_BLOCK_HEADING`
(`ai.c:887-888`, `:1017`), `CAR_BLOCK_SPEED` (`ai.c:897`, `:1019`),
`CAR_BLOCK_COURSE_DISTANCE` (`ai.c:1058`, `:1159`), `CAR_BLOCK_THROTTLE_REQ`
(`ai.c:789-819`), `CAR_BLOCK_THROTTLE` (`ai.c:821`), `CAR_BLOCK_ENGINE_RPM`
(`ai.c:1505-1510`), `CAR_BLOCK_CLUTCH_STATE` (`ai.c:1032`, `:1503`),
`CAR_BLOCK_CLUTCH_REQ` (`ai.c:1467`, `:1504-1511`), `CAR_BLOCK_GEAR`
(`ai.c:657`, `:1390`), `CAR_BLOCK_VELOCITY`/`UNK_548`/`UNK_54C` (`ai.c:701-703`,
`:1120`), `CAR_BLOCK_YAW_RATE` (`ai.c:704`, `:1134`), `CAR_BLOCK_RATE`
(`ai.c:1149`, `:1154`), `CAR_BLOCK_UNK_484` (`ai.c:1181-1200`),
`CAR_BLOCK_FLAGS_4B1` (`ai.c:1332`, `:2340`), `CAR_BLOCK_UNK_4AF`
(`ai.c:1374`), `CAR_BLOCK_FINISH_DRIVE_STARTED` (`ai.c:2711`),
`CAR_BLOCK_PIT_SERVICE_COUNTDOWN` (`ai.c:1009`, `:1477`),
`CAR_BLOCK_ENGINE_BRAKE`/`CAR_ENGINE_TORQUE` (`ai.c:430-433`, `:661-667`).

Writers of the dynamic ones are the model itself (`corner_speed`,
`nearby_follow`, `lane_change`) plus `gt4_cars_nearby`; nobody else writes them
in `ai.c`. `obj+0x44/0x51/0x58/0x5c` are declared read-only for our layer in
`docs/AI-LAYER-STUDY.md:136-141`.

## A.3 Line following

Look-ahead distance comes from the profile, scaled by speed:

```c
/* func_00464E88: how far ahead to aim at this speed. */
static float aim_distance(uint32_t prof, float speed)
{
    float f;
    if (speed <= 0)
        return GT4_F32(prof + 0x1c);
    f = GT4_F32(prof + 0x18) * speed;
    if (1.0f <= f)
        return GT4_F32(prof + 0x20);
    return GT4_F32(prof + 0x1c) + f * (GT4_F32(prof + 0x20) - GT4_F32(prof + 0x1c));
}
```

(`ai.c:456-466`). The three terms `calm`, `lead`, `ahead` and the
`OU8(0x52)` countdown only add metres to that distance (`ai.c:890-921`):

```c
ahead = aim_distance(prof, GT4_F32(b + CAR_BLOCK_SPEED));
...
{
    uint32_t third = GT4_U32(session + 0xf89cu) / 3u; /* func_00358418 */
    int32_t lead =
        (int16_t)GT4_U16(session + GT4_U8(b + CAR_BLOCK_PLAYER) * 2u + 0xf878u) * 1000;
    int32_t a = (calm ? 5000 : 2000) - (int32_t)third + lead;
    if (a > 0)
        ahead = ahead + ((float)a * (calm ? 200.0f : 40.0f)) / (calm ? 5000.0f : 2000.0f);
}
if (OU8(0x52))
    ahead = ahead + (float)(int32_t)OU8(0x52) * K(0x3eaaaaaau);
```

`aim_point` (`ai.c:214`) walks the line at
`CAR_FIELD_COURSE_DISTANCE + ahead` and pushes `ahead` out by 1 m up to 9 times
until the aim is at least 5 m from the car (`ai.c:220-231`):

```c
for (int k = 0;;) {
    line_at(lines, index, from, &p[0], &p[1], &p[2],
            GT4_F32(car + CAR_FIELD_COURSE_DISTANCE) + ahead);
    x = p[0] - GT4_F32(car + CAR_POSITION);
    y = p[1] - GT4_F32(car + CAR_POSITION + 4);
    if (5.0f <= ps2_sqrt(x * x + y * y))
        break;
    if (k < 9)
        ahead = ahead + 1.0f;
    k++;
    if (!(k < 10))
        break;
}
```

`second_line` blends the aim toward `OU8(0x21)` (the line being left) at
`AI_SETTINGS+0x74` when `AI_SETTINGS+4 == 1` (`ai.c:470-489`):

```c
aim_point(lines, car, OU8(0x21), OU8(0x1d), &x2, &y2, ahead);
if (blend_rate && GT4_U8(AI_SETTINGS + 4) == 1) {
    float dx = *x - x2, dy = *y - y2, d = ps2_sqrt(dx * dx + dy * dy),
          step = GT4_F32(AI_SETTINGS + 0x74) * GT4_F32(car + CAR_DT);
    if (d < step)
        GT4_U32(obj + 0x2c) = 0;
    else {
        float v = OF(0x2c) - step / d;
        OF(0x2c) = v;
        if (v < 0)
            GT4_U32(obj + 0x2c) = 0;
    }
}
*x = *x + (x2 - *x) * OF(0x2c);
*y = *y + (y2 - *y) * OF(0x2c);
```

`lane_left`/`lane_right` are discrete (1 left, 6 middle, 2 right)
(`ai.c:2495-2513`):

```c
static int lane_left(uint32_t lines, int line)
{
    uint32_t t = GT4_U32(lines + 8);
    if (line == 1 && GT4_U32(t + 0x18))
        return 6;
    if (line == 1 || line == 6)
        return GT4_U32(t + 8) ? 2 : -1;
    return -1;
}
```

`gt4_ai_line_switch` (`ai.c:2475-2491`) either switches at once (`now`) or
blends via `OF(0x2c)`:

```c
int gt4_ai_line_switch(uint32_t obj, int line, int now)
{
    int got = line_pick(GT4_U32(obj + 0xec), (uint32_t)line);
    uint8_t old;
    if (got == -1)
        return 0;
    if (now) {
        line_set(obj, got);
        return 1;
    }
    OF(0x2c) = line == OU8(0x21) ? ONE_F - OF(0x2c) : ONE_F;
    old = OU8(0x1c);
    OU8(0x1c) = (uint8_t)got;
    OU8(0x21) = old;
    line_enter(obj);
    return 1;
}
```

## A.4 Speed and braking

`section_speed` (`ai.c:2312-2404`, original `func_004674F0`) is the authored
target speed of a section: tyre grip on the section's surface (front/rear split
by `prof+0x58`), corner radius and banking, the profile's skill/trim, capped by
top speed and floored at 20 km/h. The trim consumers are:

```c
skill = OF(0xb8);
base = GT4_F32(prof + 8);
trim = GT4_F32(prof + 4);
...
v = trim * f + base;
top = GT4_F32(params + 0xfd8);
if (top < v)
    return top;
if (v < K(0x40b1c71bu))
    return K(0x40b1c71bu);
return v;
```

(`ai.c:2370-2403`). `prof+0x04` multiplies, `prof+0x08` adds, `obj+0xb8` scales.

`corner_speed` (`ai.c:269-437`, original `func_00463EA8`) returns a 0..1 ratio
that multiplies the throttle at `ai.c:1373` (`OF(0x34) = OF(0x34) * ratio`). The
braking geometry is only computed when the car is over the section target:

```c
speed = GT4_F32(car + CAR_SPEED);
...
} else if (OU8(0x1f) && target < speed) {
    float trim = GT4_F32(prof), scale = OF(0xbc), dist2, reach;
    ...
```

(`ai.c:314-317`). Grip:

```c
uint32_t layout = gt4_car_layout(car), p = line_point(&l, s5), tp;
int tyre = GT4_U8(layout + 0xc), axle = GT4_U8(layout + 0x10) * 4;
...
g = GT4_F32(tp + 8 + (uint32_t)(surface * 4));
g = g * gt4_surface_factor(car, (uint8_t)surface);
g = g * gt4_curve_eval(gt4_ptr(tp + 0x1ac), ...);
g = g * GT4_F32(tp + 0x16c);
grip_cap = g * GT4_F32(params + 0xff4 + (uint32_t)axle);
```

(`ai.c:332-344`). Braking distance:

```c
float v0 = speed, v1 = target, k2 = GT4_F32(prof + 0x70), k3 = GT4_F32(prof + 0x74), a,
      b, g, lim;
...
a = k2 * v0 * v0 + 1.0f;
b = k2 * v1 * v1 + 1.0f;
g = grip_cap * K(0x411ccccc);
if (GT4_U8(p + 0x28) == 1)
    k3 = 0;
b = b + k3;
lim = GT4_F32(params + 0x101c);
a = a + k3;
a = 1.0f / (((g * (a + b)) * 0.5f) + ((g * (a + b)) * 0.5f));
if (lim < a)
    lim = a;
lim = lim * (1.0f - gt4_cosf(GT4_F32(p + 0x1c)));
need = 0.0f + ((v0 + v1) * (v0 - v1)) * lim;
```

(`ai.c:358-374`). `prof+0x00` (brake trim) then divides the need when >1
(`ai.c:378-384`):

```c
float f = (float)(int8_t)GT4_U8(line_point(&l, s5) + 1) * K(0x3c23d70au) + 1.0f;
if (f < K(0x3dcccccc))
    f = K(0x3dcccccc);
need = need * f;
if (1.0f < trim)
    need = need / trim;
```

`prof+0x6c` scales the returned ratio (so the throttle ceiling), blended with
the engine torque/brake ratio when under 1 (`ai.c:427-436`):

```c
float k = GT4_F32(prof + 0x6c);
if (k < 1.0f) {
    float tq = GT4_F32(car + CAR_ENGINE_TORQUE), eb = GT4_F32(car + CAR_ENGINE_BRAKE),
          sum = tq + eb;
    if (sum != 0)
        k = (k * tq + eb) / sum;
}
return result * k;
```

**Measured consequence:** on a flat-out field, the AI never brakes, so all of
this brake machinery is dead code. `docs/AI-DIFFICULTY-RESEARCH.md:584-597`
records `thr = 1.000` in 76/76 samples, `target < speed` in 0/76 samples, and
concludes "The AI is a full-throttle line-follower; pace is set by engine and
grip, not by its targets."

## A.5 The pass path in full

The pair pass is `gt4_cars_nearby` (`ai.c:2178-2236`). For every ordered pair it
computes frame offsets (`nearby_frame`, `ai.c:1921-1947`), sector marks
(`nearby_sectors`, `ai.c:1964-2040`), a lengthwise code
(`nearby_code`, `ai.c:2044-2074`), and the gap/closing along the course
(`nearby_ahead`, `ai.c:2078-2100`):

```c
static int nearby_ahead(uint32_t a, uint32_t b, float y, float *gap, float *closing)
{
    ...
    float len = GT4_F32(course + 0x14), sa = GT4_F32(a + 0x5a8), sb = GT4_F32(b + 0x5a8), d, rel;
    *gap = 0;
    *closing = 0;
    if (len * K(0x3f400000u) < sa && sb < len * K(0x3e800000u))
        d = (sb + len) - sa;
    else
        d = sb - sa;
    d = (d - PF(b, 4)) - PF(a, 0);
    if (d <= 0)
        return 0;
    rel = GT4_F32(b + 0x754) - GT4_F32(a + 0x754);
    if (d < K(0x41a00000u)) {
        float half = (PF(a, 8) + PF(b, 8)) * K(0x3f000000u);
        if (half < y || y < -half)
            return 0;
    }
    *gap = d;
    *closing = -rel;
    return 1;
}
```

`nearby_follow` (`ai.c:2131-2162`) is the decision point. Exact commit
conditions:

```c
static void nearby_follow(uint32_t a, uint32_t b, float gap, float closing)
{
    uint32_t obj = a + 0x14;
    int id, follow = -1;
    float w = 0;
    nearby_soonest(a, b, gap, closing);
    id = GT4_U8(b + 0x544);
    if ((int8_t)OU8(0x51) == id && K(0x40c00000u) < gap)
        nearby_forget(a, b);
    if ((int8_t)OU8(0x51) != id && 0 < closing && gap < K(0x40a00000u)) {
        w = K(0x40000000u);
        follow = id;
    } else if (K(0x40b1c71bu) < closing) {
        w = ONE_F;
    } else if (K(0x3ce38e37u) < closing && gap / closing < K(0x40a00000u)) {
        w = K(0x3f000000u);
    }
    if (w == 0) {
        if (gap < K(0x3f000000u))
            w = K(0x3d4ccccc);
        else if (gap < K(0x40800000u))
            w = K(0x3dccccccu);
    }
    if (OF(0x44) < w) {
        if (follow == -1) {
            OF(0x44) = w;
        } else {
            OU8(0x51) = (uint8_t)follow;
            OF(0x44) = ONE_F;
        }
    }
}
```

Constants: `0x40a00000 = 5.0` m, `0x40b1c71b = 5.5556` m/s, `0x3ce38e37 =
0.02778` m/s, `0x40c00000 = 6.0` m. So the specific commit is: **a rival not
already followed, closing > 0, gap < 5 m** → `obj+0x51 = rival`,
`obj+0x44 = 1.0`. A closing rate above 5.56 m/s sets `obj+0x44 = 1.0` without
recording the rival; a very gentle closing sets 0.5. Otherwise a sub-0.5 m gap
sets 0.05 and a sub-4 m gap sets 0.1.

`lane_change` (`ai.c:2520-2606`, original `func_00469AE8`) consumes it:

```c
if ((int16_t)GT4_U16(obj + 0x18) > 0)
    GT4_U16(obj + 0x18) = (uint16_t)(GT4_U16(obj + 0x18) - 1);
line = OU8(0x1c);
if (line == 4)
    return;
if (line == 3) {
    int squeezed;
    if ((int8_t)OU8(0x4b) && (int8_t)OU8(0x49))
        squeezed = 1;
    else
        squeezed = (int8_t)OU8(0x4c) && (int8_t)OU8(0x4a);
    if (squeezed) {
        if (GT4_F32(b + CAR_BLOCK_SPEED) < K(0x41055554u))
            GT4_U16(obj + 0x18) = (uint16_t)(GT4_U16(obj + 0x18) + 1);
        else
            OF(0x34) = OF(0x34) * K(0x3f000000u);
    }
    pass = 0;
}
switch ((int8_t)OU8(0x43)) {
case 1:
case 2:
case 5:
    pass = 0;
    break;
case 3:
case 4:
    if ((uint8_t)(line - 1) < 2)
        pass = -1;
    break;
default:
    break;
}
want = (int16_t)GT4_U16(obj + 0x18) > 0 ? 0 : OF(0x44);
if (0 < OF(0x2c))
    pass = 0;
if ((int8_t)GT4_U8(car + CAR_56A) == 1 && !OU8(0x6e) && pass == 1)
    pass = -1;
if (pass > 0 && 0 < want) {
    int l2 = lane_left(lines, line), r2 = lane_right(lines, line), to = -1, t;
    t = lane_left(lines, l2);
    if (!(t < 0))
        l2 = t;
    t = lane_right(lines, r2);
    if (!(t < 0))
        r2 = t;
    if (OU8(0x1f) == 1 && l2 >= 0)
        to = l2;
    else if (OU8(0x1f) == 2 && r2 >= 0)
        to = r2;
    else if (OU8(0x1f) != 1 && l2 >= 0 && (int8_t)OU8(0x43) != 3)
        to = l2;
    else if (r2 >= 0 && (int8_t)OU8(0x43) != 4)
        to = r2;
    if (to >= 0) {
        gt4_ai_line_switch(obj, to, 0);
        ...
        GT4_U16(obj + 0x18) = 180;
        if (replay_mode(car))
            driver_stats(car, 2, GT4_F32(b + CAR_BLOCK_SPEED));
        want = 0;
    }
}
OF(0x34) = OF(0x34) * (ONE_F - want);
if (!pass)
    return;
if (((int8_t)OU8(0x48) + (int8_t)OU8(0x4c)) + ((int8_t)OU8(0x4a) + (int8_t)OU8(0x49)) +
    (int8_t)OU8(0x4b))
    return;
if (OU8(0x1c) == 6)
    return;
{
    int from = OU8(0x1c);
    gt4_ai_line_switch(obj, 6, 0);
    ...
}
```

**Exact commit:** `pass > 0`, `want > 0` (i.e. `obj+0x18 == 0` and
`obj+0x44 > 0`), a target lane exists on the side the section kind allows
(`0x1f`: 1 = left, 2 = right), and the other lane is free (`(uint8_t)(line-1)
< 2` means current line is 1 or 2; `0x43` 3 vetoes left, 4 vetoes right). On
commit: `gt4_ai_line_switch(obj, to, 0)`, `obj+0x18 = 180`, and the throttle is
scaled by `1 - want` (`ai.c:2591`) — a committed pass lifts slightly while the
blend is in progress.

**The 180-frame hold:** `obj+0x18 = 180` (`ai.c:2585`) is decremented at
`ai.c:2525-2526`; while positive, `want` is forced to 0 (`ai.c:2558`), so no new
commit for 180 steps (3 s at 60 Hz). The passing lane itself is held by the
sector check at `ai.c:2594-2596`: while any of `0x48/0x49/0x4a/0x4b/0x4c` is
set it returns without going back to line 6; once no sector is marked and the
current line is not 6, it switches back to line 6 (`ai.c:2597-2605`).

**What cancels a pass:** `obj+0x43` in {1, 2, 5} sets `pass = 0`; `obj+0x43` in
{3, 4} on the committed lane sets `pass = -1` (return-to-middle); a positive
line blend `OF(0x2c)` sets `pass = 0`; mode 1 without `obj+0x6e` sets
`pass = -1`; `obj+0x51` is forgotten when the gap grows past 6 m
(`ai.c:2138-2139`); `obj+0x44` itself is recomputed every frame by
`gt4_cars_nearby` from the live gap/closing, so losing the closing rate drops
it to 0. The 180 timer is **not** cancelled by losing the rival; it simply
decrements to 0.

## A.6 Authored difficulty — the profile row

`gt4_ai_profile_init` (`ai.c:2836-2912`) is the only writer of the authored
row into the per-car profile:

```c
void gt4_ai_profile_init(uint32_t obj, uint32_t n, uint32_t mode)
{
    uint32_t cond = GT4_U32(obj + 0xe4), row, prof = profile(obj), a3 = prof + 0x24, v;
    ...
    row = GT4_U32(GT4_U32(cond + CONDUCTOR_FIELD_COURSE_U) + (n < 4 ? n : 0) * 4 + 0xa0);
    if (!row)
        row = 0x00623dc0u + ((mode == 2 || mode == 3) ? 0x40u : 0);
```

(`ai.c:2836-2845`). The row is per class `n` from `COURSE+0xA0+n*4`; if the
course provides none, the built-in tables are `0x00623DC0` (modes 0/1) and
`0x00623DC0+0x40 = 0x00623E00` (modes 2/3). `profile(obj)` is per car:
`session + 0x10024 + CAR_PLAYER*4` (`ai.c:239-242`).

Byte → field mapping, all from `ai.c:2846-2907`:

| row byte | profile field | formula | meaning |
|---|---|---|---|
| `row[0]` | `prof+0x00` | `row[0]*0.01 * GT4_F32(0x00623f44)` (`:2851`, `:2862`) | **brake trim** |
| `row[1]` | `prof+0x04` | `row[1]*0.01` (`:2853`) | **target-speed trim** |
| `row[2]` | `prof+0x08` | `(row[2]-100)*0.2778` (`:2854`) | **target-speed addend (m/s)** |
| `row[3]` | `prof+0x0c` | `row[3]*5*0.01` (`:2846`) | **steer gain** |
| `row[4]` | `prof+0x10` | `row[4]*0.01` (`:2855`) | over-speed throttle cut |
| `row[5]` | `prof+0x14` | `row[5]*0.01` (`:2856`) | over-speed brake add |
| `row[6]` | `prof+0x18` | `1/(row[6]*2*0.2778)` (`:2850`) | look-ahead scale |
| `row[7]` | `prof+0x1c` | `row[7]` (`:2847`) | min aim distance |
| `row[8]` | `prof+0x20` | `row[8]` (`:2848`) | max aim distance |
| `row[0xe]` | `prof+0x58` | `row[0xe]*0.01` (`:2857`) | **front/rear grip balance** |
| `row[0xf]` | `prof+0x5c` | `row[0xf]*0.2778` (`:2858`) | corner-exit target add |
| `row[0x10]` | `prof+0x60` | `row[0x10]*10*0.017453` (`:2859`) | **steer rate** |
| `row[0x11]` | `prof+0x68` | `row[0x11]*10` (`:2860`) | seconds before exit bonus |
| `row[0x12]` | `prof+0x64` | `row[0x12]*0.2778` (`:2861`) | pit/cruise speed |
| `row[0x13]` | `a3+0xc..0x1f` | bit fields (`:2863-2883`) | style gates |
| `row[0x18]` | `a3+0x2c` | `row[0x18]*0.01` unless 100/0 (`:2887-2888`) | style factor |
| `row[0x1c]`,`row[0x1d]` | `prof+0x78/+0x7c/+0x80` | `row[0x1c]*0.017453`, `row[0x1d]*0.2778` (`:2892-2896`) | corner-exit bonus |
| `row[0x20..0x22]` | `prof+0xa8..` | `c/100` when `row[0x1b]==0x20` (`:2902-2907`) | per-surface grip |

**Two authored rows, read from the shipped executable.** The tables live in
`CORE.GT4`, segment 3 (`CORE.GT4.manifest.json`: target `0x617A80`, size
`0xBE37C`). The SHA-256 of that segment matches the file slice at offset
`0x517B50`, so `file = vaddr - 0x0FFF30`. The row bytes are:

```
0x00623DC0 (modes 0/1):
 +00 82 61 64 28 64 00 37 03 19 64 00 00 00 1e 64 00
 +10 09 00 50 55 64 96 00 64 32 3f 06 20 00 00 00 00
0x00623E00 (modes 2/3):
 +00 64 64 64 28 64 00 3c 02 1e ff 0a 00 00 00 64 00
 +10 09 00 50 55 46 e6 00 be 32 3f 06 20 00 00 00 00
```

Decoded (indices are decimal):

| field | row `0x623DC0` | row `0x623E00` |
|---|---|---|
| brake trim `prof+0x00` | `130*0.01` = 1.30 × `0x623F44` | `100*0.01` = 1.00 × `0x623F44` |
| target trim `prof+0x04` | 0.97 | 1.00 |
| base `prof+0x08` | 0.00 | 0.00 |
| steer gain `prof+0x0c` | 2.00 | 2.00 |
| steer rate `prof+0x60` | 1.5708 rad/s | 1.5708 rad/s |
| grip balance `prof+0x58` | 1.00 | 1.00 |
| min/max aim | 3 / 25 m | 2 / 30 m |
| aim scale `prof+0x18` | 0.0327 | 0.0300 |
| pit cruise `prof+0x64` | 22.22 m/s | 22.22 m/s |
| exit bonus | off (`row[0x1d]=0`) | off (`row[0x1d]=0`) |

`GT4_F32(0x00623f44)` is the runtime word at `AI_SETTINGS+0xF4`; it is
`memset` to 0 then loaded from source byte `0x46` (`ai.c:2822`), documented as
1.0 (`docs/AI-DIFFICULTY-RESEARCH.md:462`). The **measured course row** for
Tsukuba/Ka is different from the fallback because the course supplies its own
row: brake trim **1.10**, base **0.00**, look-ahead scale **0.02566**, min/max
aim **3/25 m**, steer rate **1.5708 rad/s**, pit cruise **22.19 m/s**,
throttle ceiling **1.00**, exit bonus **+0x78=1, +0x7c=0.1745, +0x80=8.333**
(`docs/AI-DIFFICULTY-RESEARCH.md:551-571`).

Which row a specific course uses is **unknown — needs measurement**: log the
pointer returned by `GT4_U32(cond + 0xcbd8u) + 0xa0 + n*4` at race open, or the
`row` in `gt4_ai_profile_init`.

## A.7 AI_SETTINGS — every field used, default, effect

`AI_SETTINGS` is the global `0x00623E50`, loaded once per car init from
`D_00623FB8` by `gt4_ai_settings_load` (`ai.c:2754-2830`, `init.c:629`):

```c
void gt4_ai_settings_load(uint32_t dst, uint32_t src)
{
#define SB(o) ((float)(int32_t)GT4_U8(src + (o)))
    ...
    memset(gt4_ptr(dst), 0, 0x164);
```

(`ai.c:2754-2759`).

| field | default | consumer | effect |
|---|---|---|---|
| `+0` | 0 | `ai.c:788` | throttle routing: 1 = 2nd-order spring, 0 = 1-unit/s ramp in states 1..2 |
| `+2` | 1 | `ai.c:1085` | steering mode: 0/1 direct `steer_to` with `prof+0x60`; ≥2 full PID, no rate limit |
| `+4` | 1 | `ai.c:475` | second-line blend mode: 1 = decay at `+0x74`/s |
| `+5` | 7 | `ai.c:927` | aim-offset bitmask (bit0 line offset, bit1 slip offset, bit2 off-track nudge) |
| `+8` | 1 | `ai.c:966` | slip-based aim cap: 1 = cap falls `hi→lo` with `abs(car+0x58c)` |
| `+9` | 1 | `ai.c:2386` | obstruction trim via `+0x90` |
| `+0xa` | 0 | `ai.c:2375` | skill-curve trim gate |
| `+0xb` | 0 | `ai.c:322` | corner-trim curve gate |
| `+0x10` | 15.0 | `ai.c:1150` | PID slip P |
| `+0x14` | 20.0 | `ai.c:1157` | PID slip P while growing |
| `+0x18` | 8.0 | `ai.c:1172` | PID heading P |
| `+0x1c` | 0.2 | `ai.c:1176` | PID lateral P |
| `+0x20` | 0.0 | `ai.c:1180` | PID heading P (second) |
| `+0x24` | 10.0 | `ai.c:790` | throttle spring stiffness |
| `+0x2c` | 5.0 | `ai.c:1181` | PID yaw-rate damping |
| `+0x30`,`+0x34`,`+0x38`,`+0x3c`,`+0x40` | 0, 3, 4, 0.1, 0 | `ai.c:1149-1179` | PID D terms |
| `+0x44` | 2.0 | `ai.c:791` | throttle spring damping |
| `+0x5c` | 1.0 | `ai.c:1165-1168` | lateral-error clamp (m) |
| `+0x74` | 2.0 | `ai.c:477` | second-line blend fall rate |
| `+0x78` | 0.1 | `ai.c:934-935` | static aim offset (m) ordinary sections |
| `+0x7c` | 1.0 | `ai.c:934-935` | static aim offset (m) line indexes 3/4 |
| `+0x80` | 4.0 | `ai.c:982` | aim-offset slew rate (m/s) |
| `+0x84` | 0.5 | `ai.c:965` | absolute aim-offset cap (m) |
| `+0x88` | 0.5 | `ai.c:971` | slip cap low knee |
| `+0x8c` | 0.8 | `ai.c:967` | slip cap high knee |
| `+0x90` | 0.05 | `ai.c:2389` | fraction of target lost when obstructed |
| `+0x74`/`+0xac`/`+0xb8`/`+0xdc`/`+0xe8` | curves | `ai.c:323-324`, `:2378-2379` | trim curves |
| `+0xf4` | 1.0 | `ai.c:2862` | multiplier on the brake trim row byte |

The aim-offset block that consumes `+5/+8/+0x78/+0x7c/+0x80/+0x84/+0x88/+0x8c`
is `ai.c:927-1002`; the runtime trace prints them at `ai.c:854-865`.

## A.8 Where GT4's AI is blind or simplistic

All of these are code facts, not opinions.

1. **One car, ahead only.** Pace is influenced by the single nearest rival
   `obj+0x51`; the model reads only that one speed (`ai.c:1294-1313`):
   ```c
   int8_t rival = (int8_t)OU8(0x51);
   ...
   if (rival != -1 && (int16_t)GT4_U16(obj + 0x18) < 0x78) {
       float v = gt4_phantom_rival_speed(session, (int)rival, car);
       ...
       if (v < target)
           target = v;
   }
   ```
   There is no multi-car plan; `gt4_cars_nearby` writes sectors but the pace
   path reads only `0x51`.

2. **No prediction.** `nearby_ahead` uses current course distance and the
   current distance derivative only (`ai.c:2081-2098`). There is no trajectory
   projection or time-to-collision.

3. **No pace learning / history.** Nothing in `ai.c` stores lap times or
   updates from results; target speed comes from static `section_speed`
   (`ai.c:2408-2432`) and the authored profile row.

4. **No multi-corner setup.** `lane_change` chooses for the current section
   kind `obj+0x1f` only and remembers for 180 steps (`ai.c:2571-2585`).

5. **Cannot start a pass from further than 5 m.** `nearby_follow` needs
   `gap < 5.0 m` and `closing > 0` to record a rival (`ai.c:2140-2142`).

6. **No defence unless already in lane 3.** `lane_change` only reacts to a
   squeeze when `line == 3` and `0x4b/0x49` or `0x4c/0x4a` are set
   (`ai.c:2530-2543`); there is no "cover the inside before turn-in" for a car
   behind on line 6.

7. **Discrete lanes, small offset.** Lanes are 1/6/2 (`ai.c:2495-2513`) plus a
   capped aim offset of ≤0.5 m (`ai.c:964-980`); no continuous lateral choice.

8. **Braking only reacts, never plans.** `corner_speed` computes `need` only
   when `target < speed` (`ai.c:317`); on a flat-out field that branch never
   runs (`docs/AI-DIFFICULTY-RESEARCH.md:590-597`).

9. **Traffic braking is a flat fudge.** When a rival is set it adds 10 m, and
   8 m more if the rival's `obj+0x58 > 0` (`ai.c:391-399`); no measured
   stopping distance against the rival.

10. **Limited perception range.** Sector codes stop at 50 m
    (`ai.c:2047-2048`), pair frames at 100 m (`ai.c:1933`), and the follow
    commit at 5 m. Nothing sees the next corner's traffic.

11. **No start/launch strategy.** Case 0 is simply full throttle
    (`ai.c:1325-1328`).

12. **No mistake model.** Every output is deterministic from the row except
    the `obj+0x68` RNG used for spread (`ai.c:325`, `:2414`).

---

# PART B — our layer, as it stands today

## B.1 Files and symbols

| piece | where |
|---|---|
| feature inventory (not code) | `docs/AI-DIFFICULTY-FEATURES.md:1-84` |
| awareness/decision layer | `src/core/physics/ai_decision.c` (352 lines) |
| awareness table type | `src/core/physics/race_run.h:92-122` |
| awareness builder | `ai_decision.c:178-312` (`gt4_race_run_ai_aware`) |
| profile difficulty writes | `race_run.c:1431-1533` |
| planner (pace → target/brake trims) | `race_game_hud.inc:984-1139` (`lab_ai_plans`), `race_run.c:1557-1567` |
| pass execution through profile | `race_run.c:1470-1483` (the `r->ai_pass[id]` branch), setter `:1569-1576` |
| lateral-steering apply | `ai_decision.c:318-352` (`gt4_race_run_ai_apply_lateral`) |
| whitelist doc | `docs/AI-LAYER-STUDY.md:120-145` |

The difficulty write set is five profile fields:

```c
/* AI difficulty, the five profile fields measured in
   docs/AI-DIFFICULTY-RESEARCH.md: +0x6c throttle ceiling, +0x00 brake
   trim, +0x60 steer rate, +0x0c steer gain, +0x04 corner speed. */
enum { AI_DIFF_FIELDS = 5 };
static const uint32_t ai_diff_offset[AI_DIFF_FIELDS] = {0x6c, 0x00, 0x60, 0x0c, 0x04};
```

(`race_run.c:1431-1435`). The per-mode multipliers are `race_run.c:1436-1443`.

The awareness table is built once per lab frame:

```c
int gt4_race_run_ai_aware(gt4_race_run *r, gt4_ai_awareness *out, int aggression)
{
    ...
    n = gt4_race_run_cars(r) + gt4_race_run_phantom_count(r);
    ...
    loop single pass: x, z, speed, heading, dist, line, lateral, radius/grip
    gt4_race_run_ai_predict(out);
    /* The single pair pass: n*(n-1)/2. No allocation, no per-kind loops. */
    for (int i = 0; i < n; i++) { for (int j = i + 1; j < n; j++) { ... }
```

(`ai_decision.c:178-312`). The lab calls it at `race_game_hud.inc:1155`
(`gt4_race_run_ai_aware(g->run, &g_lab_aware, g->lab_aggression);`).

The planner runs at `race_game_hud.inc:984`, twice a second and every frame
while a plan is live (`race_game_hud.inc:1073-1079`). It compares projected lap
pace and, if a faster car is within 40 m and the decision is OVERTAKE/FOLLOW,
plans over two corners (`race_game_hud.inc:1112-1129`):

```c
if (!plan_active[id] && target >= 0 && target < g_lab_aware.n) {
    delta = avg - (lap3[target][0] > 0.f ? lap3[target][0] : inst[target]);
    if (delta < -.15f && gap < 40.f &&
        (c->decision == GT4_AI_OVERTAKE || c->decision == GT4_AI_FOLLOW)) {
        ...
        plan_corners[id] = 2;
        ...
        plan_tmul[id] = 1.f + fminf(.06f, -delta * .06f);
        plan_badd[id] = fminf(.03f, -delta * .03f);
        gt4_race_run_set_ai_plan(g->run, id, 1, plan_tmul[id], plan_badd[id]);
```

The plan is written through the same two profile fields
(`race_run.c:1485-1490`):

```c
if (r->ai_plan_active[id]) {
    /* planner: whitelisted target speed (+0x04) and brake trim (+0x00) */
    if (k == 4)
        want = r->ai_diff_base[id][k] * m[k] * extra * r->ai_plan_tmul[id];
    else if (k == 1)
        want = r->ai_diff_base[id][k] * m[k] * extra + r->ai_plan_badd[id];
}
```

The pass branch is still present but **dead** (no caller sets `ai_pass`; see
B.3). The lateral apply is **dead** too: `grep` finds only its definition and
header declaration (the call was removed in `71b0816`).

## B.2 Each piece: what it computes, where it hooks, does GT4 already do it?

| our piece | what it computes | hook | GT4 already? |
|---|---|---|---|
| five profile fields (`race_run.c:1435`) | scales GT4's authored brake/target/steer-gain/steer-rate/throttle fields by mode | writes the profile row after every frame (`race_run.c:3720`) | Yes — same fields; we only re-scale. **WRAPS** |
| awareness positions (`ai_decision.c:194-228`) | x/z/speed/heading/dist/line/lateral/radius from each car | lab HUD (`race_game_hud.inc:1155`) | Yes — `gt4_cars_nearby` (`ai.c:2178`) and `nearby_frame` (`ai.c:1921`). **DUPLICATE** |
| `ai_predict` (`ai_decision.c:49-85`) | 1.5–3 s forward from speed + line curvature | awareness only (no actuation) | GT4: no prediction (A.8.2). **MISSING IN GT4** (but unused) |
| clearance read (`ai_decision.c:270-285`) | left/right room from pairwise geometry | awareness only | Yes — sectors `0x48..0x4f`, `0x58/0x5c` (`ai.c:1964-2040`). **DUPLICATE** |
| `ai_choose_lateral` (`ai_decision.c:88-99`) | continuous offset toward the roomier side | feeds `lateral_cmd`; no actuation today | Partly — GT4 discrete lanes + ≤0.5 m aim offset (`ai.c:2495-2513`, `:964-980`). **DUPLICATE** |
| `ai_decide` (`ai_decision.c:103-176`) | CRUISE/FOLLOW/OVERTAKE/DEFEND/ABORT/LET_LAPPED_BY | decision strings and planner trigger | Yes — `nearby_follow` + `lane_change` (`ai.c:2131`, `:2520`). **DUPLICATE** |
| `ai_apply_lateral` (`ai_decision.c:318-352`) | writes `obj+0x30` steering | **no caller** | **CONFLICT** with GT4's own steering/aim (`ai.c:1191`) |
| planner (`race_game_hud.inc:984`) | lap-time delta → target multiplier and brake add | `prof+0x04`, `prof+0x00` | GT4: no pace learning/multi-corner plan. **MISSING IN GT4** |
| pass branch (`race_run.c:1470`) | +8% target/throttle, +10% brake on `ai_pass==1`; +5% brake/gain on defend | `prof+0x04/+0x6c` and `+0x00/+0x0c` | Yes — GT4 commits its own pass (`ai.c:2140-2142`, `:2563-2585`). **DUPLICATE** (and dead) |

## B.3 Everything we write to the guest, and whitelist status

| write | value | when | whitelist? (`AI-LAYER-STUDY.md:120-145`) |
|---|---|---|---|
| `prof+0x6c` | `base * m[0]` (EASY .86, MED .97, HARD 1.00, RUTH 1.02) | `ai_diff_apply`, every frame end (`race_run.c:3720`) | **yes** (`:131`) |
| `prof+0x00` | `base * m[1]` (.90/1.02/1.12/1.35) + planner `≤0.03` | same | **yes** (`:127`) |
| `prof+0x60` | `base * m[2]` (.65/.88/1.15/1.22) | same | **yes** (`:130`) |
| `prof+0x0c` | `base * m[3]` (.85/.95/1.10/1.14) | same | **yes** (`:129`) |
| `prof+0x04` | `base * m[4]` (.96/1.00/1.03/1.15) × `plan_tmul` (1..1.06) | same | **yes** (`:128`) |
| `car+0x56A` (`CAR_FIELD_DRIVING_CONTROL_MODE`) | officials' mode, lab only | per frame when `ai_lab_drive` (`race_run.c:3478`) | not a profile field; lab only |
| `obj+0x30` steering | `cur + atan2(lateral, look)` clamped | **no caller** (dead since `71b0816`) | **NO** (`:143`) |
| `ai_pass` +8%/+5% branch | profile mul/add | **no caller** (`set_ai_pass` never called) | yes, but dead |

`set_ai_pass` is declared (`race_run.h:238`) and defined (`race_run.c:1569`),
but a repo-wide `grep` finds no call. `gt4_race_run_ai_apply_lateral` is
declared (`race_run.h:156`) and defined (`ai_decision.c:318`), but a repo-wide
`grep` finds no call. Both are dead paths.

The planner is real and committed (`5a8b319`), but it writes only `prof+0x04`
and `prof+0x00`. Where the AI never lifts, those are the two fields measured
inert (`docs/AI-DIFFICULTY-RESEARCH.md:604-607`): +1.0 m/s of target and a 27%
brake-trim change produced "byte-identical" pace. The lab trace at
`docs/AI-LAYER-STUDY.md:184-196` shows a swap, but the doc also says "The
physical lane move still comes from GT4's own `nearby_follow` ->
`lane_change`."

---

# PART C — comparison table

| capability | GT4 has it? (evidence) | our layer | verdict | action |
|---|---|---|---|---|
| line following / aim point | Yes: `ai.c:845`, `:922`, `:214-236` | none direct; dead lateral apply | DUPLICATE | delete `ai_apply_lateral` |
| speed-scaled look-ahead | Yes: `aim_distance` `ai.c:457-466`, `:903` | `ai_look_ahead` `ai_decision.c:38-44` | DUPLICATE | delete |
| rival prediction 1.5–3 s | No (A.8.2) | `ai_predict` `ai_decision.c:49-85` | MISSING IN GT4 | keep only if it drives a real write |
| full-grid pair pass | Yes: `gt4_cars_nearby` `ai.c:2178-2236` | `ai_aware` pair loop `ai_decision.c:231-287` | DUPLICATE | delete or use for logging only |
| gap / want-to-pass / corner bucket | Yes: `obj+0x43` `ai.c:278-420`, `obj+0x44` `ai.c:2131-2162` | reads them in `ai_decision.c:213-227`, `:293-308` | DUPLICATE | delete the decision copy |
| alongside / clearance | Yes: `0x48..0x4f`, `0x58/0x5c` `ai.c:1960-2040` | `clear_l/clear_r` `ai_decision.c:270-285` | DUPLICATE | delete |
| overtake decision | Yes: `nearby_follow` `ai.c:2131`, `lane_change` `ai.c:2520` | `ai_decide` OVERTAKE `ai_decision.c:130-139` | DUPLICATE | delete |
| side choice by clearance | Yes: lane choice by `0x1f` + free lanes `ai.c:2571-2578` | `choose_lateral` `ai_decision.c:88-99` | DUPLICATE | delete |
| continuous lateral offset | Partly: aim offset cap ≤0.5 m `ai.c:964-980` | `lateral_cmd` / `obj+0x30` write | CONFLICT | delete (dead already) |
| commit before the braking zone | No: commit only <5 m (`ai.c:2140-2142`) | planner triggers at gap<40 m but writes only trims | MISSING IN GT4 | keep, but actuate |
| abort / back out | Partly: forget >6 m `ai.c:2138`, `0x43` vetoes `ai.c:2544-2557` | ABORT `ai_decision.c:136-139` | DUPLICATE | delete |
| late braking / planned brake point | Partly: `corner_speed` only if `target<speed` `ai.c:317`; inert on flat field | planner `prof+0x00` add; dead +8% pass | WRAPS | keep the trim, drop the dead extra |
| computed corner speed | Yes: `section_speed` `ai.c:2312-2404` | none (we only scale the row) | DUPLICATE | none |
| defence / cover the inside | No for a car behind on line 6 (`ai.c:2530-2543`) | DEFEND `ai_decision.c:145-150`; actuation dead | MISSING IN GT4 | keep decision, actuate via lanes |
| pace learning | No (A.8.3) | planner lap-time delta `race_game_hud.inc:1027-1135` | MISSING IN GT4 | keep; it is our only new idea |
| multi-corner setup | No (A.8.4) | `plan_corners=2` `race_game_hud.inc:1119` | MISSING IN GT4 | keep |
| authored difficulty row | Yes: `gt4_ai_profile_init` `ai.c:2836-2912` | five-field scaling `race_run.c:1435` | WRAPS | keep |
| external steering write | GT4 owns steering `ai.c:1191-1200` | `obj+0x30` `ai_decision.c:348` | CONFLICT | delete (dead) |
| steer-rate / steer-gain difficulty | Yes: `prof+0x60/+0x0c` `ai.c:590`, `:1135` | `race_run.c:1435` | WRAPS | keep |

---

# PART D — the smallest layer that makes a faster car decide and complete a pass

## D.1 What the measurement says

A pass cannot be forced by target-speed fields on a flat-out field. GT4's own
commit is:

```
nearby_follow: obj+0x51 != id && 0 < closing && gap < 5.0 m  ->  want-to-pass = 1
lane_change:   pass > 0 && want > 0 && a lane exists          ->  line switch, obj+0x18 = 180
```

(`ai.c:2140-2142`, `ai.c:2563-2585`). The pace fields that matter for closing
are engine/grip, not `+0x04`/`+0x00` (measured inert,
`docs/AI-DIFFICULTY-RESEARCH.md:604-607`); the only field with a measured pace
delta is `prof+0x6c`, and it is **downward only** (`:607-611`). So the smallest
honest layer is:

1. Make the **target car slower**, not the hero faster: `target.prof+0x6c =
   base * 0.94` for a bounded window (measured to bite).
2. Let the hero close; GT4's own `nearby_follow`/`lane_change` then commits.
3. Touch nothing else.

## D.2 The layer

**Inputs read (no writes):**

- `obj+0x44` (want-to-pass), `obj+0x51` (rival), `obj+0x43` (corner bucket)
  from the live model.
- `CAR_FIELD_COURSE_DISTANCE` and `CAR_SPEED` for both cars (`fields_car.h:94`,
  `car.h:75`) for the gap/closing.
- our own lap-time average per car (`race_game_hud.inc:1027-1068`).

**Decision:**

- If `gap < 40 m`, our average lap is faster by `> 0.15 s`, and the decision is
  overtake/follow, mark the target as "slow this one" for two corners.
- Write only `target.prof+0x6c` (throttle ceiling) down by a bounded factor
  (0.94 for the measured bite), or if the hero must stay stock, write nothing
  and let the natural pace do it.

**Whitelisted writes:** `prof+0x6c` on the car being passed (and, if a
braking-zone assist is required, `prof+0x04`/`prof+0x00` on the hero). Nothing
else. `obj+0x30`, `obj+0x44`, `obj+0x51`, `obj+0x58/0x5c`, `obj+0x18` are
read-only per `docs/AI-LAYER-STUDY.md:136-145`.

**Cancel conditions:**

- `obj+0x44` returns to 0 or `obj+0x51` forgets the rival (gap > 6 m,
  `ai.c:2138-2139`).
- `obj+0x18 > 0` — GT4 has committed; restore the target's `prof+0x6c` and let
  `lane_change` own the move.
- the target changes (a new `ahead_id`) or the position changes.
- two corners elapsed or the 8 s expiry (`race_game_hud.inc:1119`, `:1122`).

## D.3 What to delete to get there

- `gt4_race_run_ai_apply_lateral` and its `obj+0x30` write
  (`ai_decision.c:318-352`, `race_run.h:156`) — dead, not whitelisted.
- `gt4_race_run_ai_choose_lateral` (`ai_decision.c:88-99`) — duplicate of
  GT4's lane choice.
- the `ai_decide` decision copy (`ai_decision.c:103-176`) except the
  overtake/follow trigger the planner reads.
- `ai_predict` and the `clear_l/clear_r` pair geometry
  (`ai_decision.c:49-99`, `:270-285`) unless kept strictly for the lab overlay.
- the dead `ai_pass` branch (`race_run.c:1470-1483`) and its setter
  (`race_run.c:1569-1576`) — the pass comes from GT4's `lane_change`, not from
  an extra profile multiplier.
- the +8% / +5% pass multipliers; the planner's `prof+0x04`/`prof+0x00` writes
  may stay as a WRAPS trim, but they must not be sold as the reason the car
  passes.

Keep: the five-field difficulty write (`race_run.c:1435`) as the WRAPS layer,
and the planner's pace measurement as the MISSING-IN-GT4 input — but move its
actuation to `prof+0x6c` on the car being passed, which is the only pace field
with a measured delta.

### D.3 status — what was actually deleted at `5a8b319` + this change

- Deleted `gt4_race_run_ai_apply_lateral`, its `obj+0x30` write and header
  declaration.
- Deleted `gt4_race_run_ai_choose_lateral`; `lateral_cmd`/`applied_lateral`
  removed from the awareness row.
- `ai_decide` is now overlay-only: the planner reads its OVERTAKE/FOLLOW
  trigger, and nothing in the race step calls it. `ai_predict` and
  `clear_l/clear_r` are used only by the lab HUD and that trigger; no race
  path reads them.
- Deleted the `ai_pass` branch, its setter and the +8% / +5% multipliers.
- Deleted the planner's `prof+0x04` / `prof+0x00` writes; the planner now only
  measures pace, chooses a side and logs. No normal path writes `prof+0x6c`.
  The 0.94 ceiling slow exists only as a test-harness idea and is not shipped.
- Added `--ai-lab-commit-m <f>`: lab-only scale of the `nearby_follow` 5.0 m
  distance gate (`ai.c:2147`), default 5.0, `0` restores the original.

## D.4 Speed/difficulty commit window (implemented)

The fixed scalar is replaced by a per-car window computed in
`nearby_follow` (`ai.c:2208`):

```
commit_m = clamp(car_speed_mps * k_mode, 3.0, 18.0)
```

`car_speed_mps` is `GT4_F32(car + CAR_SPEED)` (the same field the model
reads). `k`: RUTHLESS 0.55, HARD 0.45, MEDIUM 0.35, EASY 0.25, VANILLA 0
(stock 5.0 gate). `--ai-lab-commit-m <f>` is a manual test override; `0`
forces the stock 5.0 m gate and no scaling.

The hero stays RUTHLESS; the field mode supplies k for the other cars.
Equal field, one-make R34, Tsukuba, 60 s:

| field mode | k | window at v=22.2 | swaps | contact | lane switches | commits | mean commit gap |
|---|---|---|---|---|---|---|---|
| RUTHLESS | 0.55 | 12.2 m | 4 | 0 | 65 | 4 | 21.6 m |
| HARD | 0.45 | 10.0 m | 0 | 0 | 58 | 4 | 20.8 m |
| MEDIUM | 0.35 | 7.7 m | 0 | 0 | 58 | 4 | 20.8 m |
| EASY | 0.25 | 5.5 m | 0 | 0 | 56 | 2 | 21.5 m |

Examples:

```
ai pass: car=2 rival=1 gap=19.8 v=22.2 window=12.2 k=0.55
ai lab swap: t=48.9 car=4 passed=0 from=4 to=5
ai lab swap: t=48.9 car=5 passed=1 from=5 to=4
```

The commit gap can exceed the window because `lane_change` can also commit
from GT4's own line/sector state; the window is the `nearby_follow` gate, not
the only commit path. Contact is a hard abort: when contact follows a
committed pass, `obj+0x44` and `obj+0x51` are cleared, `ai pass abort` is
logged, and a 120-frame block prevents re-commit. No contact occurred in the
four runs above, so the abort path was not exercised.

Stock check: `--ai-lab-commit-m 0` and manual `5` both produced 2 swaps, 63
lane switches, and order `[1,2,4,3,5,0]`. Vanilla A/B: 0 differing pixels, 0
lab lines.

## D.5 Guest intent write + speed-derived window (measured)

**Speed field is wrong.** `CAR_SPEED` (`0x640`, `car+0x53c`) stays ~18–22 m/s
all race and does not match motion. The lab now derives speed from the car's
own `progress` over four frames (`ai speed: ... raw=18.17 mps=23.62`) and
uses that derived value everywhere. A Tsukuba lap cannot be done at the raw
value.

The window is now `clamp(v_derived * t_mode, 8, 60)` with t_mode
RUTHLESS 1.10, HARD 0.90, MEDIUM 0.70, EASY 0.50, VANILLA 0. The intent
requires `closing > 0 AND gap < window`; it writes `obj+0x51` and
`obj+0x44=1.0`, holds 120 frames, clears on swap/rival/gap*1.6/contact.

Hero RUTHLESS vs field mode, one-make R34, Tsukuba, 60 s:

| field | swaps | contact | intents set | commits | lane | mean commit gap | speed used |
|---|---|---|---|---|---|---|---|
| VANILLA | 0 | 0 | 0 | 4 | 65 | 20.8 m | 23.62 m/s |
| EASY | 0 | 0 | 13 | 7 | 74 | 21.4 m | 19.98 m/s |
| MEDIUM | 0 | 0 | 10 | 6 | 77 | 21.1 m | 25.63 m/s |
| HARD | 0 | 0 | 16 | 9 | 68 | 21.0 m | 13.11 m/s |
| RUTHLESS | 2 | 0 | 13 | 8 | 91 | 20.8 m | 19.20 m/s |

Examples:

```
ai gap: car=0 ahead=5 gap=9.6 closing=-1.86
ai speed: car=0 field=0x1cffba8 raw=18.17 mps=23.62 abs=18.17 vel=18.26
ai intent: car=3 rival=2 gap=20.8 window=24.6 state=set
ai intent: car=0 rival=5 gap=21.0 window=39.5 state=set
ai pass: car=2 rival=1 gap=22.0 v=46.9 window=23.4 t=0.50
ai lab swap: t=40.4 car=4 passed=0 from=4 to=5
```

Gate (a) **FAILED**: swaps > 0 only in RUTHLESS. The intents now fire in
EASY/MEDIUM/HARD/RUTHLESS, but GT4's `lane_change` still does not complete a
pass there. Gate (b) passes (contact 0 in all). Gate (c) passes: VANILLA has
0 `ai intent:` lines and A/B is 0 pixels / 0 lab lines.

## D.6 lane_change: every gate, and why it still does not convert

`lane_change` (`ai.c:2613-2690`) tests, in order:

1. `obj+0x18 > 0` is the hold timer; it is decremented (`:2618-2619`).
2. `line = obj+0x1c`; `line == 4` returns at once (`:2620-2622`).
3. `line == 3` checks the squeeze flags `obj+0x4b/0x49` or `obj+0x4c/0x4a`; a
   squeeze slows the car and sets `pass = 0` (`:2623-2638`).
4. `obj+0x43` in 1/2/5 sets `pass = 0`; 3/4 with line 1/2 sets `pass = -1`
   (`:2639-2648`).
5. `want = obj+0x18 > 0 ? 0 : obj+0x44` (`:2649`).
6. `obj+0x2c > 0` (line blend in progress) sets `pass = 0` (`:2650`).
7. replay mode can veto a pass (`:2651-2652`).
8. With `pass > 0 && want > 0`, it reads `lane_left/lane_right`
   (`:2588-2606`), extends two lanes, and chooses `to` from `obj+0x1f`
   (section kind 1 left, 2 right) and `obj+0x43` (`:2653-2666`).
9. If `to >= 0`, it calls `gt4_ai_line_switch(obj, to, 0)`, writes
   `obj+0x18 = 180`, cuts throttle by `(1 - want)`, and logs the switch
   (`:2667-2676`).
10. `!pass` returns (`:2677-2678`); any of `obj+0x48/0x4c/0x4a/0x49/0x4b`
    returns (`:2679-2682`); `line == 6` returns (`:2683-2684`); otherwise it
    switches back to line 6 (`:2685-2690`).

Fields written when it moves: `obj+0x1c` (new line), `obj+0x21` (old line),
`obj+0x2c` (blend), `obj+0x18` (180), and through `line_enter/line_advance`
`obj+0x1d`, `obj+0x1e`, `obj+0x1f`, `obj+0x24`, `obj+0x28`; throttle is
scaled at `obj+0x34` (`:2568-2583`, `:2500-2535`, `:2676`).

Runtime, HARD field, 60 s: 13 intents, **8 `moved=1`**, 0 swaps. The refusal
reasons seen were `already_followed` (`obj+0x18 > 0`) and `middle` (`line 6`);
no `line3`, `line4`, `blending` or `corner` refusal was seen. So the blocker
is **not** lane_change: it does move the car. The pass still does not complete
a position change.

| field | intents | moved=1 | swaps | contact |
|---|---|---|---|---|
| VANILLA | 0 | 0 | 0 | 0 |
| EASY | 11 | 5 | 0 | 0 |
| MEDIUM | 12 | 4 | 0 | 0 |
| HARD | 13 | 8 | 0 | 0 |
| RUTHLESS | 15 | 10 | 2 | 0 |

Examples (HARD/RUTHLESS):

```
ai lane: car=3 rival=2 moved=1 why=moved
ai lane: car=4 rival=3 moved=0 why=already_followed
ai lane: car=2 rival=1 moved=0 why=middle
ai lab swap: t=58.9 car=1 passed=0 from=1 to=2
ai lab swap: t=58.9 car=2 passed=1 from=2 to=1
```

The intent already drives lane_change to write the same fields it writes on
its own; a second forced write would duplicate that and cannot supply the
missing position gain. Gate (a) still fails (only RUTHLESS swaps); contact is
0 everywhere; VANILLA has 0 intents and A/B is 0 pixels / 0 lab lines.

## D.8 Far vision and defence (lab only)

Far vision (`race_game_hud.inc`, lab planner) scans every present rival within
80 m of course progress, counts them (`n`), and ranks the car ahead by
`catch_t = gap / max(0.1, closing)`; `pass_t = catch_t + 2.0`. It logs
`ai see:` once per second and `ai see target:` when the best target changes.
The watched car's line is shown as one small row in DECISION.

60 s RUTHLESS proof lines:

```
ai see: car=3 n=5 first=2 gap=20.2 closing=3.57 catch=5.6s
ai see target: car=0 from=-1 to=5 why=new
ai see target: car=0 from=5 to=-1 why=lost
```

Defence writes only GT4's own lane fields through `gt4_ai_line_switch` plus
`obj+0x18=180`: inside lane on a threat with `catch_t < 1.2 s`, hold while
`< 1.5 s`, release to the base lane at `> 2.5 s`, section change, or contact.
`--ai-lab-defend 0|1` (default on in lab).

120 s, hero RUTHLESS attacker vs field HARD defenders:

| defence | hero swaps | all swaps | contact | defend lines |
|---|---|---|---|---|
| ON | 0 | 0 | 0 | 364 |
| OFF | 0 | 2 | 0 | 0 |

**Defence proof (accepted):** 2 completed field passes with defence OFF,
0 with defence ON, contact 0 in both, and vanilla clean (0 `ai see:`, 0
`ai defend:`, 0 `ai intent:` lines; A/B 0 pixels / 0 lab lines).

## D.9 Four-lap capability check (240 s, defence OFF) — VOID

**Void:** car 0 was the broken lab hero (201 s first lap). See D.10 for the
fixed hero and the re-run.

Hero RUTHLESS car0 vs field HARD / EASY, commit windows as tuned, defence OFF.

| field | hero swaps | hero lap 1 | hero lap 2 | hero lap 3 | closest rival | rival laps | contact |
|---|---|---|---|---|---|---|---|
| HARD | 0 | 201.26 s | not completed (22 s in) | — | car 5 | 66.18, 69.68, 66.98 s | 0 |
| EASY | 0 | 210.26 s | not completed (11 s in) | — | car 3 | 69.21, 95.78 s | 0 |

The hero completes 0 passes in both. It is not a 1–3 s/lap delta: the hero is
about 135–145 s/lap slower than the field and cannot finish four laps in 240 s.
A 1–3 s/lap delta cannot produce a completed pass in GT4's lane model; with
this hero the gap is far larger, so the pass cannot happen at all.

## D.10 Lab hero car 0: cause, fix, and proof

The 10 s input table (`MOON_AI_CMP_TRACE`) compared car 0 with official car 1.
Target speed differs first at t=0 by 0.59 m/s (44.90 vs 45.49); the first
large difference is throttle at t=1, 0.00 vs 1.00 (1.00). Brake and line
match (0.00, line 6); the profile pointer is non-NULL for both.

| t | car | target | throttle | brake | steer | line | sect | s18 | 1b..1f | prof |
|---|---|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 44.90 | 1.01 | 0.00 | -0.03 | 6 | 26 | 0 | 0,6,26,0,2 | 0x1d089fc |
| 0 | 1 | 45.49 | 1.00 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 1 | 0 | 36.59 | 0.00 | 0.00 | -0.00 | 6 | 27 | 0 | 0,6,27,2,2 | 0x1d089fc |
| 1 | 1 | 45.49 | 1.00 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 2 | 0 | 36.59 | 1.01 | 0.00 | -0.00 | 6 | 27 | 0 | 0,6,27,2,2 | 0x1d089fc |
| 2 | 1 | 45.49 | 1.00 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 3 | 0 | 36.59 | 1.01 | 0.00 | -0.00 | 6 | 27 | 0 | 0,6,27,2,2 | 0x1d089fc |
| 3 | 1 | 45.49 | 1.00 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 4 | 0 | 36.59 | 1.01 | 0.00 | -0.02 | 6 | 27 | 0 | 0,6,27,2,2 | 0x1d089fc |
| 4 | 1 | 45.49 | 1.00 | 0.00 | -0.01 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 5 | 0 | 44.23 | 1.01 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d089fc |
| 5 | 1 | 45.49 | 1.00 | 0.00 | -0.05 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 6 | 0 | 44.23 | 0.00 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d089fc |
| 6 | 1 | 45.49 | 1.00 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 7 | 0 | 44.23 | 0.00 | 0.00 | -0.03 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d089fc |
| 7 | 1 | 45.49 | 1.00 | 0.00 | -0.04 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d08ad0 |
| 8 | 0 | 44.23 | 0.00 | 0.00 | -0.02 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d089fc |
| 8 | 1 | 77.77 | 1.00 | 0.00 | -0.03 | 6 | 29 | 0 | 0,6,29,2,0 | 0x1d08ad0 |
| 9 | 0 | 44.23 | 0.00 | 0.00 | -0.00 | 6 | 28 | 0 | 0,6,28,2,2 | 0x1d089fc |
| 9 | 1 | 77.77 | 1.00 | 0.00 | -0.03 | 6 | 29 | 0 | 0,6,29,2,0 | 0x1d08ad0 |

**Cause:** the lab planner wrote `gt4_race_run_ai_intent` for car 0 as well as
the field. That sets `obj+0x51`/`obj+0x44`; GT4's model then follows the
rival and caps the hero's target, so the hero never used its own RUTHLESS
target. The hero is the player car; the lab intent belongs to the field cars.

**Fix (one line, lab only):** in `src/app/race_game_hud.inc` the intent-set
branch now requires `id != 0`. No profile, pace, or rival values changed.

**120 s proof, hero RUTHLESS vs field HARD, defence OFF:**

| car | lap 1 | contact |
|---|---|---|
| 0 (hero) | 66.28 s | 0 |
| 1 | 65.13 s | 0 |
| 2 | 65.78 s | 0 |
| 3 | 65.84 s | 0 |
| 4 | 66.06 s | 0 |
| 5 | 66.14 s | 0 |

Hero is 1.15 s off the fastest field lap, inside the 2 s gate.

**240 s re-run (same field, defence OFF):** hero swaps **0**; hero laps
68.16 / 69.84 / 65.06 s; closest field car (car 1) 65.09 / 64.26 / 64.29 s;
contact 0. The hero is 0.77–5.58 s/lap slower, not 1–3 s/lap faster.

Conclusion: with a correctly driving hero, 0 passes in four laps. A 1–3 s/lap
delta over four laps cannot produce a completed pass in GT4's lane model;
this hero is slower, so no pass is possible. Stop here.

VANILLA A/B: 0 differing pixels, 0 lab lines.

## D.11 All-cars mode: `--ai-lab-all <mode>`

`--ai-lab-all ruthless|hard|...` applies one profile row to all six cars; the
commit-window t_mode is set for every car. `--ai-lab-hero` still works for the
old comparison runs. No hero privilege: the all-mode path has no car-0
exception.

**Car-0 anomaly with all-ruthless + lab intent (before fix):** car 0 lap
209.00 s vs field 68.98–91.08 s. Per-frame comparison, car 0 vs car 1:

| t | car | target | throttle | brake | steer | line | sect |
|---|---|---|---|---|---|---|---|
| 0 | 0 | 44.90 | 1.01 | 0.00 | -0.03 | 6 | 26 |
| 0 | 1 | 45.49 | 1.01 | 0.00 | -0.03 | 6 | 28 |
| 1 | 0 | 36.59 | 0.00 | 0.00 | -0.00 | 6 | 27 |
| 1 | 1 | 52.56 | 1.01 | 0.00 | -0.01 | 6 | 28 |
| 2 | 0 | 36.59 | 1.01 | 0.00 | -0.00 | 6 | 27 |
| 2 | 1 | 52.56 | 1.01 | 0.00 | -0.03 | 6 | 28 |
| 5 | 0 | 44.23 | 1.01 | 0.00 | -0.03 | 6 | 28 |
| 5 | 1 | 52.56 | 1.01 | 0.00 | -0.05 | 6 | 28 |

Target differs first at t=0 by 0.59 m/s; the first large difference is
throttle at t=1, 0.00 vs 1.01 (1.01). Brake and line match; both profile
pointers are non-NULL. The lab planner was writing GT4 rival intent to car 0,
which capped its target to the car ahead.

**Fix (one cause, equal for all cars):** in `--ai-lab-all` mode the lab intent
write is disabled for every car. Far vision, commit-window t_mode and defence
still run per car. This is not a car-0 exception.

**240 s, all RUTHLESS, one-make R34, Tsukuba:**

| car | lap 1 | lap 2 | lap 3 |
|---|---|---|---|
| 0 | 68.11 | 70.38 | 69.41 |
| 1 | 70.06 | 70.21 | 68.88 |
| 2 | 70.14 | 71.18 | 68.88 |
| 3 | 68.81 | 70.11 | 69.18 |
| 4 | 69.46 | 70.54 | 68.94 |
| 5 | 67.54 | 69.61 | 69.96 |

Per-lap spread: 2.60 / 1.57 / 1.08 s — all six within 3 s. Final order
`[3,5,1,2,4,0]`; 34 `ai lab swap:` lines; contact 0; intent counts per car
0 (all-mode disables the lab intent write). Sample swaps:

```
ai lab swap: t=23.4 car=1 passed=0 from=1 to=2
ai lab swap: t=23.4 car=2 passed=1 from=2 to=1
ai lab swap: t=37.2 car=1 passed=1 from=2 to=1
ai lab swap: t=37.2 car=2 passed=0 from=1 to=2
```

**240 s, all HARD, same field:**

| car | lap 1 | lap 2 | lap 3 |
|---|---|---|---|
| 0 | 67.73 | 66.78 | 67.56 |
| 1 | 65.25 | 64.38 | 64.21 |
| 2 | 65.91 | 65.23 | 64.54 |
| 3 | 65.83 | 65.68 | 64.86 |
| 4 | 66.18 | 65.44 | 65.00 |
| 5 | 66.13 | 65.54 | 65.16 |

Per-lap spread: 2.48 / 2.40 / 3.35 s. Final order `[1,2,3,4,5,0]`; 0 swaps;
contact 0; intent counts per car 0.

Far vision ran for every id (`ai see:` 241 lines each for car 0..5). Defence
ran for cars 1..5; car 0 was last and had no threat behind, so no `ai defend:`
line. VANILLA A/B: 0 differing pixels, 0 lab lines; vanilla lab prints 0
`ai see:`, 0 `ai defend:`, 0 `ai intent:` lines.

## D.12 Hero R34 vs five slower opponents (`--ai-lab-opponents`)

`--ai-lab-opponents <car_code>` overrides ids 1..5 only; the hero keeps
`--race-car`. Unknown codes refuse loudly:

```
ai lab: unknown opponent car bogus_xyz
race: unknown opponent car bogus_xyz
```

Startup prints the field and every slot's own id:

```
ai lab: field slot=0 car=r34_skyline_gtr_m_nur_02 id=0000035b
ai lab: field slot=1 car=acura_nsx_91 id=00000402
...
ai lab field: hero=r34_skyline_gtr_m_nur_02 opponents=acura_nsx_91 mode=hard
```

**Car pick from the disc's own table.** `tools/c/gt4car_pick` reads
`GENERIC_CAR.idi`, resolves each label through `gt4_arcade_car_key`, and
reads power/weight through `gt4_car_ratings_spec`. R34 Nür: 340 hp, 1580 kg,
pwr 215.19; the 20–35% power band is 221–272 hp. Shortlist (proper road
sports cars; concepts/race cars excluded):

```
ai lab car pick: code=e_type_coupe_61 hp=268 pwr=219.85
ai lab car pick: code=impreza_wrx_sti1_94 hp=270 pwr=219.51
ai lab car pick: code=impreza_wrx_sti2_95 hp=271 pwr=218.55
ai lab car pick: code=nismo270r_94 hp=270 pwr=217.74
ai lab car pick: code=lancer_evo3_gsr_95 hp=268 pwr=212.70
ai lab car pick: code=rx7_rz_eu_96 hp=266 pwr=212.80
ai lab car pick: code=lancer_evo2_gsr_94 hp=266 pwr=212.80
ai lab car pick: code=rx7_rsr_97 hp=266 pwr=207.81
ai lab car pick: code=rx7_rs_eu_96 hp=266 pwr=207.81
ai lab car pick: code=s2000_a_99 hp=246 pwr=198.39
ai lab car pick: code=acura_nsx_91 hp=270 pwr=197.80
ai lab car pick: code=s2000_us_01 hp=246 pwr=198.39
ai lab car pick: code=supra_szr_97 hp=225 pwr=155.17
ai lab car pick: code=_3000gt_sl_95 hp=225 pwr=139.75
```

Chosen: **acura_nsx_91**, 270 hp (20.6% below the R34), pwr 197.80 (8.1%
below). The E-Type/Impreza/Nismo are at or above the R34 pwr, so they are not
slower; the RX-7 is only 1.1% below and not moderately slower. NSX is the
fastest proper road sports car that is clearly in the slower band. The pick
was settled by `gt4car_pick`; no Ghidra read was needed.

**240 s, hero R34 RUTHLESS, five NSX HARD, defence ON:**

| car | lap 1 | lap 2 | lap 3 |
|---|---|---|---|
| 0 hero | 68.34 | 70.39 | 69.38 |
| 1 NSX | 70.91 | 69.33 | 69.96 |
| 2 NSX | 69.76 | 71.01 | 69.21 |
| 3 NSX | 69.91 | 71.14 | 72.16 |
| 4 NSX | 69.63 | 70.11 | 69.63 |
| 5 NSX | 70.96 | 69.34 | 69.96 |

Hero swaps **2** (`car=0 passed=1` at t=32.9 and t=199.0); all swaps 12;
final order `[1,2,4,0,5,3]`; contact 0. `ai see:` sample:
`ai see: car=3 n=5 first=2 gap=20.4 closing=3.56 catch=5.7s`.

**240 s, same opponents RUTHLESS:**

| car | lap 1 | lap 2 | lap 3 |
|---|---|---|---|
| 0 hero | 70.59 | 64.89 | 63.96 |
| 1 NSX | 79.16 | 82.13 | — |
| 2 NSX | 78.44 | 78.13 | — |
| 3 NSX | 74.46 | 79.08 | — |
| 4 NSX | 76.31 | 78.25 | — |
| 5 NSX | 76.28 | 76.04 | — |

Hero swaps **7**; all swaps 99; final order `[0,2,4,3,5,1]`; contact 0.
`ai see:` sample:
`ai see: car=3 n=5 first=2 gap=20.3 closing=3.11 catch=6.5s`.

Measured difficulty direction: RUTHLESS NSX laps 74–82 s vs HARD 69–72 s, so
in this field RUTHLESS opponents are slower and the hero passes more (7 vs
2). The difference is real and is reported as measured, not as expected.
VANILLA A/B: 0 differing pixels, 0 lab lines.

---

## Not verified

- Which authored row a given course actually uses (course row vs the
  `0x00623DC0`/`0x00623E00` fallback). **Unknown — needs measurement:** dump
  the `row` pointer/bytes at `gt4_ai_profile_init` entry.
- Whether the planner's two swaps came from the hero's `+0x04/+0x00` trims or
  entirely from GT4's own lane change. **Unknown — needs measurement:** run
  the planner with its two writes forced to the baseline and compare swaps.
- The `AI_SETTINGS+0xF4` runtime value is documented as 1.0
  (`docs/AI-DIFFICULTY-RESEARCH.md:462`) but is 0 in the file at rest; confirm
  with a runtime read. **Unknown — needs measurement.**
- `obj+0x30` and `ai_pass` were verified dead by source grep at HEAD
  `5a8b319`; no runtime trace was taken because neither is reachable.

## D.13 Selective ruthless commitment (final)

Lab pass-intent gates: catch `gap/closing < 2.5 s` (pace), chosen-side
clearance `>= 1.2 + 0.15*aggression + 1.5 m` (room), `gap < window` (window),
and cooldown 4 s after a completed pass / 6 s after an abort (cooldown). Each
refusal prints `ai hold: car=%d why=%s`.

All-ruthless 240 s, one-make R34, defence ON: 46 swaps (down from 54),
contact 0; field 69.23–74.73 s, hero 67.39–68.79 s. Hard: 64.33–66.21 s, 0
swaps. Ruthless is still slower than hard: the gates cut lab intents to 7, but
GT4's own `nearby_follow` commit still produces 46 position changes; the
traffic/defence cost exceeds the 1.05 pace gain. The breaking mode is ruthless
field.

| mode | opponent laps (1–5) | hero car 0 | swaps | contact |
|---|---|---|---|---|
| vanilla | 64.50–66.43 | 67.28–68.59 | 0 | 0 |
| easy | 70.59–72.69 | 74.98–75.09 | 0 | 0 |
| medium | 66.79–68.43 | 69.50–70.84 | 0 | 0 |
| hard | 64.33–66.21 | 66.36–67.21 | 0 | 0 |
| ruthless | 69.23–74.73 | 67.39–68.79 | 46 | 0 |

Hero-vs-field (hero ruthless, field hard, 240 s): hero swaps 0; hero laps
68.64 / 65.04 / 64.39; field 64.44–66.18; contact 0. Vanilla unchanged
64.50–66.43; A/B 0 pixels / 0 lab lines.

## D.14 Behaviour ladder (2026-12-07)

The craft layer moved to `src/core/physics/ai_race_craft.c`, called before the
cars step. `race_game_hud.inc` no longer runs a behaviour planner; its
`lab_ai_plans` is dead and the HUD only computes awareness for drawing/trace.
Pace is 1.00 for every mode; `--ai-lab-pace` is a manual lab knob only.

Mask: EASY awareness+LET_LAPPED_BY; MEDIUM OVERTAKE single-corner; HARD +
two-corner plan + ABORT/room + 4 s pass cooldown; RUTHLESS + DEFEND/far vision
80 m/1.5 m floor/6 s abort cooldown.

Normal races, 3 laps, Tsukuba, `MOON_AI_CRAFT_TRACE=1`:

| mode | decisions (c/f/o/d/a/let) | commits | passes | defends | aborts | contact |
|---|---|---|---|---|---|---|
| vanilla | zero craft lines | 0 | 0 | 0 | 0 | 0 |
| easy | 31301/8011/31374/0/18/1301 | 0 | 0 | 0 | 0 | 0 |
| medium | 28935/9040/24687/9288/55/0 | 25 | 5 | 0 | 20 | 0 |
| hard | 38198/8503/19416/5765/123/0 | 21 | 6 | 0 | 19 | 0 |
| ruthless | 37032/7479/21069/6351/74/0 | 21 | 5 | 23 | 16 | 0 |

Overtakes medium 25 > easy 0; defends ruthless 23 > hard 0; aborts hard 19 <
medium 20. The hard > medium abort/plan wall fails: the abort counter also
counts intent loss, not only the room/ABORT feature. Normal runner has no
hero final-position log. Vanilla A/B 0/0; contact 0 everywhere.

## D.15 Craft JSONL event log (2026-12-07)

Hand counters removed. `ai_race_craft.c` writes one JSONL line per event when
`MOON_CRAFT_LOG` is set: DECISION, SEE, COMMIT, PASS_DONE, ABORT,
DEFEND_ON/OFF, CONTACT; `why` is room|plan_lost|cooldown|contact|pace|window.
`tools/moon_trace.py` filters the log; no engine count remains.

Normal races, Tsukuba, one-make R34, 3 laps:

| mode | aborts | room | pace | cooldown | plan_lost | contact | abort→COMMIT ≤2 s | commits | passes |
|---|---|---|---|---|---|---|---|---|---|
| medium | 67 | 0 | 23 | 22 | 22 | 0 | 2 | 23 | 1 |
| hard | 54 | 0 | 19 | 19 | 16 | 0 | 2 | 22 | 6 |

The old abort anomaly was hand-counter intent loss, not the room gate: room is
0 in both. The difference is medium's extra pace/cooldown/plan_lost refusals
and fewer passes. The required `why=room` hard > medium monotonicity has an
empty subset; no threshold change is justified by the log. Stop at this wall.
Vanilla: no log file when unset, zero craft lines; A/B 0 pixels.

## D.16 Officials see phantoms (2026-12-07)

Survey:
- `NCARS` is `conductor+0xF8A0`. Readers: `ai.c:2305,2307,2309,2310,2343,2345,2351,2353`
  and `step.c:59,72,83,96,146,161,169,176,183,195`; `ai.c:1613` bounds a
  per-player table. A 7/8 count makes `CAR_AT` index into the gap and the
  six-deep pair/contact loops overrun.
- Gap `conductor+0xCA58..0xF8A0`: first 64 bytes are zero at race start
  (`gap @ca58: 00...`), but the header places force-feedback at CA58, licence
  at CAB8, course at CBD8, the six-by-six pair gaps at CCC8/CCEC, pit at D9E4,
  lines at DA50 and rules at F818. It is not free. 2(a) is unsafe.
- Six-deep consumers: `race_run.c:304 entry_at[6]`, `init.c:17
  SIDES=0x00620AD8[6]`, `career_original.c` contest/finish records, and
  `replay_file.c:281,316`.
- `conductor+0x10000-0x7E6 = 0xF81A` is `CONDUCTOR_FIELD_RULE_KIND` (RACE
  row +2). Value 6 makes `gt4_cars_nearby` call `nearby_forget` for every pair
  (`ai.c:2327`); it is the non-race/Free-Run kind. The normal race measured
  `rule=0`, so its pair links are live.

Bridge chosen: 2(b)-safe. The phantom conductor stays separate. After the
officials' own `gt4_cars_nearby` and before the model, each official's nearest
phantom ahead within 80 m is written into the field the model already reads,
`obj+0x51` (follow target) and `obj+0x44`; a `gt4_phantom_rival_speed` mapping
(phantom id 8+j) supplies that speed. NCARS, the 6-deep pair tables and
`+0x65` are untouched; the official profile/pace/target are not changed.
`MOON_PHANTOM_SEE=1` prints `see: car=%d kind=phantom id=%d gap=%.1f`.

Normal 6-official + 6-phantom race, Tsukuba, 2 laps: 123 `see:` lines; all six
officials (car 0..5) perceived at least one phantom; `phantom contact` lines
0 with sight and 0 with `MOON_PHANTOM_SIGHT_OFF=1` (same config); center crop
(160,112)-(480,336) changed 71146 pixels, max 255 against the sight-off shot
(`/tmp/psight_crop.png` vs `/tmp/psight_off_crop.png`). Not verified: a crop
that specifically frames an official and a phantom side by side; the changed
count is the whole race-view crop, not a car-pair identification.

Difficulty retired: the studio Tweaks row named "AI Difficulty" is skipped;
`video_settings_ai_difficulty()` returns the single internal mode 0; the
vanilla-disables-phantoms refusals were removed from video_settings and the
core/lab. The core craft decisions stay lab-only (`gt4_race_run_ai_lab_drive`);
normal races get sight only. Vanilla A/B remains 0 pixels / 0 craft lines.
