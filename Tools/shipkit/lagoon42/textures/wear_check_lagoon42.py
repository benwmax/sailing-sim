"""The Lagoon 42's texture-loop checks (docs/lagoon42-11): the Catalina 22's (Tools/shipkit/catalina22/textures/
wear_check_c22.py, docs/c22-9) on her renders, cards and maps.

    python3 -I Tools/shipkit/lagoon42/textures/wear_check_lagoon42.py <renders dir> [--out wear_check.json] [--sheets <dir>]

The renders are render_wear_lagoon42.py's. Checks:

  coverage   every material the build uses is in a card or in 'unweathered' (with its reason)
  ladder     each kind's colour moves away from new as she ages and is neglected: L4 at least 8 (CIE76) from L0, L2 at
             least 4, L1 <= L2 <= L4 in that distance, and the kept L3 at least 6 from the neglected L4 (the
             Catalina's numbers), each material measured on its own and averaged over the kind by pixels
  maps       her own maps (Inputs/lagoon42-detail) tile, show no big repeat, give 4 px/mm or more, and their patterns
             are the card's
  budget     her own maps' memory with mips under the card's cap

Not run here: the colour targets (no CC0 scan of her surfaces was taken: her finishes are the game library's or new
ones listed in the card) and the blind rounds (the ladder sheets are written for one; docs/lagoon42-11 says so).
--sheets writes each surface's ladder (ladder_<sheet>.jpg, L0 to L4) cropped from its view to where its materials are.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, HERE)
import weathering_lagoon42 as WL  # noqa: E402  (first: it points the Catalina's modules at her cards)
sys.path.insert(0, os.path.join(REPO, "Tools", "shipkit", "catalina22", "textures"))
import wear_check_c22 as WK  # noqa: E402

LEVELS = WK.LEVELS
WK.CARDS = WL.CARDS
WK.LADDER_EXEMPT = {}
WK.UNSEEN_OK = {"plastic.white": "the mast's small fittings and the switch panels' faces: no wear view frames them at a size "
                                 "worth measuring; the dresser is the Catalina's, whose ladder passes (docs/c22-9)"}
# each sheet: the view that shows it best and the materials to crop to
WK.SHEETS = {"topsides": ("hull", ("Topsides",)),
             "bottom": ("bottom", ("Antifouling", "Keel")),
             "deck": ("deck", ("NonSkidGrey", "Deck")),
             "trampoline": ("foredeck", ("Trampoline",)),
             "teak": ("cockpit", ("Teak",)),
             "cushions": ("cockpit", ("Cushion",)),
             "canvas": ("bag", ("SailBag",)),
             "anchor": ("anchor", ("Galvanised",)),
             "saloon": ("saloon", ("Upholstery", "Joinery", "Floor")),
             "galley": ("galley", ("Counter", "Joinery"))}


def check_maps():
    meta = json.load(open(os.path.join(WL.OWN_DIR, "lagoon42_detail.json")))
    out, total = {}, 0.0
    for name, card in WL.CARDS["maps"]["own"].items():
        m = meta[name]
        w, h = m["px"]
        mb = (w * h * 1.0 + w * h * 0.5) * 4.0 / 3.0 / 2 ** 20
        total += mb
        ok = (m["tiling_N"] <= 1.0 and m["tiling_M"] <= 1.0 and m["repeat_N"] < 0.2 and m["repeat_M"] < 0.2
              and m["px_per_mm"] >= WL.CARDS["closest_px_per_mm"] and all(v["pass"] for v in m["size"].values()))
        out[name] = {k: m[k] for k in ("tiling_N", "tiling_M", "repeat_N", "repeat_M", "px_per_mm", "size")}
        out[name].update(mb_high=round(mb, 3), pass_=bool(ok))
    cap = WL.CARDS["budget"]["high_mb"]
    return out, {"high_mb": round(total, 3), "cap_mb": cap, "pass_": total <= cap}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("renders")
    ap.add_argument("--out", default=None)
    ap.add_argument("--sheets", default=None)
    a = ap.parse_args()
    if a.sheets:
        WK.make_sheets(a.renders, a.sheets)
    rp = os.path.join(a.renders, "wear_report.json")
    report = json.load(open(rp)) if os.path.exists(rp) else None
    meas, seen = WK.measure(a.renders)
    kinds, mats = WK.by_kind(meas)
    ladder = WK.check_ladder(meas, mats)
    maps, budget = check_maps()
    fails = [] if report and not report["uncovered"] else [f"coverage {report['uncovered'] if report else 'no wear_report.json'}"]
    fails += [f"ladder {k}" + (f" ({v['status']})" if "status" in v else "") for k, v in ladder.items() if not v["pass"]]
    fails += [f"map {k}" for k, v in maps.items() if not v["pass_"]]
    fails += [] if budget["pass_"] else ["budget"]
    unseen = sorted(set(WL.material_index()) - set(seen))
    rep = {"coverage": report and {k: report[k] for k in ("uncovered", "not_built")}, "ladder": ladder, "maps": maps,
           "budget": budget, "seen_in": seen, "not_in_any_view": unseen, "fails": fails,
           "not_run": {"colour": "no CC0 scans taken for her", "blind": "no blind round this slice"}}
    json.dump(rep, open(a.out or os.path.join(a.renders, "wear_check.json"), "w"), indent=1)
    for k, v in ladder.items():
        if "status" in v:
            print(f"ladder {k:22s} {v['status']}  FAIL")
            continue
        print(f"ladder {k:22s} from new {v['from_new']}  kept/neglected {v['kept_vs_neglected']}  "
              f"{'pass' if v['pass'] else 'FAIL'}")
    for k, v in maps.items():
        print(f"map {k}: tiling {v['tiling_N']}/{v['tiling_M']} repeat {v['repeat_N']}/{v['repeat_M']} "
              f"{v['px_per_mm']} px/mm {v['mb_high']} MB {'pass' if v['pass_'] else 'FAIL'}")
    print(f"budget {budget['high_mb']} of {budget['cap_mb']} MB on High")
    print("not in any wear view:", unseen)
    print("FAILS:" if fails else "all checks pass", fails if fails else "")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
