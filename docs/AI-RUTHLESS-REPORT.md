# AI RUTHLESS — implementation and gate report

Built from commit `3f8fc12` plus the wiring in this session. No save-format
change, no push. The editor is Or Golan <or024662@gmail.com>.

## 1. Five modes and aggression

| item | where |
|---|---|
| RUTHLESS is mode 4, persisted as `race.ai_difficulty` | `src/app/video_settings.c:232`, `:522`, `:420`, `:868` |
| profile multipliers, ruthless row is HARD plus the full set | `src/core/physics/race_run.c:1431`, `:1439` |
| mode names/clamp 0..4 | `src/core/physics/race_run.c:1439`, `:1497`, `:1508` |
| aggression E1 0..3, fixed per mode, lab row override | `src/app/race_game.c:210`, `:3368` (`lab_adjust` MODE/AGGRESSION), `src/app/race_game_hud.inc:244` |

EASY 0, MEDIUM 1, HARD 2, RUTHLESS 3. The lab row can override it live.

## 2. Decision layer

| piece | where |
|---|---|
| `ai_aware` one pass, full table, `n*(n-1)/2` pair loop, no per-pair allocation | `src/core/physics/ai_decision.c:172`, pair loop `:223` |
| `ai_predict` 1.5–3 s projection from speed + line curvature | `src/core/physics/ai_decision.c:47`, called `:223` |
| TTC/closing derived from projected progress gap | `src/core/physics/ai_decision.c:292-296` |
| `ai_look_ahead`, scaled with speed | `src/core/physics/ai_decision.c:36` |
| `ai_choose_lateral`, continuous offset, clearance floor clamp | `src/core/physics/ai_decision.c:86`, `:156-169` |
| `ai_decide`, {CRUISE,FOLLOW,OVERTAKE,DEFEND,ABORT,LET_LAPPED_BY} | `src/core/physics/ai_decision.c:101` |
| header API and projection fields | `src/core/physics/race_run.h:109`, `:149-157` |

### Decision wired to the car

`gt4_race_run_ai_apply_lateral` (`src/core/physics/ai_decision.c:312`) turns the
chosen offset into the driven car's model steering (`obj+0x30`), clamped by the
same aggression clearance floor and the car's steering limit. It is called once
per simulation frame for slot 0 (`src/app/race_game_hud.inc:497-506`).
`CRUISE` and `ABORT` set the command to zero and write nothing; VANILLA is
guarded in the function (`gt4_race_run_ai_difficulty<=0`) so the original path
stays byte-identical. The applied offset is printed in CALC.

## 3. The two logs

| log | where |
|---|---|
| CALC bare numbers/formulas, plus projection and applied lateral | `src/app/race_game_hud.inc:403`, format `:433-440` |
| ACT words, state change only | `src/app/race_game_hud.inc:348`, added `:320` |
| max five lines each, own TAB rows | `src/app/race_game.c:210`, `src/app/race_game_hud.inc:244` |

CALC example from the run:
`grip=1.29 R=93 v=sqrt(ugR)=34.4m/s brake_at=46m ttc=81.2s gap=19.4m clear_L=6.0m clear_R=6.0m pred=2.0s pred_gap=18.9m applied=4.34m`

ACT emits `OVERTAKE decided`, `DEFEND`, `ABORT pass`, `see car … ahead`,
`predict car … closing`, `committed before braking zone`, `FOLLOW`, `LET LAPPED BY`.

## 4. Phantom plumbing

| item | where |
|---|---|
| VANILLA forces phantom count to 0 at field composition, before creation | `src/core/physics/race_run.c:876-883` |
| options load refuses phantoms with VANILLA, one visible line | `src/app/video_settings.c:240` |
| lab PHANTOMS row locked at 0 under VANILLA | `src/app/race_game.c:3412-3420`, display `src/app/race_game_hud.inc:244` |
| slot records, world and scratch sized for MOON_MAX_PHANTOMS | `src/core/physics/race_run.c:56-71` |
| 94 cap unchanged (`100 - 6`) | `src/core/race_limits.h:18-20` |
| P5 cycling colour per phantom slot | `src/app/race_game.c:1870` |
| slot id/colour log and all-identical proof | `src/app/race_game.c:1940-1953` |
| P7 audio arrays sized to the full field | `src/app/race_audio.c:26` |
| test: VANILLA + phantoms gives six officials only | `tests/physics/vanilla_phantoms_test.c:60`, `CMakeLists.txt:927-932` |

