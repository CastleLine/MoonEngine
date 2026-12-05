# AI difficulty — research brief (2026-12-04)

Boss's spec: ONE difficulty setting for the whole field, not per car kind.
`Vanilla` = GT4's own AI untouched. `Easy / Medium / Hard` = ours, and it changes **overtaking,
pace and general car control** — applied to **officials and phantoms alike**, because a field
where officials drive like GT4 and phantoms drive like Hamilton is broken.

Hard boundary Boss set: **changing difficulty must never convert the six officials into
phantoms.** Officials keep their conductor, their entries, their identity, their classification.
Only their *driving inputs* may differ per difficulty.

Second requirement: **phantoms must recognise the player, other phantoms, and officials.**

## What is already measured (do not re-derive)

- Phantoms run the same physics: same `gt4_step`, same `gt4_car_init`, same `gt4_ai_model`.
  Same-car A/B: 0.20% pace apart, profile bytes / params / AI_SETTINGS byte-identical.
- Only four things can make a car drive differently through `gt4_ai_model`:
  1. `profile(obj)` — `session+0x10024+CAR_PLAYER*4`, structs inside the conductor at 0xfb2c
  2. the rival index `0x51` and its speed (`ai.c:1221-1240`, `gt4_phantom_rival_speed`)
  3. `AI_SETTINGS` — global per race at `0x00623e50`
  4. `ai_level` — `session+0xcbdd`
- Traffic inputs an official gets and a phantom does not: `0x43` (gap), `0x44` (want to pass),
  `0x49..0x4C` (side clearance). `lane_change()` (`ai.c:2447`) reads them; hand-feeding the
  values failed three ways (pace 12-15% down, or starved), so our own overtake must NOT route
  through `lane_change()`.
- Phantoms live in a second conductor (`0x01D10000`) with `CAR_COUNT = 6`; the official
  conductor's arrays are six deep (`race_limits.h:4-17`), so no free rival slots exist natively.
- Phantom collisions never reach the guest solver — our own bridge (`phantom_contact_pair`) does it.

## Questions this research must answer

1. **`ai_level`**: where is it written, what range does the game use, is it per race or per car,
   and what does the game itself change when the arcade menu's difficulty is raised? (Read the
   guest code, then confirm with a headless run at two settings and diff the AI traces.)
2. **`AI_SETTINGS` at 0x00623e50**: dump the struct, name every field that reaches `gt4_ai_model`,
   and say which are safe to scale (target speed, throttle margin, braking distance) versus which
   are structural (line choice, following distance).
3. **Awareness**: which guest function computes `0x43`/`0x44`/`0x49..0x4C` for officials, from
   what inputs, and can that same computation be run for a phantom that has no rival slot —
   e.g. by building a mirror table of positions each frame and calling that function with a
   substituted base pointer? If not callable, list exactly which terms it derives so they can be
   reproduced natively.
4. **Control**: which fields in the profile/params change steering response, brake aggression and
   cornering commitment, so "car control" per difficulty has a real lever instead of a fake one.

## Deliverable

One document: the AI input surface as a table (field, address, per-car or per-race, what it
changes, measured evidence), plus a design for four modes (Vanilla / Easy / Medium / Hard) that
names the exact fields each mode changes and what it deliberately leaves alone. No code changes.

## Rules

- Measurement over reading. Every claim carries a log line, an address or a file:line.
- Never launch the game on Cortex except headless on Xvfb :99 with XDG_DATA_HOME scratch.
- Do not touch the phantom line fix or the classification layer.

---

## Findings B — awareness fields and lane_change

Measured 2026-12-05 headless (`DISPLAY=:99`, XDG scratch `/tmp/aware`, 12-car field,
`grandvalley_east`, `MOON_PHANTOM_TRAFFIC_DUMP=1` + `MOON_PHANTOM_LANE_TRACE=1`).

**Headline correction to the question as posed: `0x43` is not a gap.** It is the driver
model's *pass veto / limit code*, written by two functions that never look at another car.
The thing that measures traffic is `0x44` (`want to pass`, a 0..1 weight) plus the eight
sector bytes `0x48..0x4F` (of which `0x49..0x4C` are the four side/ahead-quarter slots) and
the two gap floats `0x58`/`0x5C`. All of those come out of one function, `func_003F4638`,
which in this build is our own C (`gt4_cars_nearby`, `ai.c:2107`) — not guest code.

### B.1 Who writes what

