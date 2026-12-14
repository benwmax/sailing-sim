"""Summarize W01 SailingRecordLog movement events, independent of image judgments."""
import argparse
import collections
import csv
import json
import math
import re
from pathlib import Path

FIELDS = "frame bench gframe waterframe ringmask steady fine patchmove patchoverride".split()
PAIR = re.compile(r"\b(" + "|".join(FIELDS) + r") (\d+)\b")
CAM = re.compile(r"\bcam ([-.\d]+) ([-.\d]+) ([-.\d]+)")


def read_rows(lines):
    previous = None
    for line in lines:
        if "SailingRecordLog: frame " not in line:
            continue
        row = {key: int(value) for key, value in PAIR.findall(line)}
        camera = CAM.search(line)
        if not camera or set(row) != set(FIELDS):
            raise ValueError("Missing camera or W01 movement fields. Check the build revision.")
        position = tuple(map(float, camera.groups()))
        if row["frame"] != (0 if previous is None else previous["frame"] + 1):
            raise ValueError("Missing or duplicate capture index. Use one complete take.")
        row["camera_step_m"] = round(math.dist(position, last_position), 5) if previous else None
        row["water_tick_lag"] = row["gframe"] - row["waterframe"]
        if row["patchoverride"] and not (row["patchmove"] and row["fine"] and row["steady"]):
            raise ValueError(f"Unexpected patch override at frame {row['frame']}")
        yield row
        previous, last_position = row, position


def summarize(rows):
    return dict(frames=len(rows), ring_moves=sum(bool(r["ringmask"]) for r in rows),
                finest_moves=sum(r["ringmask"] & 1 for r in rows),
                cut_guard=sum(1-r["steady"] for r in rows),
                fine_active=sum(r["fine"] for r in rows),
                patch_moves=sum(r["patchmove"] for r in rows),
                patch_only=sum(r["patchmove"] and not r["ringmask"] for r in rows),
                overrides=sum(r["patchoverride"] for r in rows),
                tick_lag_histogram=collections.Counter(r["water_tick_lag"] for r in rows),
                max_camera_step_m=max(r["camera_step_m"] or 0 for r in rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--frames", type=int, default=720)
    parser.add_argument("--csv", type=Path, help="New file for joining observations to waterframe")
    args = parser.parse_args()
    with args.log.open(encoding="utf-8-sig", errors="replace") as stream:
        records = list(read_rows(stream))
    if not records or len(records) != args.frames:
        parser.error(f"Expected {args.frames} records, found {len(records)}")
    if args.csv:
        with args.csv.open("x", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=records[0].keys())
            writer.writeheader()
            writer.writerows(records)
    print(json.dumps(summarize(records), indent=2))
