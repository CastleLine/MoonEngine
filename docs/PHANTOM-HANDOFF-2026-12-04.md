# Phantom opponents — handoff, 2026-12-04 (parked for the captain's playtest)

## Where it stands

The six extra cars (phantoms, field 7..12) now drive like the normal opponents in every
measurable way we can see headlessly. All work is on `main`, uncommitted until this park.

**Fixed this session**
1. **Wrong racing line.** `make_phantoms` hand-wrote `obj+0x1c = 6` — the grid/middle line, not a
   racing line. Every phantom drove line 6 and scrubbed speed in corners while the officials ran
   1..4. Now the driving plan (0x1c/0x1d/0x1e/0x1f) is copied ONCE at spawn from the official the
   phantom was cloned from. Per-frame copying was tried and reverted: it made them unnaturally smooth
   (sd 3.3 vs 6.2).
2. **No rival.** The rival-speed read (`ai.c:1226`) is bridged to the real car ahead, so phantoms lift
   behind a car instead of driving as if alone.
3. **Lap runaway.** Phantoms counted laps past the flag (lap 5 on a 3-lap race). Now the lap word
   freezes only once the officials' own finish flag is set; distance keeps growing.
4. **Sort order.** Finished cars sort above racing cars; no more phantoms stealing P1-P6 a lap early.
5. **Windows cross-build unblocked** (pre-existing, not ours): missing `size_t` include plus five
   updater stubs that `main.c` calls but the Windows release branch never defined.

**Measured (Linux, same sources as the Windows exe)**
- same car: phantom 20.59 vs official 20.76 m/s = **0.80% apart**, sd 2.1% apart (automated lock)
- full 3-lap race, same car: **1.87% apart** on average, 21.9% apart on smoothness
- following vs clean air: 10.22 vs 17.35 m/s (they slow behind a car)
- lap/finish gate over a 5-minute race: PASS, no crash, 12 distinct places

## The tools (all Caine's, not the chef's)

```
tools/phantom_verify.sh [course] [laps] [car]   # race + every gate in one command
tools/pace_check.py  <log>                      # pace band, same-car 1:1, place jumps
tools/lap_check.py   <log> --laps N             # runaway laps / early finish
tools/phantom_pace_run.sh <log>                 # one race, traced
./build-linux/phantom_pace_tests <disc>         # the engine-side lock (registered as `phantom_pace`)
```

## What is NOT done

- **Overtaking / traffic.** Three designs failed and were reverted (documented in the
  `moon-engine-phantom-field` skill). Root cause: a phantom has no physical car, so the game's
  `lane_change()` "hold 180 frames and cut throttle" punishes a pass it can never complete. The
  authentic fix is a single 12-car conductor — the rewrite `race_limits.h` warns about. Boss's call.
- **AI difficulty dial.** Boss asked for it "later, not now". `ai_level` (`session+0xcbdd`) and
  `AI_SETTINGS` (`0x00623e50`) are untouched on purpose.
- **Results screen** was never reached headlessly: the `--drive` autopilot gets stuck (player lap 1,
  total frozen). The board order is verified in the trace, not in the UI.

## Playtest build

`\\10.100.102.11\SSD\moon-win\build-phantom\MoonEngine.exe` (18,831,313 B, PE32+ x86-64, release).
Built with the mingw toolchain, `MOON_DEV_BUILD=OFF`, `-DPython3_EXECUTABLE=/usr/bin/python3`.
Never launched on this machine (the captain asked).

## Next session, in order

1. Captain's verdict from the playtest.
2. If traffic is wanted: one 12-car conductor (big) or accept "they follow, they don't pass".
3. Then the difficulty dial.
