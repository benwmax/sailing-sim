"""Steady Florida Current in the composed map frame. See docs/world-streaming/miami-bimini.md."""
import math
import struct

import numpy as np


def channel_rows(depth, p):
    """Per row (north): the western and eastern wall columns of the deepest run of water deeper than the wall isobath,
    or None where the row has none."""
    walls = []
    for row in depth:
        deep = np.nan_to_num(row, nan=0.0) >= p["wall_depth_m"]
        if not deep.any():
            walls.append(None)
            continue
        # The longest run of deep cells is the channel (a hole on the bank is not).
        d = np.diff(np.concatenate([[0], deep.astype(np.int8), [0]]))
        starts, ends = np.nonzero(d == 1)[0], np.nonzero(d == -1)[0]
        k = int(np.argmax(ends - starts))
        walls.append((int(starts[k]), int(ends[k]) - 1))
    return walls


def analytic(depth, cell, p):
    """(north, east) surface velocity in m/s on the depth grid (rows north, columns east, depth positive down)."""
    ny, nx = depth.shape
    vn = np.zeros((ny, nx))
    ve = np.zeros((ny, nx))
    walls = channel_rows(depth, p)
    rows = [i for i, w in enumerate(walls) if w is not None]
    if not rows:
        return vn, ve
    # The channel's midline and width, filled across rows without a channel and smoothed over about 10 km, so the
    # direction follows the strait, not a single row's isobath.
    mid = np.full(ny, np.nan)
    width = np.full(ny, np.nan)
    for i in rows:
        w0, w1 = walls[i]
        mid[i] = 0.5 * (w0 + w1)
        width[i] = max(w1 - w0, 1)
    idx = np.arange(ny)
    good = ~np.isnan(mid)
    mid = np.interp(idx, idx[good], mid[good])
    width = np.interp(idx, idx[good], width[good])
    west = mid - 0.5 * width
    k = max(1, int(round(10000.0 / cell)))
    kernel = np.ones(2 * k + 1) / (2 * k + 1)
    pad = lambda a: np.concatenate([np.full(k, a[0]), a, np.full(k, a[-1])])
    mid_s = np.convolve(pad(mid), kernel, mode="valid")
    west = np.convolve(pad(west), kernel, mode="valid")
    width = np.convolve(pad(width), kernel, mode="valid")
    # Direction: north along the midline (east offset per row of north), the same across the row.
    slope = np.gradient(mid_s)            # columns east per row north
    ang = np.arctan(slope)                # radians east of north
    cols = np.arange(nx)
    for i in range(ny):
        xi = (cols - west[i]) / width[i]  # 0 at the western wall, 1 at the eastern
        c = p["core_frac"]
        s = np.where(xi < c, np.exp(-((xi - c) / p["west_frac"]) ** 2), np.exp(-((xi - c) / p["east_frac"]) ** 2))
        speed = p["edge_ms"] + (p["vmax_ms"] - p["edge_ms"]) * s
        speed = np.where((xi < -0.15) | (xi > 1.15), 0.0, speed)   # nothing past the channel's walls
        d = np.nan_to_num(depth[i], nan=0.0)
        taper = np.clip((d - p["shallow_m"]) / (p["wall_depth_m"] - p["shallow_m"]), 0.0, 1.0) ** 0.5
        speed = speed * taper
        vn[i] = speed * math.cos(ang[i])
        ve[i] = speed * math.sin(ang[i])
    return vn, ve


def build(path, members, frames, ox, oy, north_m, east_m, params):
    """SSOC v1 stores north/east pairs in mm/s, row-major from the southwest."""
    cell = 400
    x, y = np.meshgrid(ox + np.arange(0, north_m + cell, cell),
                       oy + np.arange(0, east_m + cell, cell), indexing="ij")
    depth = np.full_like(x, np.nan, dtype=float)
    for m in sorted(members, key=lambda m: m.cell):
        u, v = frames.to_member(m, x, y)
        mask = m.inside(u, v) & np.isnan(depth)
        depth[mask] = -m.sample(u[mask], v[mask])
    # The extra ring prevents a sudden step to zero at the grid boundary.
    depth = np.pad(depth, 1, constant_values=np.nan)
    velocity = np.stack(analytic(depth, cell, params), axis=-1)
    rows, cols = depth.shape
    with open(path, "wb") as out:
        out.write(struct.pack("<4sIIIddd", b"SSOC", 1, cols, rows, cell, ox - cell, oy - cell))
        out.write(np.rint(velocity * 1000).astype("<i2").tobytes())
