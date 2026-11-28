"""The Lagoon 42 rebuild's doc images (docs/lagoon42-1, the C22's docs_c22.py): render_set.py's PNGs to the docs' JPEGs and a contact sheet.

    python3 -I docs_lagoon42.py <hull renders dir> <rig renders dir> <docs dir>
    python3 -I docs_lagoon42.py --slice <before dir> <after dir> <views dir> <docs dir>

<hull renders dir> is render_set.py's output without --with-other (the boat without her rig), <rig renders dir> with it
(only its shade_profile is used, as rig_profile.jpg). Writes <docs dir>/<view>.jpg at 1200 px for the nine views below
and sheet.jpg, a 3 x 3 contact sheet with labels: plain-git JPEGs well under docs/.gitattributes' 300 KB. Needs Pillow.

With --slice (slice 1 on): <before dir> and <after dir> are render_set.py's output for today's hull and the slice's
build (the same fixed views, so they line up), <views dir> is render_lagoon42.py's. Writes the nine-view sheet.jpg
from <after dir>, before_after.jpg (four of the fixed views, today's on the left) and views.jpg (the coloured views
that <views dir> holds; from slice 3 the drone photo's camera cropped to the boat, from slice 4 the cockpit's views
first, from slice 5 the appendages', from slice 6 the rig's close views, from slice 7 the sails', from slice 8 the hardware's, from slice 9 the saloon's and the hulls' inside), from slice 6 rig.jpg
(the rig's whole views, rig_profile and rig_quarter, side by side at their own height) and from slice 7 sails.jpg (the
sail states' whole views, SAILS).

    python3 -I docs_lagoon42.py --walk <walk summary json> <docs jpg>

(slice 9) draws walk_lagoon42.py's map, from its --summary json and the .npz beside it: each deck's plan (bow to the
right, starboard down), grey where there is floor, coloured where a body can stand, the ways in red, the lamps in yellow
and the helm's spot in black. Needs numpy too.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

VIEWS = ["shade_profile", "shade_34", "shade_bow34", "shade_stern34", "shade_plan", "shade_cockpit", "shade_bow",
         "shade_stern", "zebra_34"]


def font(px):
    for f in ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "C:/Windows/Fonts/arial.ttf", "/System/Library/Fonts/Helvetica.ttc"):
        if os.path.exists(f):
            return ImageFont.truetype(f, px)
    return ImageFont.load_default()


def jpg(src, dst):
    im = Image.open(src).convert("RGB")
    im.thumbnail((1200, 1200))
    im.save(dst, quality=82)


def main(hull_dir, rig_dir, out):
    os.makedirs(out, exist_ok=True)
    for v in VIEWS:
        jpg(os.path.join(hull_dir, v + ".png"), os.path.join(out, v + ".jpg"))
    jpg(os.path.join(rig_dir, "shade_profile.png"), os.path.join(out, "rig_profile.jpg"))
    w, h, lab = 600, 300, 30
    sheet = Image.new("RGB", (3 * w, 3 * (h + lab)), "white")
    dr = ImageDraw.Draw(sheet)
    f = font(20)
    for i, v in enumerate(VIEWS):
        im = Image.open(os.path.join(hull_dir, v + ".png")).convert("RGB").resize((w, h))
        x, y = (i % 3) * w, (i // 3) * (h + lab)
        sheet.paste(im, (x, y))
        dr.text((x + 8, y + h + 4), v.replace("_", " "), fill="black", font=f)
    sheet.save(os.path.join(out, "sheet.jpg"), quality=80)


CROPS = {"drone": (0.15, 0.55, 0.70, 0.98)}   # the photo's frame is mostly sea: the boat's part of it (fractions)
TALL = ["rig_profile", "rig_quarter"]          # the rig's whole views, taller than the others: rig.jpg (slice 6 on)
SAILS = ["sails_beat", "sails_lee", "sails_profile", "sails_reach", "sails_run", "sails_reefed"]   # sails.jpg (slice 7)


def labelled_grid(cells, cols, w, h, out, quality=80):
    """cells: [(png path, label)] pasted left to right, top to bottom, each w x h with its label under it (a view
    named in CROPS cropped first; one whose shape is not the cell's is fitted inside it, centred on white)."""
    lab = 30
    rows = (len(cells) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * w, rows * (h + lab)), "white")
    dr = ImageDraw.Draw(sheet)
    f = font(20)
    for i, (src, text) in enumerate(cells):
        im = Image.open(src).convert("RGB")
        crop = CROPS.get(os.path.splitext(os.path.basename(src))[0])
        if crop:
            im = im.crop((round(crop[0] * im.width), round(crop[1] * im.height), round(crop[2] * im.width),
                          round(crop[3] * im.height)))
        x, y = (i % cols) * w, (i // cols) * (h + lab)
        if abs(im.width * h / (im.height * w) - 1.0) > 0.02:
            im.thumbnail((w, h))
            sheet.paste(im, (x + (w - im.width) // 2, y + (h - im.height) // 2))
        else:
            sheet.paste(im.resize((w, h)), (x, y))
        dr.text((x + 8, y + h + 4), text, fill="black", font=f)
    sheet.save(out, quality=quality)


def slice_docs(before, after, views, out):
    os.makedirs(out, exist_ok=True)
    labelled_grid([(os.path.join(after, v + ".png"), v.replace("_", " ")) for v in VIEWS], 3, 600, 300,
                  os.path.join(out, "sheet.jpg"))
    cells = []
    for v in ("shade_profile", "shade_34", "shade_bow", "shade_stern"):
        cells += [(os.path.join(before, v + ".png"), "today: " + v.replace("_", " ")),
                  (os.path.join(after, v + ".png"), "rebuild: " + v.replace("_", " "))]
    labelled_grid(cells, 2, 600, 300, os.path.join(out, "before_after.jpg"))
    tall = [n for n in TALL if os.path.exists(os.path.join(views, n + ".png"))]
    if tall:
        labelled_grid([(os.path.join(views, n + ".png"), n.replace("_", " ")) for n in tall], len(tall), 600, 780,
                      os.path.join(out, "rig.jpg"))
    sails = [n for n in SAILS if os.path.exists(os.path.join(views, n + ".png"))]
    if sails:
        labelled_grid([(os.path.join(views, n + ".png"), n.replace("_", " ")) for n in sails], 3, 600, 540,
                      os.path.join(out, "sails.jpg"))
    names = ["saloon_fwd", "saloon_aft", "galley", "nav_desk", "stairs", "hull_fwd", "hull_aft",
             "hw_bow", "anchor", "windlass", "side_deck", "quarter_s", "code0_lead", "davits", "ladder_up",
             "ladder_down", "roof_rails",
             "main_head", "main_luff", "main_tack", "jib_clew", "jib_furled", "lazy_bag", "bag_open", "code0_tack",
             "masthead", "spreaders", "gooseneck", "mast_base", "helm_winches", "furler", "traveller", "keel_profile",
             "saildrive", "rudder", "helm_close", "cockpit", "helm", "plan", "drone", "bow_quarter", "stern_quarter",
             "foredeck", "bridge_under", "profile", "head_on", "bow_close", "under"]
    names = [n for n in names if os.path.exists(os.path.join(views, n + ".png"))]
    labelled_grid([(os.path.join(views, n + ".png"), n.replace("_", " ")) for n in names],
                  3 if len(names) % 3 == 0 else 2, 600, 360,
                  os.path.join(out, "views.jpg"))


WALK_COLOURS = {"Deck": (70, 130, 200), "Saloon": (220, 150, 60), "Below": (90, 170, 90)}


def walk_plan(summary_path, out, px=4):
    import json
    import numpy as np
    w = json.load(open(summary_path))
    z = np.load(os.path.splitext(summary_path)[0] + ".npz")
    xs, ys = z["xs"], z["ys"]
    order = [d["name"] for d in w["decks"]]
    cell = w["cell_m"]
    f = font(18)
    panels = []
    for d in w["decks"]:
        name = d["name"]
        floor, stand = z[name + "_floor"], z[name + "_stand"]
        a = np.full(floor.shape + (3,), 250, dtype=np.uint8)
        a[np.isfinite(floor)] = (205, 205, 205)
        a[stand] = WALK_COLOURS.get(name, (150, 150, 150))
        im = Image.fromarray(a).resize((floor.shape[1] * px, floor.shape[0] * px), Image.NEAREST)
        dr = ImageDraw.Draw(im)

        def at(x, y):
            return (x - xs[0]) / cell * px, (y - ys[0]) / cell * px

        for way in w["ways"]:
            if name in (order[way["upper"]], order[way["lower"]]):
                ends = [at(*way["top"][:2]), at(*way["foot"][:2])]
                dr.line([c for e in ends for c in e], fill=(200, 0, 0), width=3)
                for u, v in ends:
                    dr.ellipse([u - 5, v - 5, u + 5, v + 5], fill=(200, 0, 0))
        for spot in w["spots"]:
            if order[spot["deck"]] == name:
                u, v = at(spot["x"], spot["y"])
                dr.ellipse([u - 6, v - 6, u + 6, v + 6], outline=(0, 0, 0),
                           fill=(0, 0, 0) if spot["name"] == "Helm" else (255, 220, 0))
        dr.text((10, 8), f"{name}: {d['stand_m2']} m\u00b2 to stand on   (bow to the right, starboard down)",
                fill=(0, 0, 0), font=f)
        panels.append(im)
    sheet = Image.new("RGB", (panels[0].width, sum(p.height for p in panels)), (255, 255, 255))
    y = 0
    for p in panels:
        sheet.paste(p, (0, y))
        y += p.height
    sheet.thumbnail((1200, 2400))
    sheet.save(out, quality=82)


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--walk":
        walk_plan(*sys.argv[2:])
        sys.exit(0)
    if len(sys.argv) == 6 and sys.argv[1] == "--slice":
        slice_docs(*sys.argv[2:])
    elif len(sys.argv) == 4:
        main(*sys.argv[1:])
    else:
        sys.exit(__doc__)
