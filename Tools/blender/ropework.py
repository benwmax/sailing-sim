"""Double braid in body-frame metres. Uses the fleet Rope entry in PackFit.

UV0 follows the cover just like FRigLine. UV1.x belongs to pack_slots; its
spare V carries a constant look per face. No extra material slot per colour.
"""
from math import cos, sin, pi, ceil, floor, atan2, acos
import json
from pathlib import Path
from mathutils import Vector

LOOKS = {c['name']: i for i, c in enumerate(json.loads(
    (Path(__file__).resolve().parents[2]/'Inputs/rope/colourways.json').read_text())['colourways'])}
SHEET = 'ocean_silver_fleck'
MAIN = 'white_red_fleck'
BLUE = 'white_blue_fleck'
RED = 'red_white_fleck'
STROP = 'slate_silver_mix'
TAU = 2*pi


def fair(points, steps=4):
    """Chord-scaled Hermite corners keep a short turn next to a long lead."""
    p = list(map(Vector, points))
    edges = [b-a for a,b in zip(p,p[1:])]
    slopes = [edges[0]] + [(a.normalized()+b.normalized()).normalized()*min(a.length,b.length)
                           for a,b in zip(edges,edges[1:])] + [edges[-1]]
    out = [p[0]]
    for a,b,u,v in zip(p,p[1:],slopes,slopes[1:]):
        for i in range(1,steps+1):
            t = i/steps
            out.append(a.lerp(b,t*t*(3-2*t)) + t*(1-t)*((1-t)*u-t*v))
    return out


def braid(mesh, path, diameter, look, sides=12, radii=None, phase=0.0, seal=False):
    """Rotation-minimising frame. Split the UV seam, never the tube.
    radii optionally supplies one radius per station for a tapered bury.
    Returns the end phase for a continuation on another recorded part.
    """
    tag = LOOKS[look]+2
    p = list(map(Vector,path))
    edges = [b-a for a,b in zip(p,p[1:])]
    if min(e.length for e in edges) < .00003 or tag>17:
        raise ValueError('Degenerate line or invalid palette entry')
    along = [e.normalized() for e in edges]
    tangent = [along[0]] + [(a+b).normalized() for a,b in zip(along,along[1:])] + [along[-1]]
    layers = mesh.bm.loops.layers.uv
    uv = layers.get('UVMap') or layers.new('UVMap')
    pack = layers.get('Pack') or layers.new('Pack')
    u = tangent[0].orthogonal().normalized()
    arc = phase
    for i,(centre,t) in enumerate(zip(p,tangent)):
        if i:
            u = tangent[i-1].rotation_difference(t) @ u
        v = t.cross(u)
        r = radii[i] if radii is not None else diameter*.5
        row = [centre+r*(u*cos(TAU*k/sides)+v*sin(TAU*k/sides)) for k in range(sides)]
        if i:
            start = arc
            arc += edges[i-1].length/(5*diameter)
            # Keep the carrier detail on long coils with half precision UVs.
            # Only split at a ring, shifting both ends by whole repeats.
            offset = 2*floor(start*.5)
            u0,u1 = start-offset,arc-offset
            for k in range(sides):
                j = (k+1)%sides
                face = mesh.face([last[k],row[k],row[j],last[j]],'Rope')
                if face is None:
                    raise ValueError('Folded rope at '+str(centre))
                for loop,coord in zip(face.loops,[(u0,k/sides),(u1,k/sides),(u1,(k+1)/sides),(u0,(k+1)/sides)]):
                    loop[uv].uv = coord
                    loop[pack].uv = (0,tag)
        last = row
    if seal:
        # In the reflected Blender frame, reverse the end ring for the outboard face.
        mesh.face(last[::-1],'BlackPlastic')
    return arc


def drum_radius(scale, diameter, height):
    # The loaded cover flattens slightly on the drum.
    return .098*scale-(height-.070*scale)*(.004/.130)+diameter*.485


def entry_angle(base, lead, scale, diameter):
    """External tangent from a sheet car to an upright Winch70."""
    delta = lead-base
    r = drum_radius(scale,diameter,.078*scale)
    return atan2(delta.y,delta.x)+acos(r/delta.xy.length)


def tail_curve(start, end, depart, arrive, steps=28):
    """Cubic from the jaw to the keeper with a tangent at each end."""
    a,b = start+depart,end-arrive
    return [(1-t)**3*start + 3*t*(1-t)**2*a + 3*t*t*(1-t)*b + t**3*end
            for t in (i/steps for i in range(steps+1))]


