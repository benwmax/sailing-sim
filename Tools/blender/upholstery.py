"""Upholstery for fleet meshes, in metres. No boat-specific coordinates or slots.

UV0 covers a panel in metres. The boxing runs U around the seam, V across it.
The shader reads the panel kind from the spare component of the material pack.
"""
from math import sin, cos, pi, exp
from mathutils import Vector

FACE, BOXING, THROW, PILLOW = 1, 2, 3, 4


def lengths(path):
    arc=[0.]
    for a,b in zip(path,path[1:]):
        arc.append(arc[-1]+(Vector(b)-Vector(a)).length)
    return arc


def panel_grid(mesh, rows, slot, tex, kind, *, flip=False, slot_fn=None):
    layers=mesh.bm.loops.layers.uv
    uv=layers.get("UVMap") or layers.new("UVMap")
    pack=layers.get("Pack") or layers.new("Pack")
    for i in range(len(rows)-1):
        for j in range(len(rows[i])-1):
            corners=[(i,j),(i+1,j),(i+1,j+1),(i,j+1)]
            if flip:
                corners.reverse()
            face=mesh.face([rows[y][x] for y,x in corners],slot_fn(i,j) if slot_fn else slot)
            if face is None:
                continue
            # Supply a short repeat on long seams to retain stitch precision
            # in half-float UVs. Each reset removes ten whole stitches.
            start=.045*int(tex[i][j][0]/.045) if kind==BOXING else 0.
            for loop,(y,x) in zip(face.loops,corners):
                u,v=tex[y][x]
                loop[uv].uv=(u-start,1.-v)
                # abs(V-.5) works both before and after the FBX V flip.
                loop[pack].uv=(0.,kind+.5)


def drape(mesh, rows, slot, **kwargs):
    """Unroll a folded throw along the centre yarn instead of projecting through it."""
    along=lengths([row[len(row)//2] for row in rows])
    tex=[[(u,v) for u in lengths(rows[i])] for i,v in enumerate(along)]
    panel_grid(mesh, rows, slot, tex, THROW, **kwargs)


def cushion(mesh, fittings, p, u, v, a, b, thickness, *, slot, lean=0, tufts=(), roll=.031, welt=None, fit=None):
    """Domed foam with a rolled edge, sewn welt and local compression at each tie."""
    p=Vector(p)
    n=u.cross(v)
    A,B,H=a/2,b/2,thickness/2
    r=min(roll,H*.72,min(A,B)*.33)
    # Include the tie centres in the grid so the dimples remain legible.
    def axis(extent,idx):
        samples={round(i/6,5) for i in range(-6,7)}
        for t in tufts:
            for offset in (-.088,-.041,-.016,0,.016,.041,.088):
                h=(t[idx]+offset)/(extent-r)
                if abs(h)<.99 and all(abs(h-s)*extent>.006 for s in samples):
                    samples.add(h)
        return sorted(samples)
    us,vs=axis(A,0),axis(B,1)
    # The optional fit callback can taper an outboard edge.
    # Fit the whole seam before sweeping the welt so it stays round.
    def point(s,t,inflate,d):
        dx=s*(A-r+inflate)*(1-.064*t**8)
        dy=t*(B-r+inflate)*(1-.067*s**8)
        pos=p+dx*u+dy*v+(d-lean*dy)*n
        return fit(pos,t) if fit else pos
    def top(s,t):
        x,y=s*(A-r),t*(B-r)
        fullness=(1-s*s)*(1-t*t)
        # Softer cut foam in the cabin and a flatter crown under the cockpit canvas.
        loft = .010 if welt else .018
        d=H+loft*fullness+.0016*sin(13*s+5*t)*fullness
        d+=.0017*(sin(14*s+5*t)*t**6+cos(12*t-3*s)*s**6)*fullness
        for i,j in tufts:
            dist=(x-i)**2+(y-j)**2
            # Four short diagonal gathers radiating from the pulled tie.
            crease = abs(abs(x-i)-abs(y-j))
            d-=.026*exp(-dist/.0021)+.007*exp(-dist/.00023)
            d-=.008*exp(-dist/.006-crease*crease/.00022)
        return point(s,t,0,d)
    grid=[[top(s,t) for s in us] for t in vs]
    # Map in the panel frame so the yarn stays continuous over tufted faces.
    tex=[[(s*(A-r), t*(B-r)) for s in us] for t in vs]
    panel_grid(mesh, grid, slot, tex, FACE)
    rim=[(s,-1) for s in us[:-1]]+[(1,t) for t in vs[:-1]]
    rim+=[(s,1) for s in reversed(us[1:])]+[(-1,t) for t in reversed(vs[1:])]
    # Shape the boxing around a recessed cord. Make its topstitch follow the
    # actual perimeter even at the tapered end of a berth.
    rows,offsets=[],[]
    radius = .00235 if welt else .0033
    for angle in (-90,-54,-22,0,None,14,32,54,73,90):
        if angle is None:
            inflate,h = r-.0011,H-r
        else:
            theta=angle*pi/180
            inflate=r*cos(theta)
            h=(H-r)*(-1 if angle<=0 else 1)+r*sin(theta)
        row=[point(s,t,inflate,h) for s,t in rim+[rim[0]]]
        if rows:
            # Use a typical section, avoiding distortion at pinched corners.
            mid=len(us)//2
            offsets.append(offsets[-1]+(row[mid]-rows[-1][mid]).length)
        else:
            offsets.append(0.)
        rows.append(row)
    arc = lengths(rows[4])
    pitch=.0045
    scale=round(arc[-1]/pitch)*pitch/arc[-1]
    tex=[[(d*scale, (offset-offsets[4])) for d in arc] for offset in offsets]
    panel_grid(mesh, rows, slot, tex, BOXING)
    fittings.f.oface(mesh,rows[0][:-1],slot,-n)
    fittings.line(rows[4][:-1],radius,welt or slot,8,closed=True)
    if welt:
        fittings.line(rows[2][:-1],.00185,welt,7,closed=True)
