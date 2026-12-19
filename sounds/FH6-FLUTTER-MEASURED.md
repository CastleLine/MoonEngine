# The sututut, measured — FH6 RevoluSound flutter banks (2026-12-19)

Boss confirmed: the extracted **FH6 RevoluSound JDM_flutter / LilFlutter** samples are "the sututut".
Source: his own download of the pack's optional "Lower Turbostututu" file (203 MB zip) → FMOD
banks in `Content/mediapc/Audio/FMODBanks/BOV_RST_JDM_{Flutter,LilFlutter}_{Small,Medium,Large}.assets.bank`
→ `FModBankParser.Demo --export-audio` (Cortex, dotnet 8) → 44 WAVs, no engine, pure flutter layer.
**Study only — the pack's terms forbid reuse; our synth must be our own.**

## Per-bank medians (44 files, 44 WAV, 48 kHz)

| bank | dur of active | envelope-FFT rate | pulse-peak rate | CV of intervals | lo 100–600 | mid 600–2k | hi 2–6k | centroid |
|---|---|---|---|---|---|---|---|---|
| JDM_Flutter_Large  | 2.46 s | 11.7 Hz (10.9→13.6) | 29.9 Hz | 0.43 | 71 % | 12 % | 12 % | 1299 Hz |
| JDM_Flutter_Medium | 2.19 s | 13.7 Hz | 31.2 Hz | 0.38 | 60 % | 15 % | 20 % | 1479 Hz |
| JDM_Flutter_Small  | 1.90 s | 13.9 Hz | 31.2 Hz | 0.35 | 64 % | 16 % | 17 % | 1249 Hz |
| JDM_LilFlutter_Large  | 1.84 s | 12.9 Hz (10.8→13.6) | 32.8 Hz | 0.44 | 10 % | 28 % | 37 % | 3760 Hz |
| JDM_LilFlutter_Medium | 1.58 s | 12.7 Hz | 35.7 Hz | 0.44 | 12 % | 28 % | 40 % | 3499 Hz |
| JDM_LilFlutter_Small  | 0.78 s | 13.8 Hz | 32.3 Hz | 0.37 | 17 % | 26 % | 45 % | 2799 Hz |

Sample lengths in the files are 4.0 / 2.75 / 2.07 s (Large/Medium/Small); a lead-in precedes the
active section and a tail follows.

## What the sound actually is (the numbers to synthesize)

1. **Two rates at once.** Individual pulses sit ~30 Hz apart (median 29.9–35.7 Hz), but the
   pulse spacing is irregular — CV 0.35–0.44 (i.e. ±12–13 ms sd on a ~33 ms period) — so the
   envelope-FFT *bunching* rate is only **11–14 Hz**. Both numbers are real: ~30 Hz grain,
   ~12–14 Hz grouping. (Earlier measurements of the YouTube reference: 22/27/32 Hz spots and
   50 Hz patch; WattGrowl 9–13/s falling. Same family.)
2. **It speeds up.** Bunching rate rises from ~10.9 to ~13.6 Hz across the sample (both
   Large banks). Medium/Small are flat (~13.7–14).
3. **Narrow pulses, real gaps.** duty>50 % of local peak only ~10 % of the active time
   (Medium 0.07, Large 0.11), duty>30 % ~0.2; envelope minimum ~0.01–0.03 of peak between
   pulses — the air really stops, no exponential tail.
4. **Tonal centre is LOW for JDM Flutter**: 100–600 Hz holds 60–71 % of energy; centroid
   1.2–1.5 kHz; 2–6 kHz only 12–20 %. **LilFlutter is the opposite polarity**: 2–6 kHz 37–45 %,
   centroid 2.8–3.8 kHz, low band 10–17 %. Two distinct "vowel" targets.
5. **Duration**: Small <1 s to Large ~2.5 s active. Size tier = length + body, not just gain.

## Recipe implications (next)

- Synth needs **irregular pulse timing** (jitter CV ≈ 0.4 around ~30 Hz) *plus* a slow 11→14 Hz
  grouping/pitch rule — a uniform LFO gate at 12 Hz (all earlier attempts) cannot match this.
- Pulse envelope: fast attack, ~10–15 ms above half, near-zero between pulses (duty50 ≈ 0.1).
- Two formant profiles: JDM Flutter = vowel in 100–600 Hz + 1.2–1.5 kHz centroid + 12–20 % air;
  LilFlutter = 28 % mid / 40 % high, centroid ~3.5 kHz.
- Rate accelerated from ~11 to ~14 Hz over the active tail.

Raw features for all 44 files: `/mnt/ssd/tmp/upl/fh6/features.json`
Listening page: `http://10.100.102.11:8891/apps/turbo_candidates/fh6_flutter_extracted/index.html`
