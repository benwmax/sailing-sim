"""Shared GRP edge profiles in boat coordinates (metres). No boat-specific slots."""
from math import cos, sin, radians, ceil


def arc(y, z, radius, start, end, steps=6):
    """Cross-section arc including the two tangent points."""
    return [(y + radius*cos(t), z + radius*sin(t))
            for t in (radians(start + (end-start)*i/steps) for i in range(steps+1))]


def extrusion(fleet, mesh, side, x0, x1, section, slot='Deck'):
    """Extrude a counterclockwise YZ profile on either side, with closed ends."""
    rows = [[(x, side*y, z) for y, z in section] for x in (x0, x1)]
    mesh.grid([row+[row[0]] for row in rows], slot, flip=side < 0)
    for row, normal in zip(rows, (-1, 1)):
        fleet.oface(mesh, row, slot, (normal, 0, 0))


def coaming(fleet, mesh, side, x0, x1, y, base, height, width, wall, cap):
    """One continuous laminate from the well to the return underneath the ledge."""
    top, outer, inner = base+height, y+width, y+wall
    r = min(.032, cap*.4, wall*.8)
    section = [(y, base), (inner, base)]
    section += arc(inner+r, top-cap-r, r, 180, 90)
    section += arc(outer-r*.5, top-cap+r*.5, r*.5, -90, 0)
    section += arc(outer-r, top-r, r, 0, 90)
    section += arc(y+r, top-r, r, 90, 180)
    extrusion(fleet, mesh, side, x0, x1, section)


def drip_edge(fleet, mesh, side, x0, x1, y, z, depth):
    """Rolled coachroof edge with a return bead and a recessed drip break underneath."""
    r = depth*.5
    # The outward face is tangent to the roof at the top and to the drip bead below.
    profile = [(0, -1), (.12, -1), (.17, -.87), (.23, -.82), (.29, -.86),
               (.34, -1.03), (.42, -1.07), (.52, -1.06), (.60, -1.0)]
    profile += arc(.60, -.60, .40, -90, 0)
    profile += arc(0, 0, 1, 0, 90, 10)
    extrusion(fleet, mesh, side, x0, x1, [(y+r*u, z+r*v) for u,v in profile])


def portlight(fleet, mesh, side, half_beam, cx, cz, width, height, radius):
    """Sculpted gelcoat landing and compressed black seal around a hull light.

    Subdivide the straights too, so the sill tracks the changing hull curvature.
    Positive offsets are outside the nominal cut. Depth is outboard from the shell.
    """
    # Start buried, roll up to a low crown, then step down to the gasket.
    section = [(.042, -.003), (.040, .0004), (.035, .002), (.030, .0055),
               (.026, .008), (.022, .0088), (.018, .008), (.014, .005), (.013, .0035),
               (.012, .005), (.009, .006), (-.007, .006), (-.011, .005), (-.013, .003),
               (-.014, -.001), (-.014, -.008)]
    def ring(offset, depth):
        a, b = width*.5+offset, height*.5+offset
        path = fleet.rounded(cx-a, cz-b, cx+a, cz+b, radius+offset, 8)
        loop = []
        for j, ((x,z),(u,v)) in enumerate(zip(path, path[1:]+path[:1])):
            count = ceil((width if j == 8 or j == 26 else height)/.115) if j%9 == 8 else 1
            for i in range(count):
                xx, zz = x+(u-x)*i/count, z+(v-z)*i/count
                loop.append((xx, side*(half_beam(xx,zz)+depth), zz))
        return loop+[loop[0]]
    # Outside-to-inside rings, CCW in XZ. Blender mirrors the body Y axis.
    mesh.grid([ring(*p) for p in section], 'Topsides', flip=side > 0,
              slot_fn=lambda i,j: 'Topsides' if i < 8 else 'BlackPlastic')


def rubbing_strake(fleet, mesh, side, stations, beam, sheer, drop, slot='Topsides'):
    """Swept GRP land under a cove stripe, with a half-round stainless wear strip.

    Give the sweep the same stations as the shell. Feather both ends back
    against the mould instead of leaving a square cap standing off the hull.
    """
    section = [(-.005, -.031), (.009, -.031), (.014, -.029), (.019, -.025)]
    section += arc(.019, -.015, .010, -90, 90, 8)[1:]
    section += [(.019, .005), (.017, .010), (.012, .014), (.006, .016), (-.005, .016)]
    rows = []
    for x in stations:
        z = sheer(x) - drop
        t = min(1, (x-stations[0])/.12, (stations[-1]-x)/.17)
        scale = .10 + .90*t*t*(3-2*t)
        rows.append([(x, side*(beam(x,z+dz*scale)+out*scale), z+dz*scale) for out,dz in section])
    mesh.grid(rows, slot, flip=side < 0, slot_fn=lambda i,j: 'Stainless' if 3 <= j < 11 else slot)
    for row, sign in zip((rows[0], rows[-1]), (-1,1)):
        fleet.oface(mesh, row, slot, (sign, 0, 0))
