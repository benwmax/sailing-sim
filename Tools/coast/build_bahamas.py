"""Bake the western Bahamas extension for MiamiBimini. See docs/world-streaming/bahamas.md."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import zipfile

import numpy as np
from PIL import Image, ImageDraw
import pyogrio
from pyproj import Proj
from scipy import ndimage
import shapely
import tifffile

ROOT = Path(__file__).resolve().parents[2]
FILES = {
    "surface.tif": ("https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/15s/15s_surface_elev_gtif/ETOPO_2022_v1_15s_N30W090_surface.tif",
                    "7dec8b97564d9cb940c864843f87b7ec364987a6bf9b0315cf575ad8f55c5925"),
    "coast.zip": ("https://github.com/GenericMappingTools/gshhg-gmt/releases/download/2.3.7/gshhg-shp-2.3.7.zip",
                  "8dbbe7e071e77e9e75f2d639239099ebca8d5c16d6a07df8169729d49f15cf41"),
}


def sources(raw):
    raw.mkdir(exist_ok=True, parents=True)
    for filename, (url, digest) in FILES.items():
        path = raw / filename
        if not path.exists():
            subprocess.run(["curl", "-fLsS", "--retry", "3", "-o", str(path), url], check=True)
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Unexpected {path}, check source version")
    with zipfile.ZipFile(raw / "coast.zip") as archive:
        for suffix in ("shp", "shx", "dbf", "prj"):
            archive.extract("GSHHS_shp/f/GSHHS_f_L1." + suffix, raw)
    shapes = pyogrio.raw.read(raw / "GSHHS_shp/f/GSHHS_f_L1.shp", bbox=(-79.6, 23, -75.2, 26.3))[2]
    land = shapely.make_valid(shapely.from_wkb(shapes))
    return land, tifffile.imread(raw / "surface.tif")


def bake(out, land, relief, name, lat, lon, cell, north, east):
    proj = f"+proj=tmerc +lat_0={lat} +lon_0={lon} +k=1 +x_0=0 +y_0=0 +datum=NAD83 +units=m +no_defs"
    project = Proj(proj)
    x, y = np.arange(-north, north+1, cell), np.arange(-east, east+1, cell)
    ny, nx = len(x), len(y)
    shore = Image.new("L", (nx, ny))
    draw = ImageDraw.Draw(shore)
    chart = {k: [] for k in ("areas", "contours", "coast", "soundings", "channels", "bridges", "docks", "hazards")}
    extent = shapely.box(-east, -north, east, north)
    # The existing Bimini charts take precedence on the western overlap.
    coast_clip = shapely.box(-79.18, 23.15, -75.5, 26.05)
    for feature in land:
        if name == "BahamaBank":
            for piece in shapely.get_parts(feature.intersection(coast_clip)):
                if piece.geom_type != "Polygon" or piece.is_empty:
                    continue
                smooth = piece.simplify(.00012)
                def xy(coords):
                    e, n = project(*np.asarray(coords).T)
                    return np.stack([n, e], axis=1).ravel().round(1).tolist()
                chart["coast"].append(xy(smooth.exterior.coords))
                for tri in shapely.get_parts(shapely.constrained_delaunay_triangles(smooth)):
                    chart["areas"].append([4] + xy(tri.exterior.coords[:3]))
        shape = shapely.transform(feature, project, interleaved=False)
        if not extent.intersects(shape):
            continue
        for p in shapely.get_parts(shape.intersection(extent)):
            if p.geom_type == "Polygon":
                for ring, value in [(p.exterior, 1)] + [(r, 0) for r in p.interiors]:
                    draw.polygon([((e+east)/cell, (n+north)/cell) for e,n in ring.coords], fill=value)

    # ETOPO pixel centres in the N30W090 tile. Sample in strips so the
    # projection scratch space stays bounded even on the regional grid.
    elev = np.empty((ny,nx), dtype=np.float32)
    for i in range(0, ny, 128):
        longitude, latitude = project(*np.meshgrid(y, x[i:i+128]), inverse=True)
        ij = [(30-latitude)*240-.5, (longitude+90)*240-.5]
        elev[i:i+128] = ndimage.map_coordinates(relief, ij, order=1, mode="nearest")
    dry = np.asarray(shore, dtype=bool)
    offshore = ndimage.distance_transform_edt(~dry) * cell
    inland = ndimage.distance_transform_edt(dry) * cell
    # A stylised beach and shallow shelf where 15 arc-second relief misses
    # an island or smears a bank across a channel. No surveyed dock depths.
    depth = np.clip(-elev, 3.6, 1580.)
    depth = np.minimum(depth, offshore*.026 + np.maximum(0., offshore-350.)*.36)
    top = np.minimum(np.maximum(2.6, elev), .65 + inland*.085)
    heights = np.rint(np.where(dry, top, -depth) / .05).astype("<i2")
    with (out / (name + ".height")).open("wb") as f:
        f.write(struct.pack("<4sIIIffff", b"SSHT", 1, nx, ny, cell, -north, -east, .05))
        f.write(heights.tobytes())
    meta = dict(projection=proj, sources={"chart": "GSHHG 2.3.7, NOAA ETOPO 2022, modelled shallows"})
    for field in ("launch_spots", "checkpoints", "docks", "bridges", "buildings", "navaids", "landmarks", "tide_stations"):
        meta[field] = []
    for suffix, data in [("", meta), (".chart", chart)]:
        (out / (name + suffix + ".json")).write_text(json.dumps(data, separators=(",", ":")))
    print(name, heights.shape, int(dry.sum()), "land nodes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--raw", type=Path, default=ROOT / "Data/Bahamas/raw")
    parser.add_argument("--out", type=Path, default=ROOT / "Content/TerrainData")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    inputs = sources(args.raw)
    bake(args.out, *inputs, "BahamaBank", 24.7, -77.45, 200, 166400, 198400)
    for region, lat, lon in [("Nassau",25.082,-77.3536), ("StanielCay",24.17,-76.4485), ("GeorgeTown",23.51,-75.7744)]:
        bake(args.out, *inputs, region, lat, lon, 10, 9600, 12800)
