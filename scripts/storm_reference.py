#!/usr/bin/env python3
"""docs/storm-reference/: the storm reference set's summary and contact sheet (scripts/storm-reference.sh, the PC's
scripts/windows/storm-reference-win.ps1).

  storm_reference.py summary <dir> [--machine mac|pc] [--warmup 3]
      Reads <dir>/frames/<view>-<tier>.bench.json and .frames.csv and writes <dir>/summary.csv and summary.md: average
      fps, median, p99 and worst frame, hitches over 33 ms, the GPU slices, and the gate floor (Medium 60, High 45; Ultra
      is a record, not a gate). The frame times are recomputed from every frame after the warm-up.
  storm_reference.py sheet <dir>
      Every still in <dir>/stills on one page (<dir>/sheet.jpg): a row per view, a column per tier. Needs Pillow.
  storm_reference.py compare <before dir> <after dir>
      One line per view and tier: fps and frame time before and after (the budget ledger's "spent", docs/storm-budget/).
  storm_reference.py --self-test
"""
import csv
import glob
import json
import os
import re
import sys

FLOORS = {"medium": 60.0, "high": 45.0}
TIER_ORDER = ("low", "medium", "high", "ultra")
SLICES = ("total_ms", "base_ms", "lumen_ms", "water_ms", "clouds_fog_ms", "niagara_ms", "post_ms", "other_ms")
VIEWS_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "storm-reference-views.txt")


def view_order():
    try:
        with open(VIEWS_FILE) as f:
            return [l.split("|", 1)[0].strip() for l in f if l.strip() and not l.startswith("#")]
    except OSError:
        return []


def split_shot(stem):
    """'under-deck-high' -> ('under-deck', 'high')."""
    m = re.match(r"(.+)-(low|medium|high|ultra)$", stem)
    return (m.group(1), m.group(2)) if m else (stem, "")


def percentile(values, q):
    if not values:
        return float("nan")
    s = sorted(values)
    k = (len(s) - 1) * q
    lo, hi = int(k), min(int(k) + 1, len(s) - 1)
    return s[lo] + (s[hi] - s[lo]) * (k - lo)


def frame_stats(frames_csv, warmup):
    """Frame times (ms) after the warm-up: mean fps, median, p99, worst, hitches over 33 ms."""
    ms = []
    with open(frames_csv, newline="") as f:
        for row in csv.DictReader(f):
            try:
                if float(row["t_s"]) >= warmup:
                    ms.append(float(row["frame_ms"]))
            except (KeyError, ValueError):
                continue
    if not ms:
        return {}
    mean = sum(ms) / len(ms)
    return {"frames": len(ms), "fps": 1000.0 / mean if mean > 0 else 0.0, "p50_ms": percentile(ms, 0.5),
            "p99_ms": percentile(ms, 0.99), "worst_ms": max(ms), "hitches_33ms": sum(1 for v in ms if v > 33.4)}


def rows_for(folder, warmup):
    order = {v: i for i, v in enumerate(view_order())}
    rows = []
    for path in glob.glob(os.path.join(folder, "frames", "*.bench.json")):
        stem = os.path.basename(path)[: -len(".bench.json")]
        view, tier = split_shot(stem)
        try:
            b = json.load(open(path))
        except (OSError, ValueError):
            continue
        r = {"view": view, "tier": tier, "bench_fps": b.get("avg_fps", ""), "bench_p99_ms": b.get("p99_ms", "")}
        fc = os.path.join(folder, "frames", stem + ".frames.csv")
        st = frame_stats(fc, warmup) if os.path.exists(fc) else {}
        r.update({k: st.get(k, "") for k in ("frames", "fps", "p50_ms", "p99_ms", "worst_ms", "hitches_33ms")})
        g = b.get("gpu", {}) or {}
        r.update({"gpu_" + k: g.get(k, "") for k in SLICES})
        fps = r["bench_fps"] if r["bench_fps"] != "" else r["fps"]
        floor = FLOORS.get(tier)
        r["floor"] = floor if floor else ""
        r["result"] = "" if floor is None or fps == "" else ("pass" if float(fps) >= floor else "UNDER")
        r["spare_ms"] = round(1000.0 / floor - 1000.0 / float(fps), 2) if floor and fps not in ("", 0, 0.0) else ""
        rows.append(r)
    rows.sort(key=lambda r: (TIER_ORDER.index(r["tier"]) if r["tier"] in TIER_ORDER else 9, order.get(r["view"], 99), r["view"]))
    return rows


def fmt(v, nd=1):
    return f"{v:.{nd}f}" if isinstance(v, float) else str(v)