| field | writer (guest id → our C) | when | inputs |
|---|---|---|---|
| `0x48..0x4F` sector bytes | `func_004694F8` → `nearby_sectors`, `ai.c:1893` | every frame, per pair | both cars' world pos + rotation matrix (`car+0x104`), params box `PF(len_ahead +0, len_behind +4, width +8, height +0xC)`, pair distance, the other car's position in this car's frame |
| `0x58` / `0x5C` nearest side gap (m) | same function, `ai.c:1952/1961` | every frame, per pair | as above (`g = abs(y) - width`) |
| `0x44` want-to-pass | `func_00469918` → `nearby_follow`, `ai.c:2058` | every frame, per pair, after `nearby_ahead` | `gap` (m along the course, minus both cars' lengths) and `closing` (m/s, `-(v_b - v_a)` on `0x754`), from `func_003F42D0` → `nearby_ahead`, `ai.c:2005`; per-car course distance `0x5A8`, course length through `car+4` → `cond+0xCBD8` → `+4` → `+0xDC` → `+0x14` |
| `0x51` rival id | `nearby_follow`, `ai.c:2087` (and `nearby_forget`, `ai.c:2032`) | every frame | other car's `0x544` player id |
| `0x67`/`0x74`/`0x78` soonest car + gap + closing | `func_00469888` → `nearby_soonest`, `ai.c:2041` | every frame | gap, closing |
| `0x43` = 0 / 1 / 2 | `func_00463EA8` → `corner_speed`, `ai.c:278`, `ai.c:316`, `ai.c:415`, `ai.c:420` | every frame, before the pedals | own speed, own course distance, line section, braking `need` vs `dist2` to the section point, grip cap. **No other car is read.** 1 = room ahead is within 25 m of the braking need; 2 = too fast for the section |
| `0x43` = 3 / 4 / 5 | `func_00465078` → `gt4_ai_model`, `ai.c:1283`, `ai.c:1285` | every frame in the pedal block | `r = abs(lat_g) (`CAR_LAT_G`, `car+0x664`) / mean tyre mu`, own `0x1e` corner state. 5 = `r > 0.9`, 3/4 = `r > 0.5` (`4` when `how==1`, else `3`). **No other car is read.** |
| `0x43` = 0/1 for phantoms only | our bridge, `race_run.c:212` | while a phantom has a bridged rival | `phantom_rival_gap_i[j] <= 3` |
| all of `0x44`, `0x48..0x4F`, `0x58/0x5C` cleared | `func_004694A0` → `nearby_clear`, `ai.c:1828` | every frame, before the pair loop | — |

So `lane_change()`'s two inputs are: **`0x44` = "there is someone ahead I am catching"**
(pure P2P geometry) and **`0x43` = "I may not move now"** (pure own-car dynamics). They are
independent, and only the first is traffic.

### B.2 Constants (bit pattern → value, all as the guest uses them)

| term | pattern | value | where |
|---|---|---|---|
| pair rejected beyond | `0x42c80000` | 100 m | `ai.c:1862` |
| pair rejected on height | `0x40a00000` | 4 m | `ai.c:1864/1866` |
| sector scan limit | `0x41a00000` | 20 m | `ai.c:1897` |
| lateral band | width + `0x40400000` | +3 m | `ai.c:1896` |
| "ahead" begins at | `0x3f666666` | 0.9 × ahead length | `ai.c:1901` |
| sector close / far | `0x40a00000` / `0x41a00000` | 5 m / 20 m | `ai.c:1905-1930` |
| side quarter bands | `0x3f400000`/`0x3f000000` | 0.75 / 0.5 / 0.25 × width | `ai.c:1902,1920,1926` |
| pair code range | `0x42480000` | 50 m | `ai.c:1976` |
| lap wrap test | `0x3f400000` / `0x3e800000` | 0.75 / 0.25 × course len | `ai.c:2013` |
| lateral gate inside 20 m | mean width | — | `ai.c:2021-2024` |
| drop rival beyond | `0x40c00000` | 6 m gap | `ai.c:2067` |
| take rival (0x51) at | `0x40a00000` | gap < 5 m **and** closing > 0 | `ai.c:2069` → `w = 2.0` (`0x40000000`) then forced to 1.0 |
| `0x44 = 1.0` when closing > | `0x40b1c71b` | 5.556 m/s (20 km/h) | `ai.c:2072` |
| `0x44 = 0.5` when closing > | `0x3ce38e37` | 0.0278 m/s and gap/closing < 5 s | `ai.c:2074` |
| `0x44 = 0.05` / `0.1` when gap < | `0x3f000000` / `0x40800000` | 0.5 m / 4 m, closing ≤ 0 | `ai.c:2078-2081` |
| draft starts above | `0x41de38e2` | 27.8 m/s (100 km/h), reach = 1.5 v | `ai.c:2099-2101` |
| pass veto `0x43=1` margin | — | `reach < spare + 25 m` | `ai.c:414` |
| grip veto | `0x3f666666` / `0x3f000000` | 0.9 / 0.5 of mu | `ai.c:1282-1285` |
| lane hold | — | 180 steps at `obj+0x18`, decrement 1/frame | `ai.c:2454`, `ai.c:2514` |
| rival speed cap window | `0x78` | active only while `obj+0x18 < 120` | `ai.c:1227` |
| no lane changes before | — | `(0x4AF × 100) + 5000 < clock/3` (clock = 50/frame ⇒ ≈5 s) | `ai.c:1303-1306` |
| brake need added while wanting | `0x6a` + 10 m (+8 m if rival's `0x58 > 0`) | — | `ai.c:391-399` |
| throttle kept while wanting | `(1 - 0x44)` | full lift at 1.0 | `ai.c:2520` |

### B.3 Feasibility — the function is feedable, the *array* is not

`gt4_cars_nearby(c)` is already pointer-parameterised and already native: it derives every
car from `CAR_AT(c,i) = c + 0x6698 + i*0x10A0` and `NCARS(c) = *(c + 0xF8A0)`
(`ai.c:1818-1821`). No guest call, no global state, no `GT4_ORIG`. **And it is already being
run for the phantoms**: `gt4_step()` calls it for whatever conductor it is stepping
(`step.c:150`), and the phantom conductor goes through `gt4_step` at `race_run.c:3273`.

Measured consequence, same run, both kinds:

```
traffic f=960  kind=official i=4 g43=0 w44=0.000 s49=1 s4a=2 t18=144 lane=1
traffic f=960  kind=phantom  i=3 g43=0 w44=1.000 s49=1 s4a=2 s4b=2 t18=180 lane=1
traffic f=720  kind=phantom  i=2 g43=0 w44=1.000 s49=0 s4a=0 s4b=0 s4c=0 r51=1 rspd=3.68
```

and 28 real phantom lane switches in 60 s:

```
lane switch: phantom car=01d19878 from=6 to=2 pass=1
lane switch: phantom car=01d1b9b8 from=6 to=2 pass=1
lane switch: phantom car=01d1a918 from=2 to=1 pass=1
```

`t18=180` is exactly the value `lane_change()` writes at `ai.c:2514`. So the premise
"phantoms have none of these, which is why they never overtake" is wrong for this build:
phantoms compute and act on all of it — **among themselves**, because `CAR_AT` only ever
walks the conductor they live in. Officials are invisible to that loop, and that, not a
missing field, is why a phantom sits behind an official forever.

Can a phantom be fed the officials' versions? Three options, in order of cost:

1. **Naive: `gt4_cars_nearby(PHANTOM_COND)` with `CAR_COUNT = 12`.** Blocked by layout, not by
   the code:
   - slot 6 starts at `0x01D16698 + 6*0x10A0 = 0x01D1CA58`, the first byte after the six car
     blocks — that address is `CONDUCTOR_FIELD_UNK_CA58` (`driver.c` force feedback).
   - 12 slots run to `0x01D22E18`, which is `0x2CD4` past the end of `PHANTOM_COND_SIZE`
     (`0x10144`): it would overwrite `0xCBD8` (course pointer), `0xDA50` (lines pointer),
     `0xD9E4` (pit counts), `0x10024` (profile pointers) and then land in
     `PHANTOM_RACE` / `PHANTOM_ENTRIES` (`0x01D21000`, `0x01D22000`).
   - the pair tables are six-deep and are written with `(a*6+b)`: `PAIR_GAP` at
     `c+0xCC14`, `PAIR_SECTOR` at `c+0xCCA4`, 144 B each (`ai.c:1820-1821`). Twelve cars
     need 576 B each, so `PAIR_GAP` would end at `c+0xCE54` and `PAIR_SECTOR` at `c+0xCEE4`
     — both inside the range car slot 6 occupies (`0xCA58..0xDAF8`), so the two tables and
     the first extra car block overwrite each other and every `0x44`/`0x49..0x4C` written is
     garbage.
   Verdict: **not callable as-is; blocked at `0x01D1CA58`, `0x01D1CC14`, `0x01D1CCA4`.**

2. **Mirror conductor** (copy 12 car blocks into a scratch conductor each frame). Works, but
   needs the same layout change as (1) — new pair-table bases — plus 12 × `0x10A0` = 127 KB
   of copy per frame. No advantage over (3). Not recommended.

3. **Cross-product only, no new memory** (recommended). The four helpers are pure functions
   of two car pointers; the only reason they live inside a conductor loop is the pair-table
   cache. Run just the official↔phantom half of the loop, in the phantom's direction:

   ```
   nearby_frame(f, phantom, official)            /* ai.c:1850 — pure, no writes */
   nearby_sectors(p+0x14, f[4], f[0], f[1], ahead, behind, width)   /* ai.c:1893 */
   nearby_ahead(p, o, f[1], &gap, &closing)      /* ai.c:2005, reads o's 0x5A8 */
   nearby_follow(p, o, gap, closing)             /* ai.c:2060 */
   ```
   (same expressions as `ai.c:2124-2140`, `a` = phantom, `b` = official; skip the
   `nearby_sectors`/`nearby_follow` calls for the official side so official behaviour is
   untouched). 36 extra pairs at 60 Hz, zero new guest memory.

   Two prerequisites, both measured, both already true:
   - **Course distance is one scale.** `0x5A8` on a phantom and on an official agree to the
     grid pitch, so no rebase is needed:
     ```
     phantom xyz: f=0 i=0 kind=official x=23.66 dist=2959.2
     phantom xyz: f=0 i=6 kind=phantom  x=15.22 dist=2950.7
     phantom xyz: f=0 i=7 kind=phantom  x=6.92  dist=2942.4
     ```
     (8.4 m world, 8.5 m course; identical 8 m pitch down the whole phantom row). The
     "phantom conductor measures its own scale" note at `race_run.c:2960-2962` applies to
     the `session 0x108` query at spawn, not to `0x5A8` after the conductor writes it.
   - **The course length resolves the same for both**, because `make_phantoms` copies the
     conductor and leaves `0xCBD8` intact (`race_run.c:447`, `0xCA58..0xCBD8` is zeroed but
     `0xCBD8` itself is not).

   The one place this bites: `nearby_follow` writes `0x51` = the other car's `0x544` id, and
   `ai.c:1228` then asks `gt4_phantom_rival_speed()` for that rival — the bridge
   (`race_run.c:200-218`) only knows phantom indices and otherwise falls through to
   `PHANTOM_COND + 0x6698 + rival*CAR_SIZE + 0x640` (`race_run.c:217`), a phantom slot, not
   the official. So `0x51` must either stay in the bridge's namespace or the bridge must map
   official ids too, or the phantom will follow the wrong car's speed.

### B.4 Would a phantom then use `lane_change()` safely?

Mechanically yes — it is the same code path and it already fires (28 switches above). What
`lane_change()` does, and what it punishes, `ai.c:2449-2535`:

- **Entry gate.** `want = (obj+0x18 > 0) ? 0 : 0x44` (`2487`); needs `pass > 0 && want > 0`
  (`2492`) and `obj+0x2c <= 0`, not a ghost (`2490`). Only reachable after
  `(0x4AF*100) + 5000 < clock/3` — roughly the first 5 s of the race (`1303-1306`).
- **Side veto from `0x43`.** `3` forbids the left target (`2504`), `4` the right (`2506`);
  on lines 1 and 2 a `3`/`4` sets `pass = -1` (`2481-2482`); `1`, `2`, `5` always abort
  (`2474-2478`). This is why a correct `0x43` matters: it is the veto, and it comes from the
  car's own corner state, so a phantom gets it for free.
- **Punishment for a pass that cannot complete.**
  - unelected `want` lifts the throttle every frame: `obj+0x34 *= (1 - want)` (`2520`) —
    up to 100 %;
  - the same `0x44` adds 10 m (and 8 m more if the rival's `0x58 > 0`) to the braking `need`
    in `corner_speed` (`391-399`), so the car brakes 10-18 m early;
  - already in a side lane beside someone (`0x4B & 0x49`, or `0x4C & 0x4A`) → the hold is
    extended a step, or at speed the throttle is halved (`2465-2469`);
  - no return to the middle line while any of `0x48..0x4C` is set (`2523-2525`).

  That is the exact mechanism behind the "pace 12-15 % down, or starved" result already
  recorded when the values were hand-fed: `0x44 > 0` without a line switch that can actually
  be taken is a permanent lift plus earlier braking, not an overtake. So the inputs must only
  rise when the geometry allows the switch — i.e. `0x44` must come from a real, correctly
  ordered gap, and `0x43` must be the car's own (it already is).
- **Completion.** A taken switch sets `obj+0x18 = 180` (`2514`) and returns `want = 0`
  (`2517`) for that frame; while `0x18 < 120` the rival-speed cap at `1227-1242` is off, so
  the car is free to accelerate past for 2 s. Once the hold expires the normal follow cap
  returns.

### B.5 Verdict

| question | answer |
|---|---|
| Is `0x43` a traffic gap? | No. Pass veto/limit code from `func_00463EA8` (0/1/2) and `func_00465078` (3/4/5); no other car is an input. |
| Is `0x44` traffic? | Yes — `func_00469918` (`ai.c:2058`), 0..1, from gap + closing speed along the course. |
| Is `0x49..0x4C` traffic? | Yes — `func_004694F8` (`ai.c:1893`), sector bytes 0/1/2, from both cars' frames. |
| Are these already computed for phantoms? | Yes, phantom-vs-phantom only (`step.c:150` via `race_run.c:3273`); measured non-zero `0x44`, `0x49..0x4C`, `0x51`, 28 lane switches. |
| Callable with a substituted base pointer? | The function yes (pure C, no guest calls); a 12-car conductor **no** — `0x01D1CA58` (slot 6) and `0x01D1CC14`/`0x01D1CCA4` (6×6 pair tables) make it corrupt itself. |
| Cheapest way to give phantoms official awareness? | Cross-product official↔phantom only, reusing `nearby_frame`/`nearby_sectors`/`nearby_ahead`/`nearby_follow` in the phantom's direction; 36 pairs/frame, no new memory. Watch `0x51` vs the rival bridge (`race_run.c:200-218`). |
| Will `lane_change()` then behave? | Yes, it already does for phantom-vs-phantom; the risk is feeding `0x44` where no switch can be taken — that is a `(1-want)` throttle lift plus 10-18 m of extra braking, not an overtake. |

Not verified: a run with officials actually visible to the phantom loop (the change above is
a source edit, out of scope for this document); and behaviour under a rolling start, where
`0x5A8` is written by `race_start_at` before the first `gt4_cars_nearby`.

---

## Findings A — ai_level and AI_SETTINGS

Measured 2026-12-05. Two headless routes, both on Xvfb :99 (renderer vulkan, `--drive
--race-course tsukuba`, scratch `XDG_DATA_HOME=/tmp/difftest`, killed by pid): the real game
for the throttle trace, and `gt4_race_run_open`/`gt4_race_run_frame` (the same `gt4_step`,
no renderer) for the frame-by-frame A/B. Both use the same disc (`/mnt/ssd/gt4/gt4.iso`,
Ka, Tsukuba, six officials). No source file was modified for the shipped result.

### A.1 `ai_level` — where the byte lives, who reads it

`ai_level()` is `func_0034C998`, `ai.c:520-525`:

```c
static int ai_level(uint32_t session) {
    int setting = GT4_U8(session + 0xcbdd),
        level = setting == 0xff ? 0 : setting;   /* func_0034C968 */
    return level == 2 ? 1 : level == 3 ? 2 : 0;
}
```

| item | fact | evidence |
|---|---|---|
| storage | one `u8` at `conductor+0xCBDD` (= `CONDUCTOR_FIELD_COURSE_MODE`) | `fields_conductor.h:19` |
| only writer | `course_settings()` (`func_0034C7E0`) copies **COURSE row +0x10** into it, once, at race creation | `init.c:959`; watchpoint below |
| second writer | `memcpy(PHANTOM_COND, COND, 0x10144)` — the phantom conductor inherits the same byte | `race_run.c:447` |
| codes | `0xFF → 0`; `2 → 1`; `3 → 2`; **everything else → 0** (so 0, 1, 4..254 all mean level 0) | `ai.c:522-524` |
| range used by the game | 0..3 — measured over all 110 COURSE rows: `0 × 94, 1 × 1, 2 × 11, 3 × 4` | COURSE.dbt scan |
| effective AI levels | only two behaviours: 0 and "≥ 1". Level 1 and level 2 are byte-identical in the model (A.4) | A/B below |

**Per race, not per car, and not a slider.** It is the course/race row's *mode*, i.e. the same
byte `func_0034D968` exposes as the race mode (`init.c:72-81`, `session.c:98-102`). The rows
that carry 2 or 3 are exactly the races the game also gives tuned opponents
(`gt4_arcade_shift_car`, `arcade.c:228-243`: `course row 0x10 == 2` → `ARCADEINFO +0x30`,
`== 3` → `+0x38`):

```
  2 capri          mode=2   | 49 r_nursnow     mode=3  | 83 sarthe_old24  mode=2
 23 ss_gion        mode=3   | 57 r_smtsouth    mode=2  | 91 r_route5_club mode=2
 37 smtsouth       mode=2   | 58 r_yosemite    mode=2  | 92 r_tahiti_maze mode=2
 45 r_apricot      mode=2   | 66 grandvalley   mode=2  | 93 yosemite_dirt  mode=2
 69 nurburgring    mode=3   | 71 route5_club    mode=2  | 77 tahiti_maze    mode=3
```

All 12 ordinary Tsukuba/Laguna/Deep Forest/… Arcade races open at `cbdd=0`
(`/tmp/ai_probe … survey tsukuba laguna grandvalley … → cbdd=0`), and so does the live game:

```
# game's own 0xcbdd at open = 0 (race key 0x01c3f620)
```

Watchpoint on the host address of `cond+0xCBDD`, value forced to 3 after setup, 3000 frames
of racing: **no write, no hit, ends at 3**. So the byte is written once at setup and is constant
for the whole race (the `memcpy` above is the only other write, at phantom creation).

**`ai_level` is one of 15 consumers of that byte.** This is the important structural fact:
changing it is not "changing AI difficulty", it is changing the race mode, and the rest of the
game reacts to it:

| consumer | what the byte selects | file:line |
|---|---|---|
| `ai_level` | the two AI-only branches (A.4) | `ai.c:520` |
| `race_mode` / `mode_class` | profile row set, tyre-set swap for class 2 | `init.c:72-81`, `608-623` |
| `course_ai_settings` | `D_00623DC0` vs `D_00623E00` (the +0x40 profile rows) | `init.c:989-995` |
| `drive_tables` (`func_0035EA90`) | steering/controller table row: `<2` → row 0, `≥2` → row 1 | `session.c:526-543` |
| `course_surfaces` (`func_00350A40`) | surface row: mode 0 → row 12 for surface 5, mode 1 → row 5, mode 3 → row 11 for surface 4 | `session.c:2062-2070` |
| `surface_bumps` (`func_0035F808`) | row index 15 when mode 3 | `session.c:1982-1990` |
| `pit_settings` (`func_0034A4B8`) | lo/hi pit window shifted when mode 2 | `session.c:2272-2290` |
| `model_handicap` | AI-handicap spread only when `AI_SETTINGS+0xa/+0xb` are 0 | `ai.c:2607-2619` |
| stability aids | assist mu scaled down on modes 2/3 | `aids.c:451-463` |
| steering curve pick | `PARAMS_STEER_CURVE_*` by mode 2/3 | `driver.c:183-200` |
| wheel scale | `0x00620264` vs `0x00620260/5C` on modes 2/3 | `driver.c:311-318` |
| HUD "is AI" | `ai = (mode == 2 || mode == 3)` | `driver.c:1082-1083` |
| garage record | record chosen by mode (`func_0034C968`) | `car.c:136-139` |
| phantom setup | `PHANTOM_COND+0xCBDD` copied from COND | `race_run.c:447` |

So "raise the arcade difficulty" is not what this byte does: the arcade *difficulty* picks
**which** race row (and therefore which COURSE row, hence `+0x10`) via
`gt4_arcade_race_code(car, type, difficulty)` (`arcade.c:212-226`), and the row it lands on
decides the AI level *and* the assist level *and* the opponent set *and* the surface set at once.

### A.2 What visibly changes when `ai_level` changes

Inside the model there are exactly three reads (`ai.c:877, 1138, 1147`):

1. `ai.c:1138-1140` / `1147-1149` — understeer clamp. When the slip feedback pushes
   `steer` past the tyre `peak`, **level 0 clamps `steer` to `peak`**, level ≥1 lets it stay
   over (only `over` is recorded, used by the `0x00620de7` throttle/brake cut at 1317-1330).
2. `ai.c:877-892` — off-track avoidance: only at level 0, and only when
   `AI_SETTINGS+5 & 4`, a wheel is on a surface whose `0x00622430` entry is set, and the car is
   not in corner state (`0x1e`) nor passing (`0x43`): the aim offset nudges 0.5 m per wheel
   side (`left - right`).

That is all. Nothing touches target speed, throttle or line choice directly — those move only
because the steering differs.

Isolated A/B (only `ai_level` forced, everything else including the rest of `0xcbdd`
behaviour identical; `MOON_AI_LEVEL_OVERRIDE` in a scratch copy of `ai.c` linked ahead of
`libmoon_physics.a`, so the shipped code path is untouched), 1800 frames, Tsukuba, Ka:

```
# f  car  speed  thr_req  brake  tgt    line sec state steer   aim(54) dist
  720    3   L0: 22.98 1.000 0.000 45.83  6 29  2  -0.0100 0.018 2067.04
  720    3   L1: 23.00 1.000 0.000 45.83  6 30  0  -0.0111 0.018 2067.20
 1770    5   L0: 19.92 1.000 0.000 45.83  1  4  2  -0.0341 0.061  345.44
 1770    5   L1: 19.90 1.000 0.000 45.83  1  4  2  -0.0328 0.061  345.60
```

| car | Δspeed max / mean | Δthrottle req max | Δsteer max / mean | line index changed | Δdistance after 59 s |
|---|---|---|---|---|---|
| 1 | 0.080 / 0.011 m/s | 0.000 | 0.0275 / 0.0038 | 0 | +0.198 m |
| 2 | 0.030 / 0.005 | 0.017 | 0.0269 / 0.0028 | 0 | −0.102 m |
| 3 | 0.220 / 0.020 | 0.033 | 0.0414 / 0.0101 | 0 | +0.158 m |
| 4 | 0.180 / 0.024 | 0.133 | 0.0136 / 0.0015 | 0 | −0.533 m |
| 5 | 0.130 / 0.016 | 0.067 | 0.0313 / 0.0043 | 0 | +0.147 m |

**Level 1 vs level 2 is a no-op**: forcing 1 and forcing 2 produced byte-identical trace files
(`md5 ce0b929a…` both), because both are non-zero in the three `if (!ai_level(...))` tests.
The game's own second level only exists through the *other* consumers of the byte (surface
row 15, pit window, handicap).

**Plain-language result: `ai_level` is a ±0.04 % pace lever and a state-machine nudge. It is not
a difficulty knob.** A difficulty system built on it would be a fake lever — the measured
spread (0.2 m in 350 m) is an order of magnitude smaller than any visible difficulty change,
and the same byte silently rewrites assists, surfaces, pit windows and the opponent set.
If a four-mode difficulty is wanted, `AI_SETTINGS` (A.3) is the only per-frame lever;
`0xcbdd` should be left at whatever the race row says.

### A.3 `AI_SETTINGS` at `0x00623E50` — provenance and size

| item | fact | evidence |
|---|---|---|
| address / size | `0x00623E50`, `0x164` bytes, `memset` then filled | `ai.c:2688` |
| source bytes | `D_00623FB8` (game data, 0x60+ bytes: tenths/hundredths/curve point tables) | `ai.c:2683-2757` |
| loader | `gt4_ai_settings_load(dst=0x623E50, src=0x623FB8)` (`func_00468EE8`) | `init.c:629` |
| when | once per **car init** (`gt4_car_init`), so `n` cars in a field load it `n` times with identical bytes | `init.c:629` |
| scope | one global — **every** car in **both** conductors reads the same address; there is no per-car copy | `ai.c` uses the constant, e.g. `730`, `856`, `1014` |
| post-load patch | `+0xB ← src[0x3F]`, `+0xA ← src[0x38]`, only when `func_00469468` (`session_call(0x1a0)`) is true | `init.c:632-635` |
| default profile rows next to it | `D_00623DC0` (modes 0/1) and `D_00623E00` (modes 2/3), 4 × 0x10 bytes each — *not* part of this struct | `init.c:994`, `2774` |

Because the loader `memset`s the whole block, a difficulty layer must write **after** the last
`gt4_car_init` of the race (i.e. after `gt4_race_run_open` / race setup), or its values vanish.

Live dump at race open (Tsukuba/Ka, the same race the game runs), `u8` and `f32` at each offset:

```
  +000  u8=00        +004  u8=01        +008  u8=01        +00c  u8=00
  +010  f32=15       +014  f32=20       +018  f32=8        +01c  f32=0.2
  +020  f32=0        +024  f32=10       +028  f32=0        +02c  f32=5
  +030  f32=0        +034  f32=3        +038  f32=4        +03c  f32=0.1
  +040  f32=0        +044  f32=2        +05c  f32=1        +074  f32=2
  +078  f32=0.1      +07c  f32=1        +080  f32=4        +084  f32=0.5
  +088  f32=0.5      +08c  f32=0.8      +090  f32=0.05     +094..a8  0.8 1 -0.12 -0.04 0.18 0.02
  +0f4  f32=1        +0f8..   1 1.1 1.2 1.3 1.35 1.4 1.5 1.6 1.7 1.8 1.9
  +128..   1 × 11
RAW +00 00 00 01 00   +08 00 0f 14 50   +0c 02 00 64 00   +10 32 00 1e 28
RAW +24 01 14 00 00   +28 01 01 01 01   +2c 0a 28 05 00   +30 01 32 50 00
RAW +34 01 05 00 00   +38 01 50 64 0c   +3c 04 12 02 01   +40 50 64 0c 04
RAW +44 12 02 64 0b   +48 64 6e 78 82   +4c 87 8c 96 a0   +50 aa b4 be 00
defaults 0x00623dc0: [82] [09] 0x00623e00: [64] [09]  0x00623f44=1  0x00623fd8: 100 0 100 100 1 20
```

### A.4 Every field, its reader, and its class

"live?" is measured on this race (`+0=0`, `+2=1`, `+4=1`, `+5=7`, `+8=1`, `+9=1`,
`+0xA=0`, `+0xB=0`); the gate in the "live?" column names the field that must change first.

| off | type | value | read at | what it does | live? | class |
|---|---|---|---|---|---|---|
| `+0x00` | u8 | 0 | `ai.c:730` (and `767` trace) | throttle routing: 1 = 2nd-order spring (`+0x24`/`+0x44`), 0 = 1-unit/s ramp in states 1..2 | yes | **structural** (algorithm select) |
| `+0x01` | u8 | 0 | — | loaded, never read (dead in this port) | — | dead |
| `+0x02` | u8 | 1 | `1014`, `1065-1131`, `1183` | steering mode: `0/1` = direct steer (`steer_to`, rate `profile+0x60`) with the `gain × (peak−load)/peak` scale; `≥2` = full PID below, no rate limit | yes | **structural** (algorithm select) |
| `+0x04` | u8 | 1 | `448`, `475` | second-course-line blend: `1` = blend `obj+0x2c` decays at `+0x74`/s; `0` = decays at 1/s | yes | **structural** (mode); `+0x74` is the scalar |
| `+0x05` | u8 | 7 | `856-857` | aim-offset bitmask: bit0 static line offset (`+0x78`/`+0x7C`), bit1 slip-based offset (`+0x58`/`+0x5C` of the model), bit2 off-track avoidance (level 0 only) | yes | **structural** (which behaviours exist) |
| `+0x08` | u8 | 1 | `895-903` | slip-based offset cap: 1 = cap falls `hi→lo` with `abs(car+0x58C)`, 0 = flat cap `+0x84` | yes | structural (mode); `+0x88/+0x8C` are scalars |
| `+0x09` | u8 | 1 | `2315-2318` (`section_speed`) | obstruction trim: when `obj+0x48 & 0xFF00FF00` or a side byte `0x4A/0x4C` is set, target speed `× (1 − +0x90·k)` | yes | **safe to scale** (`+0x90`) |
| `+0x0A` | u8 | 0 | `2304`, `2612` | skill-curve trim on/off (curves `+0xAC`/`+0xB8`) and handicap spread; copied from `src[0x38]` only if `func_00469468` | **no** (0) | structural (gate) |
| `+0x0B` | u8 | 0 | `322`, `2610` | corner-trim curves on/off (curves `+0xDC`/`+0xE8`); copied from `src[0x3F]` under the same gate | **no** (0) | structural (gate) |
| `+0x10` | f32 | 15.0 | `1079` | PID: slip error P | only if `+2 ≥ 2` | **safe to scale** |
| `+0x14` | f32 | 20.0 | `1086` | PID: slip error P when slip is still growing | ditto | safe to scale |
| `+0x18` | f32 | 8.0 | `1101` | PID: heading error P | ditto | safe to scale |
| `+0x1C` | f32 | 0.2 | `1105` | PID: lateral error P (× tyre peak) | ditto | safe to scale |
| `+0x20` | f32 | 0.0 | `1109` | PID: heading error P (second term) | ditto | safe to scale |
| `+0x24` | f32 | 10.0 | `732` | throttle spring stiffness — the `+0` spring only; nothing else reads it | spring only if `+0=1` | safe to scale |
| `+0x2C` | f32 | 5.0 | `1110` | PID: yaw-rate damping | only if `+2 ≥ 2` | safe to scale |
| `+0x30` | f32 | 0.0 | `1078` | PID: slip D (× car `0x4B4` rate) | ditto | safe to scale |
| `+0x34` | f32 | 3.0 | `1083` | PID: yaw/lat D | ditto | safe to scale |
| `+0x38` | f32 | 4.0 | `1100` | PID: heading D | ditto | safe to scale |
| `+0x3C` | f32 | 0.1 | `1104` | PID: lateral D | ditto | safe to scale |
| `+0x40` | f32 | 0.0 | `1108` | PID: heading D (second) | ditto | safe to scale |
| `+0x44` | f32 | 2.0 | `733` | throttle spring damping (only with `+0=1`) | spring only if `+0=1` | safe to scale |
| `+0x5C` | f32 | 1.0 | `1094-1097` | clamp on the lateral error fed to the PID (m) | only if `+2 ≥ 2` | safe to scale |
| `+0x74` | f32 | 2.0 | `477` | fall rate of the second-line blend per second | yes | **safe to scale** |
| `+0x78` | f32 | 0.1 | `864` | static aim offset (m) on line indexes 0..2,5+ | yes | safe to scale |
| `+0x7C` | f32 | 1.0 | `863` | static aim offset (m) on line indexes 3,4 (corner entries) | yes | **safe to scale** |
| `+0x80` | f32 | 4.0 | `911` | slew rate of the aim offset (m/s) | yes | safe to scale |
| `+0x84` | f32 | 0.5 | `894` | aim-offset cap (m) when `+8=0` | yes | safe to scale |
| `+0x88` | f32 | 0.5 | `900` | slip cap low knee | yes (`+8=1`) | safe to scale |
| `+0x8C` | f32 | 0.8 | `896` | slip cap high knee (offset → 0) | yes (`+8=1`) | safe to scale |
| `+0x90` | f32 | 0.05 | `2318` | fraction of target speed lost when obstructed (`+9=1`) | yes | safe to scale |
| `+0x94..+0xA8` | f32 ×6 | .8 1 −.12 −.04 .18 .02 | `2740-2741` | curve points for `+0xAC`/`+0xB8` (x = load ratio, y = trim) | only if `+0xA≠0` | safe to scale |
| `+0xAC` | curve | n=2 | `2307` | skill curve, low end | only if `+0xA≠0` | **safe to scale** (corner speed) |
| `+0xB8` | curve | n=2 | `2308` | skill curve, high end | only if `+0xA≠0` | safe to scale |
| `+0xC4..+0xD8` | f32 ×6 | .8 1 −.12 −.04 .18 .02 | `2749-2750` | curve points for `+0xDC`/`+0xE8` | only if `+0xB≠0` | safe to scale |
| `+0xDC` | curve | n=2 | `323` | corner trim, low end | only if `+0xB≠0` | **safe to scale** |
| `+0xE8` | curve | n=2 | `324` | corner trim, high end | only if `+0xB≠0` | safe to scale |
| `+0xF4` | f32 | 1.0 | — | loaded from `src[0x46]`, never read | — | dead |
| `+0xF8..+0x124` | f32 ×11 | 1.0→1.9 | `2754` | speed-trim curve x points | never evaluated | dead |
| `+0x128..+0x154` | f32 ×11 | 1.0 ×11 | `2755` | its y points | never evaluated | dead |
| `+0x158` | curve | n=11 | `2757` | built, but no `gt4_curve_eval` anywhere reads it | — | dead |

Everything above is per-frame live except the four gates (`+0`, `+2`, `+4`, `+5`, `+8`, `+9`)
which select an algorithm. There is no field that is "following distance" or "line choice" in
the sense of a scalar to tune: the line is chosen by `obj+0x1C/0x1D` through the course lines,
and the only structural choices here are the second-line blend (`+4`/`+0x74`), the aim-offset
mask (`+5`) and the steering algorithm (`+2`).

### A.5 Safe to scale vs structural — the short list

**Safe to scale for difficulty (target speed / corner commitment / aim):**

- corner speed: `+0xAC`/`+0xB8` and `+0xDC`/`+0xE8` curves, `+0x90`, `+0x9C`/`+0xA0`/`+0xCC`/`+0xD0` (the trim y points) — but only if `+0xA`/`+0xB` are raised from 0 first (`+0xA/+0xB = src[0x38]/src[0x3F]`, i.e. the difficulty layer must set them itself);
- corner commitment / how tight it hugs the line: `+0x78`, `+0x7C` (aim offset, 0.1 m and 1.0 m stock — the single biggest visible lever at 1.0 m), `+0x80` (slew), `+0x84/+0x88/+0x8C` (cap);
- second-line blend: `+0x74`;
- throttle spring (only if `+0` is switched to 1): `+0x24`/`+0x44`;
- PID (only if `+2` is raised to ≥2 — and that also removes the `steer_to` rate limit, so it is an algorithm change, not a gain change).

**Structural — do not scale, choose deliberately:**

- `+0x00` throttle spring vs ramp (changes a whole actuator model);
- `+0x02` direct steer vs PID (changes the steering controller);
- `+0x04` second-line blend mode, `+0x05` which offsets exist, `+0x08` slip-cap shape, `+0x09` obstruction trim, `+0x0A`/`+0x0B` curve trim gates.

**Dead in this port:** `+0x01`, `+0xF4`, `+0x158` and its 22 points. Do not build a lever on them.

Blockers for a four-mode design, stated plainly:

1. **The struct is one global shared by officials, phantoms and the player's ghost.** It cannot
   express "officials Hard, phantoms Medium"; it is exactly the "one setting for the whole
   field" the brief asks for, and nothing finer.
2. **Every value except the gates is inert until a gate is raised.** On the stock race
   (`+0xA = +0xB = 0`, `+0 = 0`, `+2 = 1`) the curves, the PID gains and the throttle spring do
   nothing at all; the live levers are only `+0x74`, `+0x78`, `+0x7C`, `+0x80`, `+0x84`,
   `+0x88`, `+0x8C`, `+0x90`. A mode that only scales "target speed" would have to open `+0xB`
   (or `+0xA`) to have any effect.
3. **Scale must be applied after race setup** or the per-car `gt4_ai_settings_load` memset
   erases it.

Measured cross-check of that block, real game, `MOON_AI_THROTTLE_TRACE=1`, Tsukuba:

```
ai thr: car=01cff568 req=1.00 thr=1.00 t=1.00 t34=1.00 settings=0
ai thr: car=01d00608 req=0.01 thr=0.01 t=0.01 t34=1.00 settings=0
ai thr: car=01d016a8 req=0.01 thr=0.01 t=0.01 t34=1.00 settings=0
```

`settings=0` is `AI_SETTINGS+0`, i.e. the game is on the **ramp** path, not the spring — the
spring gains are provably not in play in the shipped arcade race.

### A.6 Not verified

- No writer of `0xcbdd` other than `init.c:959` was found in the translated code, and the
  watchpoint saw none over 3000 frames; the guest functions that are still EE-executed
  (`func_0034D490` and friends) were not traced at runtime.
- The `+0xA`/`+0xB` path (`func_00469468` true) was not exercised: no race type that turns it
  on was run, so the curve-trim levers are documented from code and the loader, not from a
  measured run.
- GT Mode event races were not surveyed for their COURSE row `+0x10`; only the 110 course rows
  and 12 Arcade opens were.

## Findings C — the control levers

Measured 2026-12-05, Tsukuba, the vanilla six (two S500 `63, VW 1100, Z ACT, TODAY G, Midget II,
plus six phantoms, `MOON_PHANTOM_CAR=s500_63` so one phantom shares official 5's car). Two routes:
the real game headless on Xvfb `:99` (`--drive --race-course tsukuba`, scratch
`XDG_DATA_HOME=/tmp/dscratch`, killed by pid) for the traces, and an `LD_PRELOAD` probe that
writes **one profile field in all twelve slots** at f≈120 and leaves the game otherwise untouched.
**No source file was modified or rebuilt** for any number below. Logs: `/tmp/run3.log` (control),
`/tmp/p8_hard.log`, `/tmp/p00b.log`, `/tmp/hard_commit.log`, `/tmp/easy_pace.log`.

### C.1 The per-car surface — `profile(obj)`

`profile(obj) = GT4_U32(GT4_U32(obj+0xe4) + GT4_U8(GT4_U32(obj+0xe8)+CAR_PLAYER)*4 + 0x10024)`
(`ai.c:239-242`). The conductor holds, at `+0x10024`, six **pointers** to profile structs at
`+0xfb2c + i*0xd4` (`init.c:625-628`); each conductor has its own table, so officials
(`01d08xxx`) and phantoms (`01d1fxxx`, `PHANTOM_COND+0x10024`) are separate but identical in
content — measured, `MOON_PHANTOM_PROFILE_TRACE=1`, f=120:

```
profile table official: 01d089fc 01d08ad0 01d08ba4 01d08c78 01d08d4c 01d08e20
profile table phantom : 01d1fb2c 01d1fc00 01d1fcd4 01d1fda8 01d1fe7c 01d1ff50
official i=5 ... p18=3cd2a6c5 p1c=40400000 p20=41c80000 p60=3fc90fd9 p64=41b1c71b
                   p6c=3f800000 p70=00000000 p74=00000000 p78=00000001 p7c=3e32b8c0 p80=41055554
phantom  i=0 ...  identical on every one of those words
```

| off | type | vanilla (measured) | written by | what `ai.c` does with it | verdict |
|---|---|---|---|---|---|
| `+0x00` | f32 | **1.10** | `ai.c:2780` `f3 = row[0]*0.01`, `ai.c:2791` `× D_00623F44` | brake trim in `corner_speed()`: `trim = prof[0]*obj[0xbc]` (`318`), softens the braking need (`383-384`), and sets `spare` → the early-lift `ratio` (`411-412`) | **brake aggression.** Only read when `target < speed` (`317`) — unreachable on a flat-out field (§C.2). Safe: nothing outside the model. |
| `+0x04` | f32 | not dumped (row[1]) | `ai.c:2782` | corner-speed multiplier in `section_speed()`: `v = trim*f + base` (`2301,2312,2315,2326`) | **cornering commitment.** Safe, pace-only. Only binds when the AI actually lifts. |
| `+0x08` | f32 | **0.00** | `ai.c:2783`; also the handicap `lift` (`2626-2627`, up to −8 km/h) | `base`, a **m/s addend on every corner target** (`2300,2326`) | **pace.** This is the field GT4's own grid-slot spread uses. Safe. |
| `+0x0c` | f32 | not dumped (row[3]*5*0.01) | `ai.c:2775`, handicap `2616-2617` | steering gain in the slip feedback: `gain = prof[0xc]` (`1064`), `steer += (target_slip-lat)*gain` (`1135,1144`) | **steering response.** Live in this build because `AI_SETTINGS+2 == 0` (§A.5). Safe. |
| `+0x10` | f32 | not dumped (row[4]*0.01) | `ai.c:2784` | over-speed throttle cut: `k = 1 - prof[0x10]*over` (`1321-1324`) | lift when it over-drives the tyres. Only when `over>0` (steer past tyre peak). Safe. |
| `+0x14` | f32 | not dumped (row[5]*0.01) | `ai.c:2785` | over-speed brake add (`1326-1330`) | same trigger. Safe. |
| `+0x18` | f32 | **0.02566** | `ai.c:2779` | `aim_distance = prof[0x18]*speed` (`462`) → look-ahead | steering "nervousness". Safe. |
| `+0x1c`/`+0x20` | f32 | **3.0 / 25.0** | `ai.c:2776-2777` | aim distance at 0 speed / cap, metres (`461-465`) | look-ahead floor/ceiling. Safe. |
| `+0x24..0x54` | mixed | row[9..0x1d] | `ai.c:2793-2817` | **nothing** — no read anywhere in `ai.c` (grep) | do not touch. |
| `+0x58` | f32 | not dumped (row[0xe]*0.01) | `ai.c:2786` | front/rear grip balance in `section_speed()` (`2251-2257`) | **is the car's balance** — changes lap-time character. Reject. |
| `+0x5c` | f32 | not dumped (row[0xf]*0.2778) | `ai.c:2787` | cruise add-on in pedals cases 1/2 (`1263`), gated by the `+0x68` counter | pace, but conditional. Safe. |
| `+0x60` | f32 | **1.5708 rad/s** | `ai.c:2788` | steering rate: `steer_to` step (`532`) and the PID rate clamp (`1113-1117`) | **steering rate = how fast it can turn in.** Safe, always live. |
| `+0x64` | f32 | **22.19 m/s** | `ai.c:2790` | pit-line cruise only (`1211,1218`) | irrelevant in a race. |
| `+0x68` | u32 | **0** | `ai.c:2789` | counter the `+0x5c` bonus must beat (`1262`) | secondary. |
| `+0x6c` | f32 | **1.00** | `ai.c:2778` (=1.0), handicap `%` at `2621` | multiplies `corner_speed()`'s result (`428-435`) → `OF(0x34) *= ratio` (`1302`) = **a throttle ceiling on every AI car** | **pace.** The only pace field that bites when the car is flat out. **Downward only** (a ratio >1 is clamped by `throttle_for`, `556-558`). Safe but crude; also feeds the brake blend at `428-434`. |
| `+0x70` | f32 | **0.00** | `init.c:641-642` `(params+0x106c + params+0x1070)/params+0x103c` | brake-distance `k2` (`359,362-370`), drag iteration (`2296`) | **a physical term (aero+rolling drag), not skill.** Zero on this car → multiplying it is a no-op. Reject as a lever. |
| `+0x74` | f32 | **0.00** | `init.c:643-646` (only when `params+0x1077 == 7`) | brake-distance `k3` addend (`359,366`, `2292`) | engine-brake term, physical. Same verdict. |
| `+0x78`/`+0x7c`/`+0x80` | u8/f32/f32 | **1 / 0.1745 rad / 8.333 m/s** | `ai.c:2818-2829` | corner-exit bonus: when `abs(turn) < lim`, `v += prof[0x80]*(lim-a)/lim` (`1264-1268`) | "commit when already pointed down the line". Safe; measured inert here (§C.2). |
| `+0xa8..+0xb0` | f32 | 1.0 | `ai.c:2831-2836` | grip factor per surface (`2262`) | physical. Reject. |

Also per-car and writable, but **not** in the profile: `obj+0xb8` (skill), `obj+0xbc` (speed %),
`obj+0xc0` (style) — written by `model_handicap()` (`2623-2625`) and `player_style()`
(`2908-2913`), read at `2299-2314` and `318-321`. These are literally GT4's own AI handicap
knobs; scaling them works, but see §C.5.

**Params (`params+…`) are not driver fields, they are the car.** `+0xfd8` top speed (`2327`),
`+0x101c` assumed max decel (`368-373`), `+0xff4` per-axle grip trim (`344`), `+0x54` steering
lock (`1171-1175`). Touching any of them makes the car a different car — reject (§C.5).

### C.2 What actually bites — measured, and the surprise

The vanilla field on Tsukuba **never lifts**. From 76 side-trace samples of official 5
(`/tmp/run3.log`, f=120…690):

```
thr = 1.000 in 76 of 76 samples            (0 samples with throttle < 0.999)
st1e ∈ {0: 27, 2: 49}                      (states 3/4 = braking, ai.c:419-420: never entered)
min target 28.05 m/s   vs   max speed 27.45 m/s   →  target < speed in 0 of 76 samples
```

`corner_speed()` only computes braking when `target < speed` (`ai.c:317`), so on these cars the
whole brake apparatus — `prof+0x00`, `+0x70`, `+0x74`, the `need`/`dist2` geometry — is **dead
code**, and `ratio` collapses to `corner_speed()`'s tail: `result * k` with `result == 1.0`, i.e.
`k = prof+0x6c` blended with the engine-brake ratio (`428-434`). The AI is a full-throttle
line-follower; pace is set by engine and grip, not by its targets.

Four pokes, each confirmed to have landed and stuck (`probe: check … now 1.00000` two seconds
later), each leaving the gate numbers identical to the control for all twelve cars:

| poked | from → to | samples | gate output |
|---|---|---|---|
| `+0x08` (corner target addend) | 0.00 → **+1.0 m/s** | 264 to f=630 | byte-identical to control (officials 23.77…25.10, phantom 24.54) |
| `+0x80` (corner-exit bonus) | 8.333 → **12.5 m/s** (1.5×) | 288 to f=690 | identical |
| `+0x00` (brake trim) | 1.10 → **0.80** | 240 to f=360 | unchanged within noise (officials 25.05…25.79 vs 25.10…25.81) |
| `+0x6c` (throttle ceiling) | 1.00 → **0.50** | 636 | officials 0 %, phantoms −1…−3 % (24.54→24.28, 23.57→22.88, 25.97→25.04, 24.80→23.84); side trace `t34 1.000 → 0.666` |

That last row is the only lever with a measured pace delta, and it also pins the blend: 0.50 in,
**0.666 effective** out, i.e. `k = (k*tq + eb)/(tq+eb)` with `tq:eb ≈ 2:1` on the S500 (`ai.c:430-433`).
Sensitivity is ~0.05–0.1 % of pace per 1 % of throttle ceiling on a terminal-velocity-limited car.

**Reading of the measurement:** Easy/Hard cannot be sold as a pace change on a field like this.
±1 m/s of target and ±27 % of brake trim are literally invisible; a 33 % throttle cut buys 1–3 %.
The steering fields (`+0x0c`, `+0x60`, the aim look-ahead `+0x18/+0x1c/+0x20`) are the only ones
that are live *every frame regardless of power*, because they act on the line, not on the target.

### C.3 The proposed per-mode sets

Vanilla writes **nothing** — no snapshot, no restore, GT4's bytes and behaviour untouched.

Factors are applied to the **vanilla value of that slot** (snapshot at
`gt4_ai_profile_init` return, then `value = vanilla * m`), the same `m` for every car in both
conductors. Core set = the five fields that carry one requirement each:

| requirement | field | Easy | Medium | Hard | why this one |
|---|---|---|---|---|---|
| pace | `+0x6c` | 0.86 | 0.94 | **1.00** | measured bite; downward-only, so **Hard can never out-pace Vanilla's own AI** |
| pace at the limit | `+0x04` | 0.96 | 1.00 | 1.03 | the real corner-speed field; only felt on grip-limited cars |
| braking aggression | `+0x00` | 0.90 | 1.00 | 1.08 | moves the lift point earlier/later relative to the same 1.10 baseline |
| steering response | `+0x0c` | 0.85 | 0.95 | 1.10 | how hard it works the tyre for a given slip error |
| steering rate | `+0x60` | 0.65 | 0.85 | 1.00 | 1.57 → 1.02 rad/s on Easy: a visibly lazier turn-in, no line-follow failure |

Minimal-if-you-must-be-cheaper: **`+0x6c` + `+0x60`** only. That is the pair the measurements
support (pace that bites, steering that always bites). `+0x00` is what makes Easy *feel* timid on
a car that does lift; `+0x04` is what makes Hard *commit* on a car that does lift. Drop those two
and Easy/Hard will be indistinguishable on a Tsukuba-class kei field.

Where the difficulty layer should hook: walk both pointer tables
(`cond+0x10024+i*4`, `PHANTOM_COND+0x10024+i*4`) and write floats; the model re-reads every one
of these per frame, **no car re-init needed**. `+0x04`/`+0x08` are read only when a section is
entered (`line_advance`/`line_enter`, `ai.c:2337-2389`), so a mid-session mode change lands at the
next section boundary (≤ a few hundred ms); the rest land the same frame. Snapshot the vanilla
value per slot after `gt4_ai_profile_init` so mode changes are reversible to the byte and a
re-initialised car does not get the scaled value baked in as its baseline.

### C.4 Pace parity — why this keeps gate 1b, and what would break it

* Officials and phantoms of the same car hold **byte-identical profiles** (measured above) and
  share one profile *row* (`course+0xa0+(class<4?class:0)*4`, `ai.c:2772`). A mode transform that is
  a pure function of the mode is therefore the *same* transform on both sides of the 1:1 pair: the
  relative change cancels, which is exactly the property gate 1b measures.
* The gate's **average** clause is the safe one: vanilla measured 0.92 % apart on the full run
  (`/tmp/run3.log`, window 1500–6000). A uniform 5 % pace change moves both cars 5 %.
* The gate's **sd** clause (15 %) is the fragile one, and it is already red before any difficulty
  work: the same control run measured sd 3.12 vs 4.23 = **26.3 % apart**, and short-window runs
  read 22–52 %. A corner-only pace lever (`+0x04`) *widens* the straight/corner speed spread and
  pushes sd further; an envelope-wide lever (`+0x6c`, a throttle ceiling) leaves the shape alone.
  **Prefer `+0x6c` for Easy's pace and keep `+0x04` inside ±5 %.** Any Easy that slow-walks the
  corners while keeping straight-line speed will fail 1b on sd, not on average.
* Do **not** scale `obj+0xb8`/`obj+0xbc`: `model_handicap()` writes them per car from the race
  settings (`2606-2625`), so official and phantom values can differ before the layer touches them.

### C.5 What would read as "not GT4" and get rejected

1. `params+0xfd8` top speed, `+0x101c` assumed decel, `+0xff4` grip, `+0x54` lock — this is the
   car, not the driver; a phantom/official with a different top speed is a different car.
2. `prof+0x58` (balance) and `+0xa8..0xb0` (surface grip) — change lap-time *character*, the most
   fingerprintable thing on a results screen.
3. `obj+0xb8`/`obj+0xbc` — the race's own handicap writes them; overwriting collides with the
   game's handicap system and shows up in B-Spec/replay statistics.
4. `ai_level` (`session+0xcbdd`) — the *guest's* Easy/Normal/Hard, and it is a race-mode byte:
   15 consumers, including line choice (`ai.c:877`), the understeer clamp (`1138,1147`) and the
   low-grip trim (`2315`). Also per-conductor, so it cannot be applied to officials and phantoms
   identically.
5. `AI_SETTINGS` — per race, one global (`§A.5`), cannot express per-car and cannot be reverted
   per slot. Not the per-car layer.
6. Following distance: there is **no profile field** for it. `nearby_follow()` builds `obj+0x44`
   from hard-coded gap/closing constants (`ai.c:2060-2090`: 5 m, 8 m, 4 m, closing 5.5 m/s) and it
   is recomputed for every pair every frame (`gt4_cars_nearby`, `2107-2165`), so writing `0x44` is
   both futile and the one change most likely to look wrong. Overtaking aggression belongs in the
   bridge, not in this struct.
7. `prof+0x6c > 1.0` — no effect on the ceiling, but on a car that *does* brake it un-brakes
   (`result*k` with `k>1`), i.e. Hard overshoots. Cap it at 1.0.

### C.6 Not verified

- **No full-length mode A/B.** Four of nine attempted runs stopped emitting samples at
  f≈210–1230 (a `Segmentation fault (core dumped)` is reported for the `timeout` job, and the
  process itself lingers; killed by pid afterwards). One plain run on `grandvalley_east` never
  reached f=120. All of that is before the gate's 1500–6000 window. Every A/B number above is over
  f≤690 and is therefore **not** a gate-1b verdict; the only gate-valid figure quoted is the
  vanilla control (0.92 % avg / 26.3 % sd, full window).
- Vanilla values of `+0x04`, `+0x0c`, `+0x10`, `+0x14`, `+0x58`, `+0x5c` — no trace dumps them, so
  those rows are read from `gt4_ai_profile_init`, not measured.
- No experiment on a grip-limited car: the arcade field for Tsukuba is fixed to the kei cars, so
  "Hard commits to corners" is reasoned from `section_speed()`'s path, not measured.
- The probe is test-only and lives in `/tmp` (`probe.c`, `probe_run.sh`); nothing in the repo
  depends on it and it must not be shipped.