def winch70(base,axis,x,scale,diameter,start,release,turns):
    """Clockwise around the shared Winch70. The drum tapers 98 to 94 mm.
    Climb clear of its flared lip before dropping into the self-tailer at
    240 mm. The stripper arm belongs just beyond the release tangent.
    """
    y = axis.cross(x)
    def point(t,h,r):
        return base+axis*h+(x*cos(t)+y*sin(t))*r
    dz = diameter*1.048
    end = start+turns*TAU
    z0 = .078*scale
    path = []
    for i in range(48*turns+1):
        z = z0+dz*i/48
        path.append(point(start+TAU*i/48,z,drum_radius(scale,diameter,z)))
    # Exit the last lay progressively; get outside the lower jaw before rising.
    for da,h,r in ((.14,.003,0),(.29,.008,.001),(.44,.018,.003),(.59,.030,.009),
                   (.75,.043,.019),(.93,.058,.027),(1.09,.074,.031),
                   (1.25,.086,.031),(1.4,.093,.026),(1.57,.095,.022)):
        path.append(point(end+da,z+(.24*scale-z)*h/.095,drum_radius(scale,diameter,z)+r*scale))
    jaw = .122*scale+diameter*.16
    length = (release-start-1.57)%TAU
    steps = ceil(length*9)
    for i in range(1,steps+1):
        path.append(point(end+1.57+length*i/steps,.240*scale,jaw))
    return path


def hank(top,across,out,down,d,width,drop,turns):
    """A single hanging coil. Successive bights stack on the keeper,
    fan out below the neck and hang to slightly different depths."""
    path = []
    for i in range(turns*48+1):
        q = i/48
        a = q*TAU
        depth = .5*(1-cos(a))
        x = (.5*width+.19*d*q)*sin(a)*(.58+.72*depth)
        x += d*.63*sin(q*1.18)*depth
        h = (drop-.63*d*q)*depth
        path.append(top+across*x+out*d*(1.10*q+.60*sin(a)*depth+.20*depth*sin(q))+down*h)
    return path


def whipping(mesh,at,axis,radius,look=STROP,turns=9):
    """Close-laid waxed twine, centred on at."""
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    pitch = radius*.19
    path = [at+axis*pitch*(i/18-turns*.5)+radius*(u*cos(TAU*i/18)+v*sin(TAU*i/18))
            for i in range(18*turns+1)]
    braid(mesh,path,pitch*1.03,look,6)


def stopper(mesh,lead,across,out,down,d,look,phase=0.0):
    """Figure eight. Pass in front of the standing part, behind it, then
    through the original bight. The short whipped end hangs clear."""
    points = [(0,0,0),(0,0,2.3),(.2,0,4.5),(1,0,5.35),(2.35,0,5.18),
              (2.85,0,4),(2.55,.22,2.94),(1.4,.85,2.38),(-.12,1.12,2.04),
              (-1.08,.28,1.84),(-.78,-.8,1.85),(.08,-1.10,2.15),
              (1.42,-1.16,3.07),(1.46,-.60,3.75),(1.43,.66,3.82),
              (1.38,1.27,4.4),(1.25,1.43,5.46),(.94,1.58,7.9)]
    top = lead[-1]
    path = lead[:-1]+fair([top+d*(x*across+y*out+z*down) for x,y,z in points],6)
    braid(mesh,path,d,look,phase=phase,seal=True)
    axis = (path[-1]-path[-2]).normalized()
    whipping(mesh,path[-1]-.65*d*axis,axis,d*.5,BLUE,8)


def eye_splice(mesh,centre,across,up,r,d,look):
    """A covered eye around a sheave, two seized legs and a tapered bury.
    Return the tangent where the standing part continues as live line."""
    left = centre-r*across
    # Stay on the groove until the returning leg can leave tangentially.
    # A chord straight to the throat would pass through the sheave.
    eye = [left+1.40*r*up]
    eye += [centre+r*(-cos(a)*across-sin(a)*up) for a in
            [(pi+1.20)*i/36 for i in range(37)]]
    eye += fair([eye[-1],left+1.52*d*across+1.23*r*up,
                 left+1.08*d*across+1.37*r*up,left+.87*d*across+1.54*r*up,
                 left+.58*d*across+1.78*r*up,left+.12*d*across+1.94*r*up])[1:]
    braid(mesh,eye,d,look)
    buried = [left+r*h*up for h in (1.40,1.60,1.82,1.97,2.18,2.39,2.60)]
    braid(mesh,buried,d,look,radii=[d*f for f in (.50,.54,.61,.64,.59,.54,.50)])
    whipping(mesh,left+1.98*r*up,up,.634*d,STROP,7)
    whipping(mesh,left+2.19*r*up,up,.59*d,RED,3)
    return buried[-1]
