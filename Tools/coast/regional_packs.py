"""Native-projection SSTI packs and a sparse table of which packs meet each output tile."""
import json
import math
from pathlib import Path
import struct
import zlib

import numpy as np

SPAN = 6400


def pack(directory, m):
    cells = round(SPAN / m.cell)
    if cells * m.cell != SPAN:
        raise ValueError("Region sample spacing must divide the tile span")
    blocks = []
    for i in range(0, m.ny - 1, cells):
        for j in range(0, m.nx - 1, cells):
            q = m.h[i:i + cells + 1, j:j + cells + 1]
            # Padding is never sampled. The manifest carries the exact grid limits.
            q = np.pad(q, ((0, cells + 1 - len(q)), (0, cells + 1 - q.shape[1])), mode="edge")
            flags = 1 | (2 if q.min() < 0 else 0) | (4 if q.max() > 0 else 0)
            blocks.append((i // cells, j // cells, flags, q.min(), q.max(), zlib.compress(q.tobytes(), 9)))
    with (directory / (m.name + ".region.tiles")).open("wb") as out:
        out.write(struct.pack("<4sIIfddf12x", b"SSTI", 1, len(blocks), SPAN, m.x0, m.y0, m.cell))
        offset = 48 + 40 * len(blocks)
        for r, c, flags, lo, hi, data in blocks:
            out.write(struct.pack("<iiIffIhhQI", r, c, cells, m.cell, m.unit, flags, lo, hi, offset, len(data)))
            offset += len(data)
        for *_, data in blocks:
            out.write(data)
    return dict(name=m.name, projection=m.proj, north=m.x1, east=m.y1, bytes=offset)


def build(directory, name, members, frames, ox, oy):
    directory = Path(directory)
    # Coarse background first, then finer coasts. Derive coverage from each source independently.
    regions = sorted(members, key=lambda m: -m.cell)
    catalog, tiles = [], {}
    for index, m in enumerate(regions):
        catalog.append(pack(directory, m))
        # Sample the curved perimeter at <= 1 km intervals, with a metre of margin.
        t = np.linspace(0, 1, 1 + math.ceil(max(m.x1 - m.x0, m.y1 - m.y0) / 1000))
        x = m.x0 + t * (m.x1 - m.x0)
        y = m.y0 + t * (m.y1 - m.y0)
        xx, yy = frames.from_member(m, np.r_[x, x, x*0+m.x0, x*0+m.x1],
                                   np.r_[y*0+m.y0, y*0+m.y1, y, y])

        def extent(vals, origin):
            margin = 0 if frames.out_of[m.name] is None else 1
            return range(math.floor((min(vals) - origin - margin) / SPAN),
                         math.ceil((max(vals) - origin + margin) / SPAN))

        for r in extent(xx, ox):
            for c in extent(yy, oy):
                tiles.setdefault((r, c), []).append(index)
    entries = [[r, c, ids] for (r, c), ids in sorted(tiles.items())]
    with (directory / (name + ".regions.json")).open("w") as out:
        json.dump(dict(version=1, x=ox, y=oy, regions=catalog, tiles=entries), out, separators=(",", ":"))
    return len(entries)
