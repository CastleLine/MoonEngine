# DISH — Ruthless difficulty + the AI lab revamp

FOR REVIEW. Not dispatched. Read `docs/AI-DIFFICULTY-FEATURES.md` first: that
file is the feature inventory and the agreed mapping. RUTHLESS has everything.

## Scope
Lab-only (`--ai-lab`) plus the persisted `race.ai_difficulty` setting. Normal
races must stay byte-identical — that is a gate, not a promise.

## 1. Five modes, aggression-driven
Add `RUTHLESS` as mode 4 (index 4, value 4 in `race.ai_difficulty`), on top of
VANILLA / EASY / MEDIUM / HARD. Each mode = the row set agreed in the inventory
doc. Aggression (E1 0–3) is fixed per mode: EASY 0, MEDIUM 1, HARD 2,
RUTHLESS 3, and is also exposed as its own lab row so it can be overridden live.

## 2. The decision layer (new code, gated)
- `ai_aware`: one pass per frame building a table of every car (player,
  officials, phantoms) with position, speed, heading, lateral offset, and the
  line index it is on. This is the 6×6 cross-product — no per-car-kind loops.
- `ai_predict`: project each car 1.5–3 s forward from speed + line curvature;
  derive TTC and closing rate per pair.
- `ai_look_ahead`: sample the racing line ahead, scaled with speed (A1).
- `ai_choose_lateral`: continuous offset 0..track width maximising clearance
  while minimising time loss (B1, B2).
- `ai_decide`: turns the above into one of {CRUISE, FOLLOW, OVERTAKE, DEFEND,
  ABORT, LET_LAPPED_BY} with a reason and a margin number.
- Existing five profile fields stay the only writes into the guest (D3); the
  new layer only *chooses inputs*, it never writes guest memory beyond those
  five fields.

## 3. Two separate logs (the captain's request)
Both drawn in the lab, both switchable with their own row in the TAB menu.

**CALC log** — the arithmetic, one line per decision frame:
`grip=1.02 R=64 v=sqrt(ugR)=25.5m/s brake_at=41m ttc=1.9s gap=12.4m clear_L=3.2m clear_R=0.8m`
Every number read from the model or computed in front of the reader. No prose.

**ACT log** — what it is *doing*, in words, newest last:
`see car 5 ahead (gap 12m)`
`predict car 5 slow 8 km/h, closing`
`OVERTAKE decided: right side, clear 3.2m`
`committed before braking zone`
`DEFEND: covering inside, one move`
`ABORT pass: clearance 0.4m < floor`
Each line is emitted only when the state actually changes (no repeats).

## 4. Phantom plumbing (P1–P7)

**VANILLA + PHANTOMS IS FORBIDDEN — engine rule, not a lab rule.** This must be
implemented once, in the core, so it holds everywhere (lab, normal arcade race,
options load, replay, any future caller):

- if `race.ai_difficulty` resolves to VANILLA, the phantom count is forced to 0
  at the point the field is composed, before any phantom car is created;
- `race.phantoms=1` combined with VANILLA is refused at options load with ONE
  visible line `phantoms refused: difficulty is vanilla` and the run proceeds
  with the six officials only — no silent failure;
- the lab's PHANTOMS row greys out at 0 under VANILLA with the same reason, but
  that is only the UI mirror of the engine rule, not the rule itself;
- a test proves it: options set to phantoms=1 + vanilla must produce a 6-car
  field and that one log line, with no phantom entity created anywhere.

Reason: vanilla means GT4 untouched. Phantoms are ours, and an official that
sees a phantom would no longer drive as shipped.

**Phantom count goes to 94.** The lab's PHANTOMS row is 0..94 (`MOON_MAX_PHANTOMS`
= `MOON_MAX_CARS` 100 - 6), so a full field is 100 cars. Everything downstream
must be sized for 100:
- the awareness table is `n*(n-1)/2` pairs = **4950** at full field, computed
  once per frame, no allocation per pair;
- phantom identities cycle the opponent colour/label pool so 94 phantoms are
  visually distinct;
- the awareness pass must not slow the frame: gate = 100-car run keeps the same
  frame count over 30 s as a 12-car run within 25%;
- the two logs never print more than 5 lines each regardless of field size.

**The seven phantom rows themselves:**
- P4 phantom cars get a rendered body (they are invisible on track today)
- P5 phantom identity: own colour and label per slot, cycling the opponent pool
- P6 phantoms spawn on the lab's FIRST launch, not only after Apply
- A3 phantom ↔ official ↔ player awareness through the same `ai_aware` table
- P1 officials never become phantoms; phantom physics untouched (1:1 already)
- P7 phantom engine audio banks stay one per slot
- P2 the field-wide difficulty still applies identically to officials and phantoms

## 5. UI
- TAB menu gains: `MODE` (5 values), `AGGRESSION` (0–3), `PHANTOMS` (0..94,
  locked at 0 under VANILLA), `CALC LOG` (on/off), `ACT LOG` (on/off), keeping
  TRACK / CAR / HERO / OPPONENTS. Rows step by 1 for phantoms (hold to repeat),
  by 1 for the rest.
- Menu stays compact (current 288×172 box, do not grow it beyond ~320×200).
- Apply restarts with the new set, as now.

## 6. Gates (all mandatory)
1. Build: `cmake --build build-linux --target MoonEngine` exit 0.
2. RUTHLESS run, 60 s: ACT log shows at least one each of `OVERTAKE`,
   `DEFEND`, `ABORT`, `see car … ahead`; CALC log shows changing numbers;
   report the counts.
3. Full field: a 100-car run (6 officials + 94 phantoms) starts, the awareness
   table reports 4950 pairs, frame count over 30 s is within 25% of a 12-car
   run, and the two logs stay at 5 lines each. State the pixels/fps you measured.
4. Contact measurement: report frames within 0.5 m of another car for the
   RUTHLESS run and for a VANILLA run of the same length. RUTHLESS may be
   slower but must not produce more contact frames than VANILLA.
5. Phantom proof: screenshot with more cars visible than the 6 official slots,
   plus a log naming each phantom slot's car id and colour.
6. Car-selection proof: after Apply, log every slot's car id — all identical.
7. Normal-race proof: frozen-frame pixel comparison against the current build
   (0 differing pixels) and zero lab/act/calc lines in a normal run.
8. Report file:line per section, and state explicitly what was NOT verified.

## Out of scope
- No changes to GT4's own AI for VANILLA (zero writes, as today).
- No physics changes, no rubber-band, no new renderer features beyond the two
  lab logs and the phantom body.
- No save-format changes.