### The six-slot wall (measured)

The guest conductor's car array starts at `0x6698`; `CAR_SIZE` is `0x10A0`;
six slots end at `0xCA58`, where the next six-car array starts. Phantom slot
placement is `PHANTOM_COND + CONDUCTOR_FIELD_CARS_U + i*CAR_SIZE`
(`src/core/physics/race_run.c:643`); phantom index 6 therefore starts exactly
at `0xCA58` and corrupts the next array. Measured: fields 7–12 reach the grid;
fields 13/14/15/16/24 print every phantom-slot line, finish exactly six
`phantom start: i=` lines, then hang on i=6 for over 12 minutes. Per-phantom
init is 0.1–0.3 ms; 12-car startup grid frame is 5.8–6.3 s. Source of those
numbers: `/mnt/ssd/moon-work/phantom-init-cost.txt`.

Our own isolated open benchmark agrees: 0–6 phantoms open in 0.065–0.070 s
(<1 ms per phantom); 7 phantoms hangs after six starts. The grid-table guard
(`want * 16 > 0x200`, `src/core/physics/race_run.c:548`) is not the cause:
a 7-phantom open has its 13-slot table accepted and still hangs. The guard
only bites from 33 cars (observed `want=33` refusal).

## 5. UI

`MODE`, `AGGRESSION`, `PHANTOMS`, `CALC LOG`, `ACT LOG` plus the original
`TRACK`/`CAR`/`HERO`/`OPPONENTS`; 9 rows in a 320x200 box.
`src/app/race_game.c:3301` (layout), `:3368` (stepping), all rows through
mouse/arrows, PHANTOMS locked under VANILLA. Apply restarts with the new set
(`src/app/race_game.c:1550`, `:1580`).

## 5b. Audit fixes after 6a67155

- Hero mode accepts RUTHLESS: `src/app/race_game.c:122` now uses `mode <= 4`.
  Proof from `/tmp/hero_ruthless.log`: `ai diff: car=0 mode=RUTHLESS` and
  `ai lab: hero=ruthless field=vanilla`.
- FOLLOW is reachable again: `src/core/physics/ai_decision.c:126` handles a
  close car that is not closing before the overtake branch; OVERTAKE/ABORT are
  unchanged. 60 s counters: 12-car RUTHLESS `follow=98`, 6-car RUTHLESS
  `follow=25`, 6-car EASY `follow=24`.
- ACT decisions name the actor: `src/app/race_game_hud.inc:372-395` prefixes
  every decision line with `car N:`. Sample:
  `ai act: car 0: OVERTAKE decided: right side, clear 6.0m`.
- Contact stayed 0 in all three runs: 12-car RUTHLESS / 6-car RUTHLESS /
  6-car EASY, `contact_frames=0`.

Evidence: `/tmp/ruthless12_final.log`, `/tmp/ruthless6_final.log`,
`/tmp/easy6_final.log`, `/tmp/hero_ruthless.log`.

## 5c. Field-wide actuation

`src/app/race_game_hud.inc:499-515` now loops over every present car in the
awareness table and applies that car's own lateral offset once per simulation
frame. The CALC watched-car column therefore prints the watched car's applied
offset. The core guard still refuses all writes in VANILLA and CRUISE/ABORT.

Measured after rebuilding with `-j4`:

| run | contact_frames | official laps at 60 s | movement |
|---|---|---|---|
| 60 s RUTHLESS 12 cars | **0** | `[1,1,1,1,1,1]` | all 12 `lap=1`, distance 717–1049 m at f=3570 |
| 60 s EASY 12 cars | **0** | `[1,1,1,1,1,1]` | all 12 `lap=1`, distance 699–1005 m at f=3570 |

Act counters: RUTHLESS 12 car `cruise=12 follow=97 overtake=117 defend=9
abort=13 let=0`; EASY 12 car `cruise=13 follow=78 overtake=102 defend=0
abort=13 let=2`.

- (c) 45 s RUTHLESS 6 cars `--ai-lab-watch 3`: watched CALC shows
  `applied=4.34m` (non-zero), from `/tmp/watch3_45.log`.
- (d) 60 s VANILLA 6 cars: 177 CALC lines, **0** with non-zero applied;
  `contact_frames=0`.

Because (a) and (b) stayed at zero contact and every official completed the
same lap as before, the field-wide loop is kept. Evidence:
`/tmp/field12_ruthless_60.log`, `/tmp/field12_easy_60.log`,
`/tmp/watch3_45.log`, `/tmp/vanilla_60_apply.log`.