def summary(folder, machine, warmup):
    rows = rows_for(folder, warmup)
    if not rows:
        print(f"No bench results in {folder}/frames", file=sys.stderr)
        return 1
    cols = list(rows[0].keys())
    with open(os.path.join(folder, "summary.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["machine"] + cols)
        w.writeheader()
        for r in rows:
            w.writerow({"machine": machine, **r})
    lines = [f"# Storm reference set: {os.path.basename(os.path.abspath(folder))} ({machine})", "",
             "Frame rate from the bench; median, p99 and worst frame from every frame after the warm-up. Floors: Medium 60,",
             "High 45 (the Mac's gate); Ultra is a record. Spare: milliseconds under the floor's frame time (the storm budget).", "",
             "| View | Tier | fps | Median ms | p99 ms | Worst ms | Hitches >33 ms | GPU ms | Clouds+fog ms | Water ms | Floor | Spare ms |",
             "|---|---|---|---|---|---|---|---|---|---|---|---|"]
    for r in rows:
        fps = r["bench_fps"] if r["bench_fps"] != "" else r["fps"]
        lines.append(f"| {r['view']} | {r['tier'].title()} | {fmt(fps)} | {fmt(r['p50_ms'])} | {fmt(r['p99_ms'])} | {fmt(r['worst_ms'])} | "
                     f"{r['hitches_33ms']} | {fmt(r['gpu_total_ms'])} | {fmt(r['gpu_clouds_fog_ms'])} | {fmt(r['gpu_water_ms'])} | "
                     f"{(fmt(r['floor'], 0) + ' ' + r['result']) if r['floor'] else 'record'} | {fmt(r['spare_ms'], 2)} |")
    with open(os.path.join(folder, "summary.md"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    return 0


def sheet(folder, width=480):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        print("Pillow is missing", file=sys.stderr)
        return 1
    stills = sorted(glob.glob(os.path.join(folder, "stills", "*.png")))
    if not stills:
        print(f"No stills in {folder}/stills", file=sys.stderr)
        return 1
    grid = {}
    for p in stills:
        view, tier = split_shot(os.path.basename(p)[:-4])
        grid.setdefault(view, {})[tier] = p
    order = view_order()
    views = sorted(grid, key=lambda v: (order.index(v.replace("-flash", "")) if v.replace("-flash", "") in order else 99, v))
    tiers = [t for t in TIER_ORDER if any(t in grid[v] for v in views)]
    first = Image.open(stills[0])
    h = int(width * first.height / first.width)
    label = 22
    page = Image.new("RGB", (width * len(tiers), (h + label) * len(views)), (20, 20, 24))
    draw = ImageDraw.Draw(page)
    for i, v in enumerate(views):
        for j, t in enumerate(tiers):
            x, y = j * width, i * (h + label)
            draw.text((x + 6, y + 4), f"{v}  {t.title()}", fill=(230, 230, 230))
            if t in grid[v]:
                page.paste(Image.open(grid[v][t]).convert("RGB").resize((width, h)), (x, y + label))
    out = os.path.join(folder, "sheet.jpg")
    page.save(out, quality=88)
    print(f"Contact sheet: {out}")
    return 0


def compare(before, after, warmup=3.0):
    b = {(r["view"], r["tier"]): r for r in rows_for(before, warmup)}
    a = {(r["view"], r["tier"]): r for r in rows_for(after, warmup)}
    print("view,tier,fps_before,fps_after,ms_before,ms_after,delta_ms")
    for k in sorted(set(a) & set(b), key=lambda k: (TIER_ORDER.index(k[1]) if k[1] in TIER_ORDER else 9, k[0])):
        fb = float(b[k]["bench_fps"] or b[k]["fps"] or 0)
        fa = float(a[k]["bench_fps"] or a[k]["fps"] or 0)
        if fb <= 0 or fa <= 0:
            continue
        print(f"{k[0]},{k[1]},{fb:.1f},{fa:.1f},{1000 / fb:.2f},{1000 / fa:.2f},{1000 / fa - 1000 / fb:+.2f}")
    return 0


def self_test():
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, "frames"))
        # A High view at 48 fps with one 50 ms hitch after the warm-up and a slow first second (warm-up, ignored).
        with open(os.path.join(d, "frames", "under-deck-high.frames.csv"), "w") as f:
            f.write("t_s,frame_ms,game_ms,render_ms,rhi_ms,gpu_ms\n")
            t = 0.0
            for i in range(800):
                ms = 100.0 if t < 1.0 else (50.0 if i == 400 else 1000.0 / 48.0)
                f.write(f"{t:.4f},{ms:.3f},1,1,1,1\n")
                t += ms / 1000.0
        json.dump({"avg_fps": 48.0, "p99_ms": 22.0, "gpu": {"total_ms": 20.0, "clouds_fog_ms": 3.5, "water_ms": 2.0}},
                  open(os.path.join(d, "frames", "under-deck-high.bench.json"), "w"))
        json.dump({"avg_fps": 58.0, "p99_ms": 19.0}, open(os.path.join(d, "frames", "rain-core-medium.bench.json"), "w"))
        json.dump({"avg_fps": 71.0, "p99_ms": 16.0}, open(os.path.join(d, "frames", "gulf-gale-air-ultra.bench.json"), "w"))
        rows = {(r["view"], r["tier"]): r for r in rows_for(d, 3.0)}
        ok = True
        hd = rows[("under-deck", "high")]
        ok &= hd["result"] == "pass" and abs(hd["spare_ms"] - (1000 / 45 - 1000 / 48)) < 0.01
        ok &= hd["hitches_33ms"] == 1 and hd["worst_ms"] == 50.0
        ok &= abs(hd["p50_ms"] - 1000 / 48) < 0.01            # the warm-up's 100 ms frames are left out
        ok &= rows[("rain-core", "medium")]["result"] == "UNDER"
        ok &= rows[("gulf-gale-air", "ultra")]["result"] == "" and rows[("gulf-gale-air", "ultra")]["floor"] == ""
        ok &= split_shot("night-strike-flash-high") == ("night-strike-flash", "high")
        ok &= summary(d, "test", 3.0) == 0 and os.path.exists(os.path.join(d, "summary.md"))
        print("self-test", "passed" if ok else "FAILED")
        return 0 if ok else 1


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if argv[0] == "--self-test":
        return self_test()
    cmd, rest = argv[0], argv[1:]
    machine = rest[rest.index("--machine") + 1] if "--machine" in rest else "mac"
    warmup = float(rest[rest.index("--warmup") + 1]) if "--warmup" in rest else 3.0
    if cmd == "summary":
        return summary(rest[0], machine, warmup)
    if cmd == "sheet":
        return sheet(rest[0])
    if cmd == "compare":
        return compare(rest[0], rest[1], warmup)
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
