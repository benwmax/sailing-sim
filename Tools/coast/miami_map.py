"""Render Miami–Bimini menu maps from the same native depth grids as the game."""
from pathlib import Path
import json
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import maximum_filter

import compose_world as coast


def draw(output):
    cfg = json.loads(Path(__file__).with_name("worlds").joinpath("MiamiBimini.json").read_text())
    meta = json.loads((Path(coast.TERRAIN) / "MiamiBimini.json").read_text())
    grid = meta["grid"]
    x0, y0 = grid["origin_north_m"], grid["origin_east_m"]
    dx = (grid["rows_north"] - 1) * grid["cell_m"]
    dy = (grid["cols_east"] - 1) * grid["cell_m"]
    width = 2048
    height = round(width * dx / dy)
    y, x = np.meshgrid(np.linspace(y0, y0 + dy, width), np.linspace(x0 + dx, x0, height))
    z = np.full_like(x, np.nan)
    regions = [coast.load_member(n) for n in cfg["compose"]]
    frames = coast.Frames(meta["projection"], regions)
    for m in sorted(regions, key=lambda r: -r.cell):
        u, v = frames.to_member(m, x, y)
        mask = m.inside(u, v)
        z[mask] = m.sample(u[mask], v[mask])
    colors = np.array([[11, 41, 67], [17, 70, 100], [24, 113, 142], [43, 157, 172],
                       [86, 195, 188], [164, 221, 199], [238, 220, 175]])
    rgb = colors[np.digitize(z, [-750, -500, -200, -40, -10, 0])]
    rgb[maximum_filter(z >= 0, size=3) & (z < 0)] = [255, 248, 212]
    rgb[np.isnan(z)] = [35, 52, 66]
    output.mkdir(exist_ok=True, parents=True)
    base = Image.fromarray(rgb.astype("uint8"))
    base.save(output / "T_MiniMap_MiamiBimini.png")
    pen = ImageDraw.Draw(base, "RGBA")
    for axis in (0, 1):
        for i in range(0, width if axis else height, 144):
            pen.line((i, 0, i, height) if axis else (0, i, width, i), fill=(210, 240, 255, 35), width=2)
    def pixel(xy):
        return (round((xy[1]-y0)*width/dy), round((1-(xy[0]-x0)/dx)*height))
    waypoints = [pixel(mark["xy"]) for mark in meta["passage"]]
    pen.line(waypoints, fill="#ffcc64", width=6)
    for px, py in waypoints:
        pen.ellipse((px-13,py-13,px+13,py+13), fill="#102e48", outline="#ffdc82", width=5)
    for label, index, offset, size in [("MIAMI", 3, 60, 54), ("BIMINI", 6, 65, 54),
                                       ("NASSAU", 10, -70, 62), ("STANIEL CAY", 11, -68, 54),
                                       ("GEORGE TOWN", 12, 75, 54)]:
        px, py = pixel(meta["launch_spots"][index]["xy"])
        pen.ellipse((px-13,py-13,px+13,py+13), fill="#ffce68", outline="#11354a", width=5)
        px = min(width-215, max(135, px))
        py += offset
        try:
            font = ImageFont.truetype("DejaVuSans.ttf", size)
        except OSError:
            font = ImageFont.load_default(size)
        pen.text((px, py), label, anchor="mm", font=font, fill="#fffbef", stroke_width=4, stroke_fill="#123349")
    base.resize((1216, 704), Image.Resampling.LANCZOS).save(output / "T_Map_MiamiBimini.png")
    base.resize((1320, 600), Image.Resampling.LANCZOS).save(output / "T_Card_MiamiBimini.png")


if __name__ == "__main__":
    draw(Path(sys.argv[1]))
