# DISH — garage badge + donor stats (engine swap shown in GT Mode)

MODE: BUILD. One goal: a swapped owned car is visible AS swapped in the garage, and its
numbers are the donor engine's.

Read first: `docs/vulcan4/GARAGE-BADGE.md` (measured on the real path today) and
`docs/vulcan4/ENGINE-SWAP-DESIGN.md`.

## What already exists — use it, do not build a second of anything

- Swap registry, per owned garage slot: `src/app/engine_swaps.c` / `.h`, persisted at
  `~/.local/share/MoonEngine/engine-swaps.ini`. API already used by `main.c`.
- The race path swaps engine + gearbox and re-opens the sound bank from the donor label:
  `src/core/physics/race_run.c` (swap block, `build_donor_params`) and
  `src/app/race_audio.c` (~485-492). Proven: the swapped Ka and a real R34 both open
  `engine=21609 variant=4 layers=6/3/8`.
- Badge art, already drawn and approved by the captain, hand-written, no generation:
  `src/app/assets/engine_swap_cog.svg` plus PNG cuts `src/app/assets/ui/cog_{32,24,16}.png`.
- A lab fixture that puts a car in the save: `MoonEngine <disc> --seed-car ka_01`
  (slot 1). Today that car reads 62 HP in the garage.

## Step 1 — REPORT BEFORE EDIT

The garage list builds each owned car and prints its HP. State the exact `file:line`
that produces the per-row power number, and the exact `file:line` where the row's icon
column is drawn, before writing any code. If the row HP does not come from the car's
engine data, or the icon column is not drawable without rewriting the authored table,
STOP and report that — it changes the dish.

## Step 2 — the numbers must be the donor's

When a car is built for garage/menu display and its `garage_index` has a swap in
`engine_swaps.ini`, build it with the donor's engine row (same source the race path
uses), so the row HP and the car's stat screen show the R34 figures instead of 62 HP.

Constraints:
- Do NOT change the save format. If this genuinely needs a save change, stop and report.
- If the engine row is swapped, the sound bank must still be opened from the donor
  **label** (`race_audio.c` already does this) — the earlier hang came from writing a
  car key into the engine slot. Do not reintroduce that.
- Cars with no swap must build exactly as today.

## Step 3 — the cog on the row

Draw `cog_24.png` in the icon column of every visible garage row whose slot has a swap.
Use the engine's existing image/texture path and the engine's existing 2D draw for menu
overlays — do not add a new renderer and do not paint after the frame from the app layer.
The cog must scale with the menu's virtual resolution like the rest of the UI.

## Gates (all of them, in one report)

1. `--seed-car ka_01`, then `engine-swaps.ini` with `slot 1 35b r34_skyline_gtr_m_nur_02`.
2. Live path, headless is fine: Xvfb + `xdotool` (recipe in GARAGE-BADGE.md), GT Mode →
   Home → Garage.
3. **Log line** printing the row's power for slot 1: it must be the donor's power, not 62.
4. **Two PNGs**: the same garage crop with the swap line present and removed. Report the
   changed-pixel count and the diff bounding box; pass = non-empty bbox inside the icon
   column of row 1 only.
5. Vanilla gate: with `engine-swaps.ini` absent, that same crop must be pixel-identical to
   the "removed" capture. Report the count (must be 0).
6. Targeted test only: `engine_swaps_tests`. Do not run the full suite.

## Opt-in law

No swap recorded = untouched original behaviour. The feature is off by default and
nothing about vanilla garage drawing may change.

## DON'T BREAK

The studio room, the launcher, the race path (`race_run.c` swap + `race_audio.c`), the
save format, `--seed-car`, `--engine-donor`, the CLI, and the existing tests.

## Right to refuse

If a step cannot be done honestly — the number does not come from the engine, the column
cannot be drawn without rewriting the authored table, the row rects are not reachable —
say why with `file:line` and stop. Never ship a knob that does nothing; never finish on a
tree that does not build.
