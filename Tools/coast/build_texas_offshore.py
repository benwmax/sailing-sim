"""Bake TexasCoast.offshore.tiles from NOAA ETOPO 2022 (simulation only).

Supply the 15 arc-second N30W105 surface GeoTIFF as the sole argument.
The coastal bake owns its original cells. Only add complete open-water tiles.
"""
import hashlib
import json
from pathlib import Path
import struct
import sys
import zlib

import numpy as np
from pyproj import Transformer
from scipy.ndimage import map_coordinates, maximum_filter
import tifffile

ROOT = Path(__file__).resolve().parents[2] / "Content/TerrainData"
SOURCE = "0f56a422be03cfb55b3629c72f373a6d2da858f1e3a4954afe7d17cfa298fff7"
HEADER = struct.Struct("<4sIIfddf12x")
ENTRY = struct.Struct("<iiIffIhhQI")
CELLS = 16  # 400 m spacing, close to the ETOPO pixel size
UNIT = 0.2  # signed int16 spans depths to 6553 m
ZLIB_WATER = 1 | 2


def bake(source):
    if hashlib.sha256(source.read_bytes()).hexdigest() != SOURCE:
        raise ValueError("Expected ETOPO_2022_v1_15s_N30W105_surface.tif")
    heights = tifffile.imread(source)
    if heights.shape != (3600, 3600):
        raise ValueError("Unexpected NOAA grid dimensions")
    # A 5x5 maximum checks the intervening pixels plus a buffer around each node.
    # Missing values must exclude the tile even if the source encodes them as deep water.
    valid = np.isfinite(heights) & (heights >= -6500)
    shallow = maximum_filter(np.where(valid, heights, np.inf), size=5, mode="constant", cval=np.inf)
    meta = json.loads((ROOT / "TexasCoast.json").read_text())
    to_geo = Transformer.from_crs(meta["projection"], "EPSG:4326", always_xy=True)
    with (ROOT / "TexasCoast.tiles").open("rb") as coast:
        magic, version, count, span, x0, y0, fine = HEADER.unpack(coast.read(HEADER.size))
        if (magic, version, span) != (b"SSTI", 1, 6400):
            raise ValueError("Incompatible Texas coast index")
        catalog = [ENTRY.unpack(coast.read(ENTRY.size)) for _ in range(count)]
        occupied = {(e[0], e[1]) for e in catalog}
        # Match the coastal depth at every shared 400 m node. Index by global node
        # so both offshore tiles meeting the same corner get exactly the same depth.
        border = {}
        for r, c, n, _, unit, flags, _, _, offset, length in catalog:
            if all((r + dr, c + dc) in occupied for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                continue
            coast.seek(offset)
            raw = coast.read(length)
            grid = np.frombuffer(zlib.decompress(raw) if flags & 1 else raw, "<i2").reshape(n + 1, n + 1)
            if n % CELLS:
                raise ValueError("Coastal nodes must align with offshore nodes")
            stride = n // CELLS
            for i in range(CELLS + 1):
                for j in (range(CELLS + 1) if i in (0, CELLS) else (0, CELLS)):
                    border[r * CELLS + i, c * CELLS + j] = grid[i * stride, j * stride] * unit

    # A broad region south of Texas, including room to divert east and west.
    step = span / CELLS
    rows, cols = range(-80, 16), range(-20, 44)
    east = y0 + np.arange(cols.start * CELLS, cols.stop * CELLS + 1) * step
    edge = {}
    for (r, c), value in border.items():
        if cols.start * CELLS <= c <= cols.stop * CELLS:
            edge.setdefault(r, []).append((c - cols.start * CELLS, value))
    entries = []
    for row in rows:
        north = x0 + (row * CELLS + np.arange(CELLS + 1)) * step
        lon, lat = to_geo.transform(*np.meshgrid(east, north))
        # GeoTIFF is pixel-is-area, upper left corner 105 W, 30 N.
        coords = [(30 - lat) * 240 - 0.5, (lon + 105) * 240 - 0.5]
        mask = map_coordinates(shallow, coords, order=0, cval=np.inf)
        z = map_coordinates(heights, coords, order=1, cval=np.nan)
        for i in range(CELLS + 1):
            for j, depth in edge.get(row * CELLS + i, ()):
                z[i, j] = depth
        for i, col in enumerate(cols):
            section = slice(i * CELLS, (i + 1) * CELLS + 1)
            if (row, col) in occupied or mask[:, section].max() >= -10 or z[:, section].max() >= -10:
                continue
            q = np.rint(z[:, section] / UNIT).astype("<i2")
            entries.append((row, col, q.min(), q.max(), zlib.compress(q.tobytes())))

    path = ROOT / "TexasCoast.offshore.tiles"
    offset = HEADER.size + ENTRY.size * len(entries)
    with path.open("wb") as out:
        out.write(HEADER.pack(magic, version, len(entries), span, x0, y0, fine))
        for r, c, low, high, data in entries:
            out.write(ENTRY.pack(r, c, CELLS, step, UNIT, ZLIB_WATER, low, high, offset, len(data)))
            offset += len(data)
        for *_, data in entries:
            out.write(data)
    print(f"{len(entries)} offshore tiles, {offset:,} bytes")


if __name__ == "__main__":
    bake(Path(sys.argv[1]))
