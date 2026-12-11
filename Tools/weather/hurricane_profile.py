#!/usr/bin/env python3
"""Hurricane weather reference model (docs/hurricane/, storm plan item O7).

The offline twin of Source/SailingPhysics/Public/Hurricane.h: the same formulas in plain Python, so the wind profile,
the rain bands, the sea and the placement can be checked and plotted without Unreal. The C++ test
SailingSim.Physics.Hurricane.Golden holds the C++ to the numbers this script prints with --golden.

    python3 -I Tools/weather/hurricane_profile.py             # table of wind, rain and sea along a line through the storm
    python3 -I Tools/weather/hurricane_profile.py --self-test  # the checks (exit 1 on a failure)
    python3 -I Tools/weather/hurricane_profile.py --golden     # the numbers the C++ golden test holds
    python3 -I Tools/weather/hurricane_profile.py --map out.ppm  # a 240 km picture of the rain and the wind (no numpy)

Frame: the map frame (+X north, +Y east, metres); bearings clockwise from north; a wind's "from" is where it blows from.
Standard library only (the cloud and the Mac's system python both run it).
"""
import math
import sys

KNOT = 0.514444
G = 9.80665  # Sailing::kGravity
RHO_AIR = 1.15
DEG = math.pi / 180.0


def smooth(e0, e1, x):
    if e1 == e0:
        return 1.0 if x >= e1 else 0.0
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


