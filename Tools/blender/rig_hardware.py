"""Parametric rig fittings for the fleet mesh builder. Metres, +X forward, +Y starboard.

Each part is built about its actual pin or bearing centre. Profiles are (axial
distance, radius), starting at the low end and following the outer wall first.
"""
from math import cos, sin, pi
from mathutils import Vector

X, Y, Z = (Vector(v) for v in ((1, 0, 0), (0, 1, 0), (0, 0, 1)))
STEEL, ALLOY, CAST = "Stainless", "Aluminium", "PaintedAluminium"
BLACK, RUBBER, CARBON = "BlackPlastic", "Rubber", "CarbonMatte"


def frame(axis):
    n = Vector(axis).normalized()
    u = n.cross(Z if abs(n.z)<.9 else X).normalized()
    return u, n.cross(u), n


class Fittings:
    def __init__(self, fleet, mesh):
        self.f, self.m = fleet, mesh

    def line(self, path, r, material, sides=10, closed=False):
        """Sweep hose, wire or rope without flipping the section on vertical bends."""
        pts = [Vector(p) for p in path]
        unit = [(b-a).normalized() for a,b in zip(pts,pts[1:])]
        if closed:
            unit.append((pts[0]-pts[-1]).normalized())
        rings = []
        for i,p in enumerate(pts):
            prev = unit[i-1] if i or closed else unit[0]
            tangent = (prev+unit[min(i,len(unit)-1)]).normalized()
            if not i:
                u, v, _ = frame(tangent)
            else:
                u = last.rotation_difference(tangent) @ u
                v = tangent.cross(u)
            last = tangent
            ring = [p+r*(cos(2*pi*j/sides)*u+sin(2*pi*j/sides)*v) for j in range(sides)]
            rings.append(ring+[ring[0]])
        if closed:
            rings.append(rings[0])
        else:
            self.f.oface(self.m,rings[0][:-1],material,-unit[0])
            self.f.oface(self.m,rings[-1][:-1],material,unit[-1])
        self.m.grid(rings,material)

    def hose(self, path, r):
        """Round the elbows with tangent quadratic bends. Preserve both end fittings."""
        pts = [path[0]]
        for a,b,c in zip(path,path[1:],path[2:]):
            start, end = b.lerp(a,.44), b.lerp(c,.44)
            for j in range(6):
                t = j/5
                pts.append(start.lerp(b,t).lerp(b.lerp(end,t),t))
        self.line(pts+[path[-1]],r,RUBBER,12)

    def turn(self, at, axis, profile, metal=STEEL, n=20):
        """Turn an arbitrary section, including open bores, shoulders and recessed faces."""
        u, v, w = frame(axis)
        rays = [cos(2*pi*i/n)*u + sin(2*pi*i/n)*v for i in range(n)]
        self.m.grid([[Vector(at)+w*d+ray*r for ray in rays+[rays[0]]] for d,r in profile], metal)

    def bush(self, at, axis, outer, bore, length, metal=STEEL, n=20):
        h = length/2
        e = min((outer-bore)*.24, h*.43, .002)
        self.turn(at,axis,[(-h,bore),(-h,outer-e),(-h+e,outer),(h-e,outer),
                           (h,outer-e),(h,bore),(-h,bore)],metal,n)

    def bolt(self, at, axis, r=.011, socket=False):
        """Washer and chamfered hex, or a button head with a hexagonal driver recess."""
        p, d = Vector(at), Vector(axis).normalized()*r
        self.turn(p,d,[(-.25*r,0),(-.25*r,1.24*r),(.12*r,1.24*r),(.22*r,1.12*r),(.22*r,0)],STEEL,14)
        if socket:
            self.turn(p,d,[(.19*r,.86*r),(.34*r,.97*r),(.57*r,.89*r),(.73*r,.67*r)],STEEL,18)
            # Bridge a round shoulder to the six flats of a recessed keyway.
            u, v, _ = frame(d)
            rays = [cos(pi*i/9)*u+sin(pi*i/9)*v for i in range(19)]
            rim = [p+.73*d+.67*r*e for e in rays]
            mouth = [p+.73*d+e*(r*.41*cos(pi/6)/cos(pi*((i%3)-1.5)/9)) for i,e in enumerate(rays)]
            self.m.grid([rim,mouth],STEEL)
            self.turn(p,d,[(.73*r,.41*r),(.32*r,.41*r),(.32*r,0)],BLACK,6)
        else:
            self.turn(p,d,[(.17*r,.87*r),(.28*r,r),(.92*r,r),(1.03*r,.86*r),(1.03*r,0)],STEEL,6)
            self.turn(p,d,[(1.01*r,.57*r),(1.23*r,.57*r),(1.3*r,.49*r),(1.3*r,0)],STEEL,12)

    def clevis(self, at, axis, r, span):
        """Shouldered cross-pin. Washer and bent split pin at the far end."""
        p, d = Vector(at), Vector(axis).normalized()
        h = span/2
        self.turn(p,d,[(-h-r,0),(-h-r,.83*r),(-h-.84*r,r),(h,r),(h,1.37*r),
                       (h+.25*r,1.37*r),(h+.42*r,1.18*r),(h+.42*r,0)],STEEL,22)
        self.bush(p-d*(h+.11*r),d,1.4*r,r,.22*r,STEEL,18)
        u, v, _ = frame(d)
        if abs(d.z)<.85:
            u = (Z-d*d.z).normalized()
            v = d.cross(u)
        c = p-d*(h+.55*r)
        wire = [(-2.4,-.76),(-1.21,-.1),(1.1,-.1),(1.45,-.30),(1.67,-.22),
                (1.74,0),(1.67,.22),(1.45,.30),(1.1,.1),(-1.3,.1),(-2,.41)]
        self.line([c+r*(u*a+v*b) for a,b in wire],r*.094,STEEL,7)

    def lens(self, pin, toward, axis, length, radius, heel, thickness, metal, bore=0, steps=12):
        """A forged lug with a semicircular nose and a flared heel, bored through the nose.

        Work in a pin-centred plane, so the eye stays coaxial even on a swept bracket.
        """
        c, w = Vector(pin), Vector(axis).normalized()
        u = (Vector(toward)-w*w.dot(Vector(toward))).normalized()
        v = w.cross(u)
        h = thickness*.5
        e = min(.0028, h*.38, radius*.15)
        def rim(z, cut):
            r = radius-cut
            end = length-cut
            points = [(end,0),(end,heel-cut)]
            points += [(r*cos(pi/2+pi*i/steps),r*sin(pi/2+pi*i/steps)) for i in range(steps+1)]
            points += [(end,-heel+cut),(end,0)]
            return [c+u*x+v*y+w*z for x,y in points]
        rows = [rim(-h,e),rim(-h+e,0),rim(h-e,0),rim(h,e)]
        self.m.grid(rows,metal)
        if bore:
            def inner(row,z):
                return [c+w*z+(pt-c-w*z).normalized()*bore for pt in row]
            self.m.grid([rows[-1],inner(rows[-1],h),inner(rows[0],-h),rows[0]],metal)
        else:
            for row,s in [(rows[0],-1),(rows[-1],1)]:
                self.f.oface(self.m,row[:-1],metal,w*s)

    def sheave(self, at, axle, r, width, groove, metal=BLACK, n=36):
        """Flanged sheave with a round rope groove, two dished faces and a hub."""
        h = .5*width
        side = [(-h,.19*r),(-h,.40*r),(-h*.65,.46*r),(-h*.65,.72*r),
                (-h,.78*r),(-h,.95*r),(-h*.88,r),(-h*.66,r),(-h*.46,r-.66*groove)]
        self.turn(at,axle,side+[(0,r-groove)]+[(-z,d) for z,d in reversed(side)]+[side[0]],metal,n)
        self.bush(at,axle,r*.32,r*.18,width+.004,STEEL,20)
