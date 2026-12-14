#!/usr/bin/env python3
"""W01-02 frame review of the recovered Mac manual chase (docs-only helper, standard library).

python3 docs/water-improvements/assessments/2026-12-14-manual-chase-frames.py \
    docs/water-improvements/benchmarks/mac-manual-chase-recovered.csv

Prints, for the sailing pass: how the clocks the water draws at (render, short-wave pair, wake blend) step against the
frame interval; frames where the drawn instant leaves the short-wave pair; the window before each player mark; how
often a ring move falls in a mark's reaction window by chance; and the catch-up after each long frame.
"""
import bisect, csv, statistics, sys

MARKS = [12732, 12743, 12923, 13201]  # marker frames (screenshot on the same frame)

def load(path):
    rows = []
    for r in csv.DictReader(open(path)):
        rows.append({k: (float(v) if v not in ("", None) else None) for k, v in r.items()})
    return rows

def derive(rows):
    out = []
    for a, b in zip(rows, rows[1:]):
        d = dict(b)
        d["dt"] = (b["t"] - a["t"]) * 1000
        d["dsim"] = (b["sim"] - a["sim"]) * 1000
        d["drender"] = (b["render"] - a["render"]) * 1000
        d["dwake"] = (b["wake"] - a["wake"]) * 1000
        span = b["detail_next"] - b["detail_prev"]
        d["alpha"] = (b["render"] - b["detail_prev"]) / span if span else None
        d["yawrate"] = b["yaw_step"] / d["dt"] * 1000 if d["dt"] > 0 else 0
        out.append(d)
    return out

def pct(v, q):
    v = sorted(v); return v[min(len(v) - 1, int(q * len(v)))]

def main(path):
    rows = load(path)
    sail = derive([r for r in rows if r["held"] == 0])
    by = {int(d["frame"]): d for d in sail}
    t0 = sail[0]["t"]
    long_frames = [int(d["frame"]) for d in sail if d["dt"] > 33.3]
    print("sailing frames", len(sail), "| frames over 33.3 ms:", long_frames)
    quiet = [d for d in sail if all(not (0 <= d["frame"] - f < 25) for f in long_frames)]
    for k in ("dt", "dsim", "drender", "dwake"):
        v = [d[k] for d in quiet]
        print(f"  {k:8s} med {statistics.median(v):6.2f}  p1 {pct(v,.01):6.2f}  p99 {pct(v,.99):6.2f}  max {max(v):6.2f}")
    print("  |render step - frame| max ms", round(max(abs(d["drender"] - d["dt"]) for d in quiet), 3),
          "| |wake step - frame| p99 ms", round(pct([abs(d["dwake"] - d["dt"]) for d in quiet], .99), 2))
    off = [(int(d["frame"]), round(d["alpha"], 2)) for d in quiet if d["alpha"] is not None and not -0.05 <= d["alpha"] <= 1.05]
    print("  short-wave blend outside its pair by >5% (outside long-frame recovery):", off or "none")

    coarse = [d["t"] for d in sail if d["rings"] and int(d["rings"]) >= 2]
    finest = [d["t"] for d in sail if d["rings"] and int(d["rings"]) & 1]
    def in_window(ts, t):
        i = bisect.bisect_left(ts, t - 0.6); return i < len(ts) and ts[i] <= t - 0.15
    cands = [d["t"] for d in sail if d["t"] - t0 > 1 and all(not (0 <= d["t"] - by[f]["t"] < 0.8) for f in long_frames)]
    for name, ts in (("coarse ring (mask>=2)", coarse), ("finest ring", finest)):
        base = sum(in_window(ts, t) for t in cands) / len(cands)
        print(f"  chance of a {name} move 0.15-0.6 s before a random frame: {base:.2f}")

    for m in MARKS:
        w = [d for d in sail if 0 <= by[m]["t"] - d["t"] < 1.0]
        print(f"mark {m} at {by[m]['t'] - t0 + 0.0167:.2f} s: prior 1 s frame {min(d['dt'] for d in w):.1f}-{max(d['dt'] for d in w):.1f} ms "
              f"(median {statistics.median(d['dt'] for d in w):.1f}), max yaw rate {max(d['yawrate'] for d in w):.1f} deg/s, "
              f"pitch {w[-1]['pitch']:.1f}, blend outside pair {sum(1 for d in w if d['alpha'] is not None and not -0.05 <= d['alpha'] <= 1.05)}")

    for f in long_frames:
        i = next(k for k, d in enumerate(sail) if int(d["frame"]) == f)
        seg = sail[i:i + 12]
        held = [int(d["frame"]) for d in seg if d["alpha"] is not None and d["alpha"] > 1.05]
        wake = [(int(d["frame"]), round(d["dwake"], 1)) for d in seg if abs(d["dwake"] - d["dt"]) > 4]
        print(f"after long frame {f} ({seg[0]['dt']:.0f} ms, render +{seg[0]['drender']:.0f} ms): short waves past their pair on "
              f"{len(held)} frames {held[:1]}..{held[-1:]}, wake steps off the frame: {wake}")

if __name__ == "__main__":
    main(sys.argv[1])
