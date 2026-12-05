# AI difficulty — COMPLETE feature inventory

Every AI capability raised in this project's discussion, in one list. The
difficulties are then only a mapping: which rows are ON, and at what value.
"Ours" = our layer. VANILLA always means GT4's own AI with zero writes, so it
owns none of these rows.

Nothing here is agreed yet — the mapping columns are Caine's proposal only.
Captain chooses. Files are the memory; this doc is the source of truth.

## 1. Field / phantom plumbing (not behaviour, but part of the difficulty system)
| # | feature | notes |
|---|---------|-------|
| P1 | one field-wide difficulty setting | officials and phantoms get the same mode, never mixed |
| P2 | officials never converted to phantoms | only their driving inputs change |
| P3 | phantom physics 1:1 with vanilla cars | measured 0.20% / 0.80% pace delta; exceptions: contact, awareness |
| P4 | phantom cars rendered with a real body | currently invisible on track |
| P5 | phantom identity: own colour/label | currently clones, so standings look duplicated |
| P6 | phantoms spawn on the lab's first launch | today they only appear after an Apply |
| P7 | phantom engine audio bank | done earlier (12 banks on a 12-car field) |

## 2. Awareness / vision
| # | feature | what it does |
|---|---------|--------------|
| A1 | look-ahead cone | scans the line 1.5–3 s ahead, scaled with speed, not a few metres |
| A2 | rival prediction | projects each visible car forward from speed + line; derives time-to-collision |
| A3 | full grid awareness | sees player + officials + phantoms — the 6×6 cross-product pair loop |
| A4 | alongside check | never turns in at an apex with a car beside it |
| A5 | slipstream awareness | tucks in behind on straights; pulls out only with room |
| A6 | lapped-car handling | does not fight a lapped car; passes and continues |
| A7 | gap + want-to-pass reading | GT4's own `0x43` gap, `0x44` want-to-pass, `0x49..0x4C` clearance (exists already, wired only for officials) |

## 3. Overtaking
| # | feature | what it does |
|---|---------|--------------|
| B1 | side chosen by clearance | measured room, not "two lanes toward the corner" |
| B2 | continuous lateral offset | takes any offset across the road, no discrete lane jump |
| B3 | commit before the braking zone | starts the pass on the straight, not beside the victim at turn-in |
| B4 | abort when the gap is too small | backs out and re-attacks instead of leaning on anyone |
| B5 | late braking into a gap | brakes at the last point that still leaves room to complete the pass |

## 4. Defence
| # | feature | what it does |
|---|---------|--------------|
| C1 | single legal block | one move to cover the inside per corner, then holds it |
| C2 | inside-line cover | takes the inside on approach when a faster car is close |
| C3 | crowding | positions to force the rival to lift, without contact |

## 5. Pace and car control
| # | feature | what it does |
|---|---------|--------------|
| D1 | computed corner speed | v = √(μgR) from grip and curvature |
| D2 | planned braking | computes its own brake point instead of reacting late |
| D3 | the five profile fields | +0x6c throttle ceiling, +0x00 brake trim, +0x60 steer rate, +0x0c steer gain, +0x04 corner-speed addend |
| D4 | trail braking / full-width exit | uses the whole track, brakes into the apex |
| D5 | no rubber-banding | skill only; being behind grants no speed |
| D6 | corner-mode drive tables | GT4's own per-corner steering/grip rows driven by the course mode byte |

## 6. Character / fairness
| # | feature | what it does |
|---|---------|--------------|
| E1 | aggression level 0–3 | risk appetite for passes, defence and crowding |
| E2 | mistake rate | tunable small errors so it reads as a driver, not a machine |
| E3 | contact floor | never deliberately steers into a car; keeps ≥1.2 m projected clearance |
| E4 | decision log | on-screen feed of what it decided and why (lab) |
| E5 | per-car difficulty in the lab | hero mode separate from the field mode (exists today) |

## Proposed mapping — captain to confirm or rewrite
| mode | rows ON |
|------|---------|
| VANILLA | nothing — GT4's own AI, zero writes |
| EASY | D3 weakened · D1 weak |
| MEDIUM | D3 · D1 · A1 short · B1 · B2 |
| HARD | MEDIUM + A2 · A3 · A4 · B3 · B4 · C1 · C2 · D2 |
| RUTHLESS | HARD + A5 · A6 · B5 · C3 · D4 · D5 · E1 at 3 · E2 at 0 |

## Open decisions
1. Does EASY get any awareness at all?
2. Where does B4 (abort) switch off — HARD or RUTHLESS?
3. RUTHLESS mistake rate: small (human) or zero (perfect)?
4. Aggression fixed per mode, or a separate dial on top of the mode?
5. Player-facing name: "RUTHLESS" or something GT-flavoured?
6. Do the phantom plumbing rows (P1–P7) count as difficulty features or as
   separate bug fixes that every mode gets?
