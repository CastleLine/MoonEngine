#!/usr/bin/env python3
"""Count MoonEngine craft JSONL events. stdlib only."""
import argparse, collections, json

def load(path):
    out = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line:
                out.append(json.loads(line))
    return out

def counts(events):
    by_ev = collections.Counter(e["event"] for e in events)
    by_why = collections.Counter((e["event"], e["why"]) for e in events)
    by_mode = collections.Counter((e["mode"], e["event"]) for e in events)
    by_car = collections.Counter((e["car"], e["event"]) for e in events)
    return by_ev, by_why, by_mode, by_car

def show(label, events):
    by_ev, by_why, by_mode, by_car = counts(events)
    print(f"== {label} ==")
    print("event:", dict(sorted(by_ev.items())))
    print("why:", {f"{k[0]}/{k[1]}": v for k, v in sorted(by_why.items())})
    print("mode:", {f"{k[0]}/{k[1]}": v for k, v in sorted(by_mode.items())})
    print("car:", {f"{k[0]}/{k[1]}": v for k, v in sorted(by_car.items())})

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("trace")
    ap.add_argument("--diff")
    a = ap.parse_args()
    ev = load(a.trace)
    show(a.trace, ev)
    if a.diff:
        other = load(a.diff)
        mine, _, _, _ = counts(ev)
        theirs, _, _, _ = counts(other)
        print("== diff (this - other) ==")
        for k in sorted(set(mine) | set(theirs)):
            print(k, mine[k] - theirs[k])

if __name__ == "__main__":
    main()
