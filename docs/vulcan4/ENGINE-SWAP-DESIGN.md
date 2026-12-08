# Engine swap — what works, what is next

Status 2026-12-08. Everything here is **lab only** (AGENTS.md lab rule): the
product path stays vanilla until the captain says otherwise.

## Proven, measured

| Piece | Evidence |
|---|---|
| Each car has its OWN engine row: 721 cars, 717 distinct engine ids, 0 shared | `gt4spec --parts <label>` over every label in `gt4car_survey` |
| Engine identity = one 8-byte SpecDB key at garage entry `+0x38`; torque = 24 floats at ENGINE block `+0x6c`, rpm axis at `+0x0c` | trace `engine: car=0 key=... tq_peak=474.3@461` |
| A donor can be fully parameterised from its car key (garage -> record -> params) | `build_donor_params()`, `race_run.c` |
| Swap moves torque curve + rev limit + gear ratios + gear count | kei stock 117.9 km/h -> kei + R34 185.3 km/h (flat throttle, High Speed Ring 60 s) |
| Swap moves the SOUND: donor label + donor engine row soundNum | kei + R34 prints `race audio: car 0 engine=21609 variant=4 layers=6/3/8`, identical to the R34 running itself |
| Only car 0 is touched; AI cars keep their own banks | cars 1..5 logged their own ids (43404 / 21701 / 21701 / 33206 / 40901) |
| Donor selectable by NAME | `--engine-donor r34_skyline_gtr_m_nur_02` -> `donor name ... -> car 859` |

Flags (lab): `--engine-donor <car name>`, `--engine-donor-key <hex car id>`,
`--engine-swap <grid slot>` (old path), `MOON_LAB_FULL_THROTTLE=1` (holds the
player flat out for measurement), `MOON_ENGINE_TRACE=1`,
`MOON_ENGINE_ACCEL_TRACE=1`.

Video: `tools/lab_video.sh` (`REC_AT=<kmh>` waits until the car is past the
rolling start's ~50 cap before recording; a fixed delay records the parade lap).

## What is NOT done

1. **It does not stick to the captain's own car.** Today the swap comes from a
   command line flag. It must be a property of one owned garage entry, so the
   same model elsewhere stays stock.
2. **No marker in the UI.** The garage screen should say "engine swapped: R34"
   and the dealer/garage should show the power figure of the swapped engine.
3. **Autopilot throttles a stronger engine down** (`ai.c:752 throttle_hold()`),
   so AI-driven tests read 85.6 where flat throttle reads 185.3. Only matters for
   the lab and for AI cars; a human driver is unaffected.
4. **No credits/rules layer.** GT Auto-style pricing, eligibility, drivetrain
   compatibility all still open.

## Next slice — pin a swap to an owned car

Constraint from the captain, verbatim: *"Its per ur owned! Car. Not like the kei
car in general. Only ur owned one!"*

Plan (no save rewriting, no guest heap poking):

1. The GT-mode garage already knows owned entries — `menu_split_owned(mn, i,
   body, &color)` in `main.c` enumerates them, and the race builder carries
   `d.owned_car[0]` for the player's entry.
2. Add a Moon-side registry, `<user>/MoonEngine/engine-swaps.ini`, one line per
   owned entry: `<save-slot>.<garage-index> = <donor car key>`.
3. When GT mode builds the race for the player's entry, look the index up; if a
   donor is recorded, call `gt4_race_run_engine_donor_key(donor)` for that race
   only. No entry, no swap - every other car of the same model stays stock.
4. Marker: `gt4_race_run_engine_donor_car()` is already the "this car has a swap"
   answer for the UI; the garage row prints "engine swapped: <donor name>".
5. Gate: same car, two owned copies, one swapped - the other must measure stock
   (that is the test that proves it is per-car, not per-model).

## Traps found the hard way

- Writing the donor's CAR key into garage slot `+0x38` makes the audio layer
  fetch nothing (`engine=00000`); the next attempt hung race setup entirely.
  The slot must keep the car's own engine row - override the *bank* instead.
- The donor's parameter build must NOT borrow the ratings' scratch
  (`0x01d00000`); it is live during a race and borrowing it froze the field at
  0 rpm. It uses `0x01e40000+`.
- Recording must start after the rolling start's speed cap, not on a timer.