class Hurricane:
    """Mirror of Sailing::FHurricane (defaults, track, wind, rain, cloud, sea)."""

    def __init__(self):
        # Storm (FHurricane's defaults): a category 1 hurricane, 75 kn 10-minute mean (about 81 kn as the 1-minute
        # sustained wind the National Hurricane Center quotes), 30 km to the strongest wind, Holland B 1.4.
        self.vmax_kn = 75.0
        self.rmax_m = 30000.0
        self.b = 1.4
        self.track_deg = 0.0       # direction the centre moves toward (bearing)
        self.track_ms = 5.0        # its real speed (sets the asymmetry)
        self.time_scale = 1.0      # how much faster than real the centre moves (the eye set piece)
        self.x0 = 0.0              # centre at T0 (map frame, m)
        self.y0 = 0.0
        self.t0 = 0.0
        self.band_phase = 0.0      # rad: the spiral bands' phase at T0
        self.active = True

    # --- constants (FHurricane's static constexprs) ---
    INFLOW_OUTER_DEG = 22.0     # Zhang and Uhlhorn 2012: mean surface inflow about 22 deg outside the eyewall
    INFLOW_INNER_DEG = 10.0     # smaller at the eyewall
    ASYM = 0.55                 # share of the translation added on the right (scaled by V/Vmax)
    GUST_FACTOR = 1.25          # 3 s gust over the 10 min mean at sea (WMO 2010 at-sea conversion, 1.23)
    BAND_GUST_ADD = 0.10        # a rain band's convective gusts on top
    BAND_WIND_BOOST = 0.08      # and its mean wind
    BAND_ARMS = 3
    BAND_PITCH_DEG = 15.0       # spiral pitch (crossing angle with the circle): observed 10 to 20 deg
    BAND_PERIOD_S = 3.0 * 3600  # the band pattern turns once in this (cyclonically)
    BAND_INNER = 1.8            # bands from this many Rmax ...
    BAND_OUTER = 8.0            # ... out to this many (fading)
    EYE_R = 0.6                 # clear eye inside this many Rmax
    EYEWALL_R = 1.05
    EYEWALL_W = 0.35
    EYEWALL_MMH = 60.0
    BAND_MMH = 25.0
    CDO_R = 3.5                 # the central dense overcast's reach (Rmax)
    CDO_MMH = 4.0
    OUTER_MMH = 1.0
    SEA_CAP_M = 5.0             # today's FFT ocean's honest limit (the FFT seas work raises it)

    # --- track ---
    def centre(self, t):
        d = self.track_ms * self.time_scale * (t - self.t0)
        return (self.x0 + math.cos(self.track_deg * DEG) * d, self.y0 + math.sin(self.track_deg * DEG) * d)

    def polar(self, x, y, t):
        cx, cy = self.centre(t)
        dx, dy = x - cx, y - cy
        r = math.hypot(dx, dy)
        bearing = math.atan2(dy, dx)  # bearing of the point from the centre (rad)
        return r, bearing

    # --- wind ---
    @staticmethod
    def holland(r, vmax, rmax, b):
        """Holland (1980) gradient-balance profile without Coriolis: V(r) = Vmax sqrt((Rmax/r)^B exp(1 - (Rmax/r)^B))."""
        if r <= 1.0:
            return 0.0
        y = (rmax / r) ** b
        return vmax * math.sqrt(y * math.exp(1.0 - y))

    def inflow_deg(self, r):
        return lerp(self.INFLOW_INNER_DEG, self.INFLOW_OUTER_DEG, smooth(self.rmax_m, 1.5 * self.rmax_m, r))

    def central_drop_hpa(self):
        """Holland's Vmax^2 = B dp / (rho e): the pressure drop the profile implies."""
        vmax = self.vmax_kn * KNOT
        return vmax * vmax * RHO_AIR * math.e / self.b / 100.0

    def band_presence(self, x, y, t):
        """0..1: inside a spiral rain band (log spirals, cyclonic, trailing), not the eyewall."""
        r, th = self.polar(x, y, t)
        rm = self.rmax_m
        if r < 0.5 * rm:
            return 0.0
        env = smooth(self.BAND_INNER * rm, (self.BAND_INNER + 0.7) * rm, r) * (1.0 - smooth(0.6 * self.BAND_OUTER * rm, self.BAND_OUTER * rm, r))
        if env <= 0.0:
            return 0.0
        # Counterclockwise angle from north is -bearing (the map frame is X north, Y east: bearings run clockwise).
        phi = -th
        spiral = math.log(r / rm) / math.tan(self.BAND_PITCH_DEG * DEG)
        turn = 2.0 * math.pi * (t - self.t0) / self.BAND_PERIOD_S
        p = self.BAND_ARMS * (phi + spiral - turn) + self.band_phase
        c = math.cos(p)
        arm = int(math.floor((p + math.pi) / (2.0 * math.pi))) % self.BAND_ARMS
        strength = (1.0, 0.75, 0.6)[arm]
        # Convective cells strung along each band (bursts of heavy rain), drifting along it.
        cells = 0.7 + 0.3 * math.sin(3.0 * spiral + 0.7 * p + 2.0 * math.pi * (t - self.t0) / 900.0)
        return env * strength * smooth(0.55, 0.9, c) * cells

    def eyewall_presence(self, x, y, t):
        r, _ = self.polar(x, y, t)
        rm = self.rmax_m
        return math.exp(-0.5 * ((r / rm - self.EYEWALL_R) / self.EYEWALL_W) ** 2) * smooth(self.EYE_R * rm, (self.EYE_R + 0.25) * rm, r)

    def wind_at(self, x, y, t):
        """Mean 10 m wind (m/s, the air's motion, X north and Y east): Holland, inflow, translation, bands."""
        r, th = self.polar(x, y, t)
        vmax = self.vmax_kn * KNOT
        v = self.holland(r, vmax, self.rmax_m, self.b)
        v *= 1.0 + self.BAND_WIND_BOOST * self.band_presence(x, y, t)
        # Cyclonic (northern hemisphere): counterclockwise seen from above, which in bearings is the point's bearing less
        # 90 deg, turned further in toward the centre by the inflow angle.
        motion = th - math.pi / 2.0 - self.inflow_deg(r) * DEG
        ux, uy = v * math.cos(motion), v * math.sin(motion)
        a = self.ASYM * self.track_ms * (v / vmax if vmax > 0 else 0.0)
        ux += a * math.cos(self.track_deg * DEG)
        uy += a * math.sin(self.track_deg * DEG)
        return ux, uy

    def wind_knots_from(self, x, y, t):
        ux, uy = self.wind_at(x, y, t)
        kn = math.hypot(ux, uy) / KNOT
        frm = (math.degrees(math.atan2(uy, ux)) + 180.0) % 360.0
        return kn, frm

    def gust_factor_at(self, x, y, t):
        return self.GUST_FACTOR + self.BAND_GUST_ADD * self.band_presence(x, y, t)

    # --- rain and cloud ---
    def rain_mmh(self, x, y, t):
        r, _ = self.polar(x, y, t)
        rm = self.rmax_m
        eye = smooth(self.EYE_R * rm, (self.EYE_R + 0.25) * rm, r)
        cdo = (1.0 - smooth(0.7 * self.CDO_R * rm, self.CDO_R * rm, r)) * eye
        outer = (1.0 - smooth(4.0 * rm, 10.0 * rm, r)) * eye
        rate = max(self.EYEWALL_MMH * self.eyewall_presence(x, y, t), self.BAND_MMH * self.band_presence(x, y, t))
        return max(rate, self.CDO_MMH * cdo, self.OUTER_MMH * outer)

    def deck_presence(self, x, y, t):
        """0..1: the low deck the sky draws (the eyewall, the bands, the central overcast; broken between the outer bands)."""
        r, _ = self.polar(x, y, t)
        rm = self.rmax_m
        eye = smooth(self.EYE_R * rm, (self.EYE_R + 0.25) * rm, r)
        cdo = (1.0 - smooth(0.7 * self.CDO_R * rm, self.CDO_R * rm, r)) * eye
        between = 0.45 * (1.0 - smooth(6.0 * rm, 12.0 * rm, r)) * eye
        # A band's cloud is solid wherever it rains at all (its presence is the rain's strength, which peaks near 0.6).
        return min(1.0, max(self.eyewall_presence(x, y, t), 2.0 * self.band_presence(x, y, t), cdo, between))

    # --- sea ---
    def sea_at(self, x, y, t, cap=None):
        """(wind sea Hs, Tp, swell Hs, Tp, swell from deg) at a point, capped together at cap (default SEA_CAP_M)."""
        cap = self.SEA_CAP_M if cap is None else cap
        r, th = self.polar(x, y, t)
        ux, uy = self.wind_at(x, y, t)
        u = max(math.hypot(ux, uy), 1.0)
        # Wind sea: JONSWAP fetch-limited growth on an equivalent fetch about the distance to the centre (waves in a moving
        # storm stay longer under its wind: Young 1988), no higher than fully developed (Pierson-Moskowitz, 0.21 U^2/g).
        fetch = min(max(r, 50000.0), 300000.0)
        xi = G * fetch / (u * u)
        hs_w = min(0.0016 * u * u / G * math.sqrt(xi), 0.21 * u * u / G)
        fp = 3.5 * G / u * xi ** -0.33
        tp_w = 1.0 / fp
        # Swell from the core: Hsu et al. (2000) Hmax = 0.2 dp (hPa), falling off as sqrt(2 Rmax / d) outside 2 Rmax.
        hmax = 0.2 * self.central_drop_hpa()
        hs_s = hmax * min(1.0, math.sqrt(2.0 * self.rmax_m / max(r, 1.0)))
        tp_s = lerp(11.0, 14.0, smooth(2.0 * self.rmax_m, 8.0 * self.rmax_m, r))
        swell_from = (math.degrees(th) + 180.0) % 360.0  # from the centre's direction
        total = math.hypot(hs_w, hs_s)
        if total > cap > 0.0:
            s = cap / total
            hs_w *= s
            hs_s *= s
        return hs_w, tp_w, hs_s, tp_s, swell_from

    # --- placement ---
    def place_for_wind(self, bx, by, start_kn, from_deg, eye_minutes=0.0):
        """Puts the centre so that the boat at (bx, by) has start_kn from from_deg at T0 = 0, in the right-front quadrant
        (the free-weather card), or (eye_minutes > 0) dead ahead on the track with the eye reaching her then."""
        self.t0 = 0.0
        self.time_scale = 1.0
        vmax_kn = self.vmax_kn
        start_kn = min(max(start_kn, 20.0), 0.95 * vmax_kn)
        # Symmetric first guess for the distance.
        lo, hi = self.rmax_m, 40.0 * self.rmax_m
        for _ in range(60):
            mid = 0.5 * (lo + hi)
            if self.holland(mid, vmax_kn, self.rmax_m, self.b) > start_kn:
                lo = mid
            else:
                hi = mid
        r = 0.5 * (lo + hi)
        toward = (from_deg + 180.0) * DEG
        self.band_phase = 0.0
        for rnd in range(2):
            # Round 0 puts the storm, then picks the bands' phase (out of a band now, one arriving soon); round 1 puts the
            # storm again with that phase, so the band's extra wind is counted exactly.
            for _ in range(8):
                th = toward + math.pi / 2.0 + self.inflow_deg(r) * DEG   # the point's bearing from the centre
                self.track_deg = math.degrees(th) % 360.0 if eye_minutes > 0.0 else (math.degrees(th) - 45.0) % 360.0
                # The distance for the asymmetry and the band boost: bisection along the same bearing.
                lo, hi = 0.5 * r, 2.0 * r
                for _ in range(50):
                    mid = 0.5 * (lo + hi)
                    self.x0, self.y0 = bx - math.cos(th) * mid, by - math.sin(th) * mid
                    kn, _ = self.wind_knots_from(bx, by, 0.0)
                    if kn > start_kn:
                        lo = mid
                    else:
                        hi = mid
                r = 0.5 * (lo + hi)
                self.x0, self.y0 = bx - math.cos(th) * r, by - math.sin(th) * r
                _, frm = self.wind_knots_from(bx, by, 0.0)
                err = ((frm - from_deg + 540.0) % 360.0) - 180.0
                toward -= err * DEG
            if eye_minutes > 0.0:
                # The eye set piece: the centre runs down the track to her in eye_minutes (time-compressed; the asymmetry
                # keeps the real track speed).
                self.time_scale = r / (self.track_ms * eye_minutes * 60.0)
            if rnd == 0:
                # The bands: a band's leading edge reaches her about four minutes in (BAND_ARRIVE_S), none on her at the start.
                best, best_score = 0.0, -1e9
                steps = 240
                for i in range(steps):
                    self.band_phase = 2.0 * math.pi * i / steps
                    score = self.band_presence(bx, by, BAND_ARRIVE_S) - 2.0 * self.band_presence(bx, by, 0.0)
                    if score > best_score:
                        best, best_score = self.band_phase, score
                self.band_phase = best
        return r


