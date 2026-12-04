#!/usr/bin/env python3
"""Lap/finish sanity gate for Moon Engine phantom opponents (Caine's check).

Two invariants, and no assumption about finishing order (slower cars finish
later, a fast phantom may finish first):

  1. NO RUNAWAY   a phantom's lap may never exceed the race's lap count.
  2. NO EARLY FLAG a phantom may be fin=1 only after covering the race distance.

The race lap count comes from `--laps N` when given; otherwise from the deepest
finished official. If neither exists the run is UNMEASURED (exit 2) rather than
a guessed pass — a green gate that cannot see the truth is worse than no gate.

Usage: lap_check.py <log> [--laps N]
Exit: 0 pass, 1 fail, 2 unmeasured/no data.
"""
import re
import sys

POS = re.compile(
    r"pos table: f=(\d+) id=(\d+) (official|phantom) name=(.*?) lap=(-?\d+) "
    r"dist=([\d.-]+) len=([\d.-]+) total=([\d.-]+) fin=(\d+) merged=(-?\d+)"
)


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        return 2
    log = args[0]
    laps_arg = None
    if "--laps" in args:
        laps_arg = int(args[args.index("--laps") + 1])

    samples, length = {}, 0.0
    for line in open(log, errors="replace"):
        m = POS.search(line)
        if not m:
            continue
        length = float(m[7]) or length
        samples.setdefault(int(m[1]), []).append(
            {
                "kind": m[3],
                "name": m[4],
                "lap": int(m[5]),
                "total": float(m[8]),
                "fin": int(m[9]),
            }
        )
    if not samples or length <= 0:
        print("FAIL: no pos-table samples or no course length")
        return 2

    race_laps = laps_arg
    if race_laps is None:
        finished_officials = [
            r["lap"] for rows in samples.values() for r in rows
            if r["kind"] == "official" and r["fin"] == 1
        ]
        if not finished_officials:
            print("UNMEASURED: no --laps and no official has finished, so the race length is unknown")
            return 2
        race_laps = max(finished_officials)

    fails, checked = [], 0
    for f in sorted(samples)[::10]:
        for r in samples[f]:
            if r["kind"] != "phantom":
                continue
            checked += 1
            if r["lap"] > race_laps:
                fails.append(f"RUNAWAY f={f}: {r['name']} lap={r['lap']} > race {race_laps}")
            if r["fin"] == 1 and r["total"] < race_laps * length - length * 0.5:
                fails.append(
                    f"EARLY f={f}: {r['name']} fin=1 at {r['total']:.0f} m, "
                    f"race is {race_laps} laps = {race_laps * length:.0f} m"
                )

    print(f"race_laps {race_laps}, course {length:.0f} m, phantom samples {checked}")
    if fails:
        uniq = list(dict.fromkeys(fails))
        print(f"RESULT: FAIL ({len(uniq)} distinct)")
        for x in uniq[:12]:
            print(" ", x)
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
