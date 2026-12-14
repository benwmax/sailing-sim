"""Summarize engine samples and align hitch marks to Instruments signposts."""
import csv
import json
import math
from pathlib import Path
import re
import statistics
import sys
import xml.etree.ElementTree as ET

out = Path(sys.argv[1])
fields = (
    "wall_s frame held mark elapsed_s engine_s sim_s render_s north_m east_m up_m "
    "pitch yaw drawn_s pose_fallback game_ms render_ms gpu_ms"
).split()
ints = {"frame", "held", "mark", "pose_fallback"}
rows = []
previous = None
for line in (out / "engine-frames.txt").read_text(encoding="utf-8-sig").splitlines():
    values = line.split(maxsplit=len(fields))
    if len(values) != len(fields) + 1:
        raise ValueError(f"Malformed sample after frame {previous and previous['frame']}")
    row = {key: (int(value) if key in ints else float(value)) for key, value in zip(fields, values)}
    row["wall_interval_ms"] = round(1000 * (row["wall_s"] - previous["wall_s"]), 3) if previous else None
    row["yaw_step_deg"] = round(abs((row["yaw"] - previous["yaw"] + 180) % 360 - 180), 3) if previous else None
    row["water_state"] = values[-1]
    rows.append(row)
    previous = row
if not rows:
    raise SystemExit("No driving samples were saved")

water_events = {}
for row in rows:
    match = re.search(r"waterframe (\d+) ringmask (\d+)", row["water_state"])
    if match:
        water_events[int(match[1])] = int(match[2])
for row in rows:
    row["ringmask_at_frame"] = water_events.get(row["frame"])

def summary(samples):
    intervals = sorted(row["wall_interval_ms"] for row in samples if row["wall_interval_ms"] is not None)
    if not intervals:
        return {}
    return {
        "samples": len(samples),
        "median_wall_ms": round(statistics.median(intervals), 2),
        "p99_wall_ms": round(intervals[math.ceil(.99 * len(intervals)) - 1], 2),
        "max_wall_ms": round(intervals[-1], 2),
        "yaw_travel_deg": round(sum(row["yaw_step_deg"] or 0 for row in samples), 2),
        "sim_advance_s": round(samples[-1]["sim_s"] - samples[0]["sim_s"], 6),
        "pose_fallback_frames": sum(row["pose_fallback"] for row in samples),
    }

segments = {}
for held, name in [(0, "live"), (1, "frozen")]:
    phase = [row for row in rows if row["held"] == held]
    if phase:
        segments[name] = summary([row for row in phase if row["wall_s"] - phase[0]["wall_s"] >= .25]) or {"partial": True}

marks = []
for row in rows:
    if row["mark"]:
        before = [sample for sample in rows if row["wall_s"] - 1 <= sample["wall_s"] <= row["wall_s"] and sample["held"] == row["held"]]
        marks.append({"frame": row["frame"], "wall_s": row["wall_s"], "held": row["held"], "previous_second": summary(before)})

schemas = []
toc = out / "presentation-toc.xml"
if toc.is_file():
    schemas = sorted({el.get("schema") for el in ET.parse(toc).iter("table") if el.get("schema")})
report = {
    "completed": "Chase comparison finished" in (out / "game.log").read_text(errors="replace"),
    "segments": segments,
    "marks": marks,
    "trace_schemas": schemas,
    "intervals_note": "Wall intervals are sampled at the game tick. Inspect the Display and Metal Application tracks around Chase Hitch signposts to measure presentation.",
}
with (out / "engine-frames.csv").open("w", newline="") as stream:
    writer = csv.DictWriter(stream, fieldnames=rows[0].keys(), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
rendered = json.dumps(report, indent=2) + "\n"
(out / "engine-summary.json").write_text(rendered)
print(rendered, end="")