BAND_ARRIVE_S = 240.0


def table(h):
    print("Storm: Vmax %.0f kn (10 min), Rmax %.0f km, B %.2f, dp %.1f hPa, track %03.0f at %.1f m/s"
          % (h.vmax_kn, h.rmax_m / 1000, h.b, h.central_drop_hpa(), h.track_deg, h.track_ms))
    print("%8s %8s %6s %6s %6s %7s %7s %6s %6s" % ("east km", "kn", "from", "gust", "rain", "windHs", "swellHs", "Tp", "deck"))
    for km in (-240, -160, -113, -90, -60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60, 90, 113, 160, 240):
        x, y = 0.0, km * 1000.0
        kn, frm = h.wind_knots_from(x, y, 0.0)
        hw, tw, hs, ts, sf = h.sea_at(x, y, 0.0, cap=0.0)
        print("%8.0f %8.1f %6.0f %6.2f %6.1f %7.2f %7.2f %6.1f %6.2f" % (km, kn, frm, h.gust_factor_at(x, y, 0.0), h.rain_mmh(x, y, 0.0), hw, hs, tw, h.deck_presence(x, y, 0.0)))


def golden():
    """Numbers the C++ golden test holds (SailingSim.Physics.Hurricane.Golden): default storm at the origin, track north."""
    h = Hurricane()
    out = []
    for (n, e) in ((0.0, 30000.0), (0.0, -30000.0), (0.0, 113000.0), (60000.0, 60000.0), (0.0, 5000.0)):
        kn, frm = h.wind_knots_from(n, e, 0.0)
        out.append((n, e, round(kn, 2), round(frm, 1)))
    p = Hurricane()
    r = p.place_for_wind(0.0, 0.0, 45.0, 115.0)
    kn, frm = p.wind_knots_from(0.0, 0.0, 0.0)
    return out, (round(r / 1000.0, 2), round(kn, 2), round(frm, 1), round(p.track_deg, 1))


