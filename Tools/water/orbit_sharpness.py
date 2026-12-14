"""Screen the 16:9 J/22 W01 path for one-frame changes in foreground detail.

Requires Pillow and NumPy. Use original PNG frames, never compressed video.
This measures transient softening. It cannot detect all forms of stutter.
"""
import argparse
import csv
from pathlib import Path

import numpy as np
from PIL import Image

from motion_log import read_rows


def sharpness(file, near=False):
    with Image.open(file) as frame:
        w, h = frame.size
        if w * 9 != h * 16 or w < 960:
            raise ValueError("Use a 16:9 J22 take at least 960 pixels wide")
        if near:
            strips = 10
            half = strips * (w // 80)
            top, bottom = 360, 405
        else:
            strips = 15
            half = strips * (w // 32)
            top, bottom = 396, 516
        bounds = (w // 2 - half, round(top*h/540), w // 2 + half, round(bottom*h/540))
        pixels = np.asarray(frame.crop(bounds).convert("L"), dtype=float)
    dy = np.abs(np.diff(pixels, axis=0))
    return np.median(dy.reshape(len(dy), strips, -1).mean(axis=(0, 2)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("directory", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--near", action="store_true", help="Narrower region beneath the boat")
    args = parser.parse_args()
    with args.log.open(encoding="utf-8-sig", errors="replace") as stream:
        rows = list(read_rows(stream))
    if len(rows) != 720:
        parser.error("Expected the 720-frame W01 take")
    events = {row["waterframe"]: row for row in rows}
    if len(events) != len(rows):
        parser.error("Repeated water tick. Inspect log before attributing changes.")
    values = np.array([sharpness(args.directory / f"frame_{i:04d}.png", args.near) for i in range(len(rows))])
    loss = 1 - 2*values[1:-1]/np.maximum(values[:-2]+values[2:], 0.001)
    with args.output.open("x", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["index", "gframe", "sharpness", "loss", "ringmask", "patchmove", "patchoverride"])
        for i, value in enumerate(loss, 1):
            gframe = rows[i]["gframe"]
            event = events.get(gframe, {})
            writer.writerow([i, gframe, values[i], value, event.get("ringmask"),
                             event.get("patchmove"), event.get("patchoverride")])
    print(f"p99 {np.percentile(loss,99):.2%}, max {loss.max():.2%}, above 25% {(loss>.25).sum()}/718")
    print("Inspect frames", (np.argsort(-loss)[:8]+1).tolist())


if __name__ == "__main__":
    main()
