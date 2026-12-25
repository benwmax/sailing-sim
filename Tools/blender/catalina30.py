"""Catalina 30 Mk I cruising fit. Dimensions in body-frame metres."""
from math import cos, sin, pi, tau


class Catalina30:
    def __init__(self, mesh, tube, lathe):
        self.mesh = mesh
        self.tube = lambda path, r, mat="Stainless", n=12: tube(mesh, path, r, mat, n)
        self.turn = lambda x, y, profile, mat: lathe(mesh, x, y, profile, mat, 48)

    def pad(self, center, size, mat, radius=0.018, bevel=0.003, vertical=False):
        """Moulded panel with a radiused plan and rolled edges, optionally on the bulkhead."""
        x, y, z = center
        a, b, h = (v / 2 for v in size)
        r = min(radius, 0.98*a, 0.98*b)
        e = min(bevel, 0.95*r, 0.95*h)
        rows = []
        for sign, steps in ((-1, range(3, -1, -1)), (1, range(4))):
            for j in steps:
                d = sign * (h - e + e*sin(j*pi/6))
                rad = r - e + e*cos(j*pi/6)
                row = []
                for i, (u, v) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
                    for k in range(7):
                        t = i*pi/2 + k*pi/12
                        p, q = u*(a-r) + rad*cos(t), v*(b-r) + rad*sin(t)
                        row.append((x+d, y+p, z+q) if vertical else (x+p, y+q, z+d))
                rows.append(row + row[:1])
        self.mesh.grid(rows, mat)
        self.mesh.face(rows[0][:-1], mat)
        self.mesh.face(rows[-1][-2::-1], mat)

    def helm(self, x, sole):
        z = sole + 0.95
        def turned(profile, mat="Stainless"):
            self.turn(x, 0, [(r, z+h) for h, r in profile], mat)

        turned([(-0.97, 0.147), (-0.936, 0.147), (-0.93, 0.14), (-0.928, 0.095), (-0.91, 0.079),
                (-0.86, 0.071), (-0.19, 0.068), (-0.14, 0.082), (-0.11, 0.105), (-0.095, 0.11), (0.06, 0.11),
                (0.07, 0.102), (0.07, 0)], "Deck")
        for h, r in ((-0.92, 0.117), (-0.125, 0.098), (0.07, 0.114), (0.13, 0.108)):
            turned([(h-0.009, r-0.012), (h-0.006, r), (h+0.005, r), (h+0.01, r-0.012)])
        turned([(0.07, 0.104), (0.13, 0.103), (0.142, 0.095), (0.145, 0)], "BlackPlastic")
        turned([(0.142+0.071*sin(i*pi/24), 0.089*cos(i*pi/24)) for i in range(13)], "CabinWindow")
        for k in range(36):
            t = tau*k/36
            self.tube([(x+r*cos(t), r*sin(t), z+0.146+0.071*(1-(r/0.089)**2)**0.5)
                       for r in (0.074 if k%3 else 0.065, 0.085)], 0.0016, "Deck", 6)

        # North mark and lubber line, both on the compass dome.
        self.tube([(x-.088*cos(t),0,z+.145+.071*sin(t)) for t in (pi*i/32 for i in range(2,15))],.0026,"Rope")
        for a in (-.3,.3):
            self.tube([(x+.034,0,z+.212),(x+.057,.034*a,z+.202)],.003,"Deck")
        # Guard with continuous bends, clamp plate and deck sockets.
        gx = x+0.137
        self.pad((x+0.066, 0, z-0.105), (0.19, 0.365, 0.017), "Stainless", 0.037)
        for side in (-1, 1):
            y = side*0.156
            self.turn(gx, y, [(0.039, sole-0.01), (0.039, sole+0.01), (0.022, sole+0.018), (0.018, sole+0.055)], "Stainless")
            self.tube([(gx, y, sole), (gx, y, z+0.23)], 0.014)
            self.tube([(x, side*0.095, z-0.035), (x, side*0.143, z-0.035), (x-0.033, side*0.16, z+0.103)], 0.009)
            self.turn(x-0.033, side*0.16, [(0.012, z+0.093), (0.022, z+0.11), (0.022, z+0.14), (0.016, z+0.15), (0, z+0.153)], "BlackPlastic")
        self.tube([(gx, s*(0.074+0.082*cos(i*pi/24)), z+0.23+0.082*sin(i*pi/24))
                   for s, steps in ((-1, range(13)), (1, range(12, -1, -1))) for i in steps], 0.014)

        # Sweep the rim in the wheel plane to avoid twisting the profile at vertical tangents.
        hub = x-0.183
        def radial(t, r, d=0):
            return hub+d, r*sin(t), z+r*cos(t)
        rim = [[radial(tau*i/144, 0.42+0.014*cos(tau*j/16), 0.014*sin(tau*j/16))
                for j in range(17)] for i in range(145)]
        self.mesh.grid(rim, "Stainless")
        for k in range(8):
            t = tau*k/8
            self.tube([radial(t, 0.036), radial(t, 0.416)], 0.006)
            self.tube([radial(t, 0.04), radial(t, 0.086)], 0.009)
        for a, b, r, mat in ((-0.024, 0.11, 0.043, "Stainless"), (-0.034, -0.021, 0.052, "Stainless"),
                          (-0.045, -0.034, 0.032, "BlackPlastic"), (-0.054, -0.045, 0.021, "Stainless")):
            self.tube([(hub+a, 0, z), (hub+b, 0, z)], r, mat, 48)

    def well(self, H, ck, wheel):
        aft, front, w, depth = ck
        sole = H.deck_z(wheel, w)-depth
        z = sole+0.356
        for s in (-1, 1):
            y = s*(w-0.19)
            self.pad((-2.685, y, z-0.19), (2.736, 0.392, 0.38), "Deck", 0.055, 0.024)
            for x, length in ((-3.427, 1.135), (-2.105, 1.445)):
                self.pad((x, y, z), (length, 0.354, 0.012), "Rubber", 0.044)
                self.pad((x, y, z+0.013), (length-0.014, 0.342, 0.022), "Deck", 0.039, 0.008)
                self.pad((x, y, z+0.024), (length-0.077, 0.287, 0.004), "NonSkid", 0.029)
                for sign in (-1, 1):
                    hx = x+sign*(length/2-0.126)
                    self.pad((hx, s*0.785, z+0.026), (0.064, 0.046, 0.006), "Stainless", 0.007)
                    self.tube([(hx-0.034, s*0.795, z+0.031), (hx+0.034, s*0.795, z+0.031)], 0.006)
                self.turn(x, s*0.505, [(0.032, z+0.023), (0.031, z+0.029), (0.026, z+0.031), (0, z+0.031)], "Stainless")
                self.turn(x, s*0.505, [(0.021, z+0.031), (0.021, z+0.033), (0, z+0.033)], "BlackPlastic")
                self.tube([(x-0.02, s*0.505, z+0.034), (x+0.02, s*0.505, z+0.034)], 0.004)
            # Coaming cap and handhold along the inboard edge.
            self.pad((-2.875, s*0.85, z+0.15), (2.25, 0.085, 0.082), "Deck", 0.046, 0.018)
            self.pad((-2.875, s*0.85, z+0.194), (2.21, 0.074, 0.016), "Wood", 0.041, 0.007)
            # Two turns on each primary with a loose coil on the side deck.
            wx = -1.65
            wz = H.deck_z(wx, s*0.95)
            path = [(wx+0.047*cos(t), s*(0.95+0.047*sin(t)), wz+0.083-0.012*i/48)
                    for i in range(109) for t in (tau*i/48,)]
            path += [(wx-0.07, s*1.003, wz+0.038), (wx-0.14, s*1.056, wz+0.013)]
            for i in range(161):
                t = tau*i/40
                x = wx-0.246+0.129*cos(t) + (0.018*sin(1.25*t)-0.045*i/160 if s<0 else 0)
                y = s*(1.107+0.067*sin(t)+0.009*sin(t*0.75))
                path.append((x, y, H.deck_z(x, y)+0.006+0.011*i/40))
            if s < 0:
                for i in range(1,33):
                    t = i/32
                    x, y = wx-.162-.402*t, -1.107-.108*sin(pi*t)
                    path.append((x,y,H.deck_z(x,y)+.006+.044*(1-t)**4))
            self.tube(path, 0.0055, "Rope", 8)
        # Slatted removable sole grating forward of the steering pedestal.
        for i in range(-6, 7):
            self.pad((-2.266, i*0.061, sole+0.019), (1.706, 0.055, 0.023), "Wood", 0.009)
        for x in (-3.144, -1.388):
            self.pad((x, 0, sole+0.019), (0.05, 0.79, 0.023), "Wood", 0.008)
        self.helm(wheel, sole)

    def cabin(self, H, spec, kit):
        aft, front, width, height = spec
        roof = H.deck_z(aft, 0)+height
        def top(x):
            return roof - 0.045*max(0, (x-1.2)/1.1)**2
        def half(x):
            return width-0.10*((x-aft)/(front-aft))**2

        # Rounded shoulders, with the forward stations raked down to the deck.
        rows = []
        for i in range(49):
            x = aft+(front-aft)*i/48
            w = half(x)-0.07
            def point(y, z):
                return x-0.48*(i/48)**8*(z-1.1)/height, y, z
            shoulder = [(w-0.067+0.067*cos(j*pi/16), top(x)-0.094+0.067*sin(j*pi/16)) for j in range(9)]
            side = [(half(x), 1.035)] + shoulder
            row = [point(-y, z) for y, z in side]
            row += [point((w-0.067)*k/10, top(x)-0.005-0.022*(k/10)**2) for k in range(-9, 10)]
            row += [point(y, z) for y, z in reversed(side)]
            rows.append(row)
        self.mesh.grid(rows, "Deck", flip=True, slot_fn=lambda i, j: "NonSkid" if 9<=j<29 else "Deck")
        self.mesh.face(rows[0][::-1], "Deck")
        # Fan across the raked windscreen end.
        for p, q in zip(rows[-1], rows[-1][1:]):
            self.mesh.face([(front, 0, 1.035), p, q], "Deck")
        for s in (-1, 1):
            self.tube([row[3 if s<0 else -4]
                       for row in rows], 0.014, "Wood")
            for a, b in ((-1.14, -0.34), (-0.25, 0.54), (0.63, 1.31), (1.48, 1.99)):
                # Laminated portlight with a gasket and a raised aluminium extrusion.
                loops = []
                for inset, offset in ((0, 0.002), (0.006, 0.014), (0.019, 0.016), (0.026, 0.012)):
                    r = 0.059-inset
                    loop = []
                    for i, (u, v) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
                        for k in range(9):
                            t = i*pi/2+k*pi/16
                            x = (b-0.059 if u>0 else a+0.059)+r*cos(t)
                            z = top(x)-0.273+v*0.061+r*sin(t)
                            y = half(x)-0.07*(z-1.035)/(top(x)-0.094-1.035)
                            loop.append((x, s*(y+offset), z))
                    loops.append(loop+loop[:1])
                self.mesh.grid(loops, "Aluminium", flip=s<0, slot_fn=lambda i, j:"Rubber" if i==2 else "Aluminium")
                self.mesh.face(loops[-1] if s>0 else loops[-1][::-1], "CabinWindow")
            kit("HandrailTeak", 0.83, s*0.628, roof-0.029, length=2.06, loops=7)
            self.pad((aft+0.423, s*0.379, roof+0.006), (0.93, 0.052, 0.052), "Wood", 0.02, 0.009)
        kit("HatchFwd", front+0.45, 0, H.deck_z(front+0.45, 0))
        self.pad((aft+0.395, 0, roof+0.015), (0.873, 0.705, 0.053), "Deck", 0.042, 0.012)
        self.pad((aft+0.39, 0, roof+0.042), (0.784, 0.63, 0.007), "NonSkid", 0.032)
        # Stowed canvas under the boom, forward of the slide and behind the traveller.
        for i in range(3):
            self.pad((aft+0.795+i*0.034, 0, roof+0.079), (0.061, 1.15, 0.071), "SailCover", 0.029, 0.023)
        for i in range(4):
            self.tube([(aft+.781+i*.031+.003*sin(17*y+i),y,roof+.108+.005*cos(11*y+i))
                       for y in (j*.014 for j in range(-40,41))],.009,"SailCover")
        # Canvas ties share the cover's material pack instead of a separate hiking-strap slot.
        for y in (-0.49, -0.26, 0.26, 0.49):
            self.pad((aft+0.829, y, roof+0.079), (0.134, 0.035, 0.078), "SailCoverTan", 0.014, 0.012)
        self.companionway(aft, roof)
        return top, half

    def companionway(self, x, z):
        def panel(y, h, w, b, d, mat, r=0.012):
            self.pad((x-d/2, y, z+h), (w, b, d), mat, r, 0.003, True)
        panel(0, -0.365, 0.664, 0.73, 0.024, "Rubber")
        for i in range(4):
            panel(0, -0.63+0.176*i, 0.625, 0.171, 0.046, "Wood")
        for s in (-1, 1):
            panel(s*0.333, -0.356, 0.062, 0.739, 0.073, "Wood")
            for h in (-0.68, -0.37, -0.048):
                self.tube([(x-0.072, s*0.333, z+h), (x-0.077, s*0.333, z+h)], 0.006)
        panel(0, -0.736, 0.785, 0.055, 0.102, "Wood")
        panel(0, 0.006, 0.748, 0.057, 0.083, "Wood")
        panel(0, -0.053, 0.054, 0.108, 0.089, "Stainless")
        self.tube([(x-0.086, 0, z-0.078), (x-0.108, 0, z-0.078)], 0.013)
        # Companionway step with inset grip strips.
        self.pad((x-0.119, 0, z-0.825), (0.244, 0.726, 0.063), "Deck", 0.04, 0.016)
        for j in range(4):
            self.pad((x-0.05-0.05*j, 0, z-0.791), (0.037, 0.664, 0.009), "Wood", 0.013)
        for s in (-1, 1):
            panel(s*0.568, -0.299, 0.276, 0.234, 0.022, "Wood", 0.032)
            y = s*0.568
            if s > 0:
                panel(y,-.299,.216,.187,.042,"BlackPlastic",.024)
                panel(y,-.281,.18,.11,.051,"Aluminium",.012)
                panel(y,-.281,.166,.096,.057,"CabinWindow",.008)
                for j in range(4):
                    panel(y-.063+j*.042,-.359,.025,.016,.051,"Deck" if j!=3 else "SailCoverTan")
                continue
            for d, r, mat in ((0.036, 0.098, "BlackPlastic"), (0.044, 0.086, "Stainless"), (0.048, 0.079, "CabinWindow")):
                self.tube([(x-d+0.018, y, z-0.299), (x-d, y, z-0.299)], r, mat, 48)
            for i in range(24):
                a = tau*i/24
                self.tube([(x-0.05, y+r*sin(a), z-0.299+r*cos(a)) for r in (0.055 if i%3==0 else 0.064, 0.071)], 0.002, "Deck", 6)
            self.tube([(x-0.052, y, z-0.299), (x-0.052, y+s*0.034, z-0.255)], 0.003, "Deck")

    def ladder(self, stern, z):
        """Boarding ladder with return bends, stand-offs and teak treads."""
        x = stern-0.085
        for s in (-1, 1):
            y = s*0.188
            self.tube([(x, y, z-0.82), (x, y, z+0.036)], 0.015)
            self.tube([(x+0.105*(1-cos(t)), y, z+0.036+0.105*sin(t))
                       for t in (i*pi/24 for i in range(25))], 0.015)
            self.tube([(x+0.21, y, z), (x+0.21, y, z+0.036)], 0.015)
            self.turn(x+0.21, y, [(0.036, z), (0.036, z+0.015), (0.02, z+0.023)], "Stainless")
            self.tube([(x, y, z-0.16), (stern+0.16, y, z-0.16)], 0.012)
        for k in range(4):
            h = z-0.126-0.22*k
            self.tube([(x, -0.188, h), (x, 0.188, h)], 0.015)
            self.pad((x, 0, h+0.018), (0.072, 0.334, 0.025), "Wood", 0.018, 0.006)