def self_test():
    fails = []

    def check(name, ok, detail=""):
        print(("ok   " if ok else "FAIL ") + name + ((" (" + detail + ")") if detail else ""))
        if not ok:
            fails.append(name)

    h = Hurricane()
    vmax = h.vmax_kn
    # 1. Holland peaks at Rmax, at Vmax.
    rs = [h.rmax_m * (0.2 + 0.01 * i) for i in range(400)]
    vs = [Hurricane.holland(r, vmax, h.rmax_m, h.b) for r in rs]
    i = max(range(len(vs)), key=lambda k: vs[k])
    check("Holland peak at Rmax", abs(rs[i] / h.rmax_m - 1.0) < 0.02 and abs(vs[i] - vmax) < 0.01, "%.2f Rmax, %.2f kn" % (rs[i] / h.rmax_m, vs[i]))
    # 2. Calm eye: under 20% of Vmax inside a quarter of Rmax.
    kn, _ = h.wind_knots_from(0.0, 0.2 * h.rmax_m, 0.0)
    check("Calm eye", kn < 0.25 * vmax, "%.1f kn at 0.2 Rmax" % kn)
    # 3. Cyclonic with inflow: east of the centre the wind is from the south-southeast (about 160 deg: 180 less the inflow).
    _, frm = h.wind_knots_from(0.0, 3.0 * h.rmax_m, 0.0)
    check("East side: wind from SSE", 150.0 < frm < 175.0, "from %.0f" % frm)
    _, frm = h.wind_knots_from(3.0 * h.rmax_m, 0.0, 0.0)
    check("North side: wind from ENE", 60.0 < frm < 85.0, "from %.0f" % frm)
    # 4. Right of the track is stronger (moving north: east side).
    ke, _ = h.wind_knots_from(0.0, 2.0 * h.rmax_m, 0.0)
    kw, _ = h.wind_knots_from(0.0, -2.0 * h.rmax_m, 0.0)
    check("Right of track stronger", ke > kw + 2.0, "%.1f vs %.1f kn" % (ke, kw))
    # 5. Outer bands Force 9-10 (41 to 55 kn) between about 90 and 140 km.
    for km in (90.0, 113.0, 140.0):
        k = max(h.wind_knots_from(0.0, km * 1000.0, 0.0)[0], h.wind_knots_from(0.0, -km * 1000.0, 0.0)[0])
        check("Force 9-10 at %.0f km" % km, 38.0 <= k <= 58.0, "%.1f kn" % k)
    # 6. Placement: the card's 45 kn from 115 deg at the boat.
    p = Hurricane()
    r = p.place_for_wind(1000.0, -2000.0, 45.0, 115.0)
    kn, frm = p.wind_knots_from(1000.0, -2000.0, 0.0)
    check("Placement wind", abs(kn - 45.0) < 0.3 and abs(((frm - 115.0 + 540) % 360) - 180) < 1.0, "%.2f kn from %.1f at %.0f km" % (kn, frm, r / 1000))
    rr, th = p.polar(1000.0, -2000.0, 0.0)
    rel = ((math.degrees(th) - p.track_deg + 540.0) % 360.0) - 180.0
    check("Boat in the right-front quadrant", 0.0 < rel < 90.0, "%.0f deg right of track" % rel)
    # The storm closes in over an hour (centre moves toward her side).
    r1, _ = p.polar(1000.0, -2000.0, 3600.0)
    check("Storm closes over an hour", r1 < rr, "%.0f -> %.0f km" % (rr / 1000, r1 / 1000))
    # 7. A band arrives within ten minutes, and the start is out of the band.
    now = p.band_presence(1000.0, -2000.0, 0.0)
    soon = max(p.band_presence(1000.0, -2000.0, 30.0 * k) for k in range(21))
    check("Band arrives within 10 min", now < 0.2 and soon > 0.5, "%.2f now, %.2f max" % (now, soon))
    # 8. Rain: heavy in the eyewall, none in the eye, bands 15-40 mm/h.
    check("Eyewall rain", h.rain_mmh(0.0, h.rmax_m * 1.05, 0.0) > 40.0, "%.0f mm/h" % h.rain_mmh(0.0, h.rmax_m * 1.05, 0.0))
    check("Dry eye", h.rain_mmh(0.0, 0.2 * h.rmax_m, 0.0) < 0.5)
    band_max = max(h.rain_mmh(0.0, km * 1000.0, 0.0) for km in range(60, 200, 1))
    check("Band rain", 12.0 < band_max <= 40.0, "%.0f mm/h" % band_max)
    # 9. Sea: uncapped outer-band sea 5-8 m, capped at 5 m.
    hw, tw, hs, ts, sf = p.sea_at(1000.0, -2000.0, 0.0, cap=0.0)
    tot = math.hypot(hw, hs)
    check("Outer-band sea (uncapped)", 4.5 < tot < 8.5, "wind sea %.1f m %.1f s, swell %.1f m %.1f s" % (hw, tw, hs, ts))
    hw, tw, hs, ts, sf = p.sea_at(1000.0, -2000.0, 0.0)
    check("Sea cap", abs(math.hypot(hw, hs) - Hurricane.SEA_CAP_M) < 1e-6)
    cbear = (math.degrees(math.atan2(p.y0 - (-2000.0), p.x0 - 1000.0)) + 360.0) % 360.0
    check("Swell from the storm", abs(((sf - cbear + 540) % 360) - 180) < 1.0, "%.0f vs %.0f" % (sf, cbear))
    # 10. Eye set piece: the centre reaches her at eye_minutes.
    e = Hurricane()
    e.place_for_wind(0.0, 0.0, 45.0, 115.0, eye_minutes=30.0)
    d, _ = e.polar(0.0, 0.0, 1800.0)
    check("Eye arrives on time", d < 0.05 * e.rmax_m, "%.1f km off at 30 min" % (d / 1000))
    return fails