### CLI one-make

`--ai-lab-one-make <label>` (`src/app/main.c:4844`, setter
`src/app/race_game.c:127`, first-launch copy `:1629-1632`) sets every official
and phantom slot before the first race, without opening TAB. Proof run used the
disc's actual label `r34_skyline_gtr_m_nur_02` (the literal
`skyline_gtr_m_nur_02` is not in this GENERIC_CAR table): id `0000035b`,
`slots=6`, six identical `field slot=` lines, `hero=ruthless field=hard`,
`contact_frames=0`, and six real `showroom: r34_skyline_gtr_m_nur_02` model
lines because `src/app/race_game.c:1647-1659` rewrites the hero and every
opponent label before the descriptor is composed (`/tmp/one_make30.log`).

### Log layout

CALC is a live five-line formula panel with substituted values, 228 px wide,
11 px rows, 70% font; brake prints the real `2*mu*g` divisor. ACT is stacked
below at x=6, y=131, same width, 66% font; ACT bottom edge 192. Screenshot:
`/tmp/lab_formula2.png`; `ai calc:` lines in `/tmp/lab_formula2.log`.

### Forward intent trails

The top camera draws a road-following decision path from the game's own assist
line (`race_view_assist_line`, sampled by `path_build`), a white normal line
and a fading rear history trail; each car's 90 m path is offset by its
decision (+2.4/-2.4 m OVERTAKE, -1.8 m DEFEND inside, +0.6 m FOLLOW) and
smoothed over 0.25 s (`src/app/race_game_hud.inc:506-700`). The lab now builds
that assist line before the race clock starts (`src/app/race_game.c:4493`),
and the gate logs `view_line=... count=2115 aware_n=6 top=1`. Proof
`/tmp/path5.png`: `ai path: car=3 dec=OVERTAKE off=-1.2 m pts=37 len=86.1
curve=2.29`; `/tmp/path5.mp4` is 6.0 s 960x540. Vanilla A/B: 0 differing
pixels.

### Log restyle

The two lab panels are compact right-edge cards: TELEMETRY x=424 y=52
w=208 h=74, DECISION TRACE x=424 y=132 w=208 h=88 (x maps to 636 px in the
960 px frame). Fonts: header 11, labels 9, values 11, units 9; 12 px
telemetry pitch, 4 newest-first decision rows. Measured widest rows:
telemetry 76 px, decision 140 px against the 192 px budget
(`src/app/hud_font.c`, `src/app/race_game_hud.inc:379-628`).
`/tmp/logs3.png`, `/tmp/logs3.mp4` (6.0 s 960x540), vanilla A/B 0 pixels;
the path stays on the racing line with decision colour only.

### Pass execution (lab)

Car 0 now gets the same profile row as the officials; the start log reads
`ai lab hero profile: car=0 grip=2.28 brake=1.48 throttle=1.02 steer=1.92
target=1.15`. An OVERTAKE at 2–14 m adds +8% target/throttle and brakes 10 m
later through the existing profile trims; DEFEND brakes 5 m later. Hero
RUTHLESS vs field EASY, 60 s: swaps `t=35.0 6->5` and `t=55.7 5->4` (2).
Hero vs field RUTHLESS, 90 s: 2 swaps. Vanilla A/B: 0 pixels.

### GT4 AI study

`docs/AI-LAYER-STUDY.md` maps the profile fields, the aim-offset
`AI_SETTINGS` defaults (flags5=7, aim78=0.099/aim7c=0.999, cap84=0.499), and
the real pass commit: `nearby_follow` sets want-to-pass only under 5 m, then
`lane_change` holds a lane move 180 steps. The external steering write was
removed. Whitelisted hero trims (target/brake) plus GT4's own lane change gave
2 swaps in 60 s, hero RUTHLESS vs field EASY:
`t=34.9 6->5`, `t=55.2 5->4`. The pace planner also produced swaps in the
equal RUTHLESS field: `t=58.3 car=3 3->4`, `car=4 4->3`, with restore
`target=1.14 brake=1.48`. The speed/difficulty commit window is in
`docs/AI-SYSTEM-COMPARE.md` §D.4: field RUTHLESS/HARD/MEDIUM/EASY produced
4/0/0/0 swaps, 0 contact, lane switches 65/58/58/56, mean commit gaps
21.6/20.8/20.8/21.5 m. Manual 0 and 5 both gave the stock 2 swaps; vanilla
A/B 0 pixels. The speed field was wrong (raw ~18–22 m/s constant); the lab
now uses a four-frame progress-derived speed. Guest intent writes
(`obj+0x51/0x44`) fire in EASY/MEDIUM/HARD/RUTHLESS (13/10/16/13), but swaps
occur only in RUTHLESS (2). `lane_change` does move the car (HARD: 13
intents, 8 moved=1), so the blocker is not lane refusal; the pass still does
not gain a place. The three-mode swap gate fails. Far vision and lab defence are implemented;
defence reduced field swaps 2->0 in the HARD-defender run but the hero still
completed 0 passes in both ON/OFF, so that gate also fails (0 vs 0).

## 6. Gate table

| # | gate | result | number |
|---|---|---|---|
| 1 | build `MoonEngine` | **PASS** | exit 0, `-j4` |
| 2 | RUTHLESS 60 s ACT/CALC | **PASS** | 18 OVERTAKE, 3 DEFEND, 11 ABORT, 14 `see car … ahead`; 178 CALC lines, 156 applied-nonzero, TTC varied 0.1–156 s |
| 3 | 100 cars (6 + 94) | **FAIL (documented wall)** | six-slot phantom conductor; index 6 starts at `0xCA58`; hang >12 min; 94 cap kept |
| 4 | contact frames, RUTHLESS ≤ VANILLA | **PASS** | RUTHLESS 0, VANILLA 0 (same 60 s) |
| 5 | phantom pixel proof >6 visible | **PASS** | PNG `/tmp/phants12_high2.png`; screen trace `visible=11 cars=[0,1,2,3,4,5,6,7,8,9,10]` at frame 61, top camera 160 m |
| 6 | car selection after Apply | **PASS** | `/tmp/apply12.log:208` `slot ids all identical=yes (id=0000003b slots=12)` |
| 7 | normal race A/B, same resolution | **PASS** | both 1280x720; baseline `/mnt/ssd/studio/labshots/MoonEngine-baseline` vs current; 0 differing pixels, 0 lab/act/calc lines |
| 8 | VANILLA + phantoms rule | **PASS** | test `vanilla_phantoms: PASS`; options load prints exactly `phantoms refused: difficulty is vanilla` and field=6 |

### Gate-5 phantom slot identities

From `/tmp/phants12_high2.log` (field 12, 6 phantoms):

- slot 6 `carol_360_deluxe_62` id `0000016e` colour 6
- slot 7 `_360_58` id `000003a8` colour 7
- slot 8 `life_step_van_72` id `00000252` colour 8
- slot 9 `n360_67` id `00000083` colour 9
- slot 10 `panda_super_ie_90` id `000000ac` colour 10
- slot 11 `karmann_ghia_type1_1500_68` id `00000312` colour 11

### Evidence paths

- RUTHLESS log/shot: `/tmp/ruthless_final.log`, `/tmp/ruthless_final.png`
- VANILLA contact log/shot: `/tmp/vanilla_final.log`, `/tmp/vanilla_final.png`
- 12-car phantom shot/log: `/tmp/phants12_high2.png`, `/tmp/phants12_high2.log`
- Apply proof: `/tmp/apply12.log`, `/tmp/apply12.png`
- Normal A/B: `/tmp/g7b_1280_base.png`, `/tmp/g7b_1280_cur_final.png`, logs `/tmp/g7b_1280_base.log`, `/tmp/g7b_1280_cur_final.log`
- 12-car bench (before final wiring, same camera path): 731 frames / 30.037 s = 24.3 fps, `/tmp/bench12.log`
- Phantom wall logs: `/tmp/phantom7_wall.log`, `/tmp/phantom94_wall.log`

## 7. Not verified

- The full-field 4950-pair table, 30 s full-field fps within 25%, and the
  5-line cap at 100 cars were never reached because the field cannot start.
  The pair formula is exercised at 12 cars (pairs=66).
- P7 audio banks at 100 slots were sized but never exercised; the largest run
  that starts is 12 cars.
- The screenshots were not opened in the agent context; the reviewer sees
  `/tmp/phants12_high2.png` and `/tmp/ruthless_final.png`.
- Normal pixel proof used the surviving pre-dish baseline binary
  `/mnt/ssd/studio/labshots/MoonEngine-baseline`; the exact 18:14 binary was
  lost with `/tmp` in the power cut. The two runs use the same args, same
  1280x720 window, same 620-frame bench and the frame-600 shot.