def write_map(path, h, size_km=240.0, px=240):
    """A plain PPM picture centred on the storm: rain (blue to white), wind speed in red, the eye black."""
    with open(path, "wb") as f:
        f.write(b"P6 %d %d 255\n" % (px, px))
        for row in range(px):
            n = (0.5 - (row + 0.5) / px) * size_km * 1000.0
            line = bytearray()
            for col in range(px):
                e = ((col + 0.5) / px - 0.5) * size_km * 1000.0
                rain = min(h.rain_mmh(n, e, 0.0) / 60.0, 1.0)
                kn, _ = h.wind_knots_from(n, e, 0.0)
                w = min(kn / h.vmax_kn, 1.0)
                line += bytes((int(255 * w), int(255 * rain * 0.8), int(255 * min(1.0, rain + 0.2 * h.deck_presence(n, e, 0.0)))))
            f.write(line)


def main(argv):
    if "--self-test" in argv:
        fails = self_test()
        print("%d failed" % len(fails) if fails else "all passed")
        return 1 if fails else 0
    if "--golden" in argv:
        pts, place = golden()
        for n, e, kn, frm in pts:
            print("{ %.0f, %.0f, %.2f, %.1f }," % (n, e, kn, frm))
        print("placement: r %.2f km, %.2f kn from %.1f, track %.1f" % place)
        return 0
    if "--map" in argv:
        path = argv[argv.index("--map") + 1]
        write_map(path, Hurricane())
        print("wrote", path)
        return 0
    table(Hurricane())
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
