"""Shared marine glazing. Body coordinates in metres, positive depth faces outside."""
from math import ceil, sqrt
from mathutils import Vector as V
from rig_hardware import Fittings, STEEL, ALLOY, BLACK, RUBBER, Z

SCREEN, CABIN, HULL, ROOF = range(4)


def pane(f, mesh, points, outward, kind, uv):
    """One optical surface, even on thick laminates. Keep the pane class in UV1.v."""
    uv0 = mesh.bm.loops.layers.uv.get('UVMap') or mesh.bm.loops.layers.uv.new('UVMap')
    pack = mesh.bm.loops.layers.uv.get('Pack') or mesh.bm.loops.layers.uv.new('Pack')
    face = f.oface(mesh, points, 'Glazing', outward)
    if face is None:
        raise ValueError('Collapsed glazing panel')
    for loop in face.loops:
        x,y,z = loop.vert.co
        loop[uv0].uv = uv(x,-y,z)
        loop[pack].uv = (0,2+kind)


def soften(quad,r):
    """Tangent rounded corners on a raked trapezoid."""
    pts=list(map(V,quad))
    for i,p in enumerate(pts):
        a=p+r*(pts[i-1]-p).normalized()
        b=p+r*(pts[(i+1)%4]-p).normalized()
        for step in range(7):
            t=step/6
            yield a.lerp(p,t).lerp(p.lerp(b,t),t)


def frame(mesh, outline, outward, profile):
    """Sweep a stepped section round a closed aperture, mitering straight corners.

    Each row is (outward offset, height above glass, material to next row), mm.
    Project each ring into the actual tangent plane of the edge.
    """
    n = V(outward).normalized()
    path = list(map(V,outline))
    area = sum((a.cross(b) for a,b in zip(path,path[1:]+path[:1])), V((0,0,0)))
    if area.dot(n)<0: path.reverse()
    rows=[]
    for i,p in enumerate(path):
        a,b=(p-path[i-1]).normalized(), (path[(i+1)%len(path)]-p).normalized()
        right=(a.cross(n).normalized()+b.cross(n).normalized())*.5
        right/=max(.15,right.length_squared)
        face=right.cross((a+b).normalized()).normalized()
        row=[p+.001*(x*right+z*face) for x,z,_ in profile]
        rows.append(row+[row[0]])
    mesh.grid(rows+[rows[0]],BLACK,flip=True,slot_fn=lambda i,j: profile[j][2])


# Extruded aluminium seat, EPDM weather lip, compression strip and inside trim.
PORT = [(-16,-10,RUBBER),(-9,-28,BLACK),(13,-28,ALLOY),(18,-24,ALLOY),(18,3,BLACK),
        (16,7,BLACK),(13,9,BLACK),(-3,9,BLACK),(-5,8,RUBBER),(-6,6,RUBBER),
        (-10,6,RUBBER),(-13,4,RUBBER),(-15,1,RUBBER)]
SHIELD = [(-24,-25,'Deck'),(-20,-39,'Deck'),(-15,-43,'Deck'),(23,-43,'Deck'),
          (28,-38,'Deck'),(28,-8,ALLOY),(25,4,BLACK),(22,9,BLACK),(19,11,BLACK),
          (5,11,BLACK),(2,10,ALLOY),(1,8,RUBBER),(-12,9,RUBBER),(-15,7,RUBBER),
          (-18,1,RUBBER),(-18,-8,RUBBER),(-22,-10,'Deck')]
HATCH = [(-19,-12,BLACK),(-16,-24,ALLOY),(18,-24,ALLOY),(23,-21,ALLOY),(23,-8,ALLOY),
         (21,-6,ALLOY),(16,-6,RUBBER),(15,-3,BLACK),(15,4,BLACK),(13,7,BLACK),
         (10,8,BLACK),(-4,8,RUBBER),(-7,5,RUBBER),(-13,5,RUBBER),(-16,3,RUBBER),(-18,0,RUBBER)]
VENT = [(-12,-14,BLACK),(12,-14,BLACK),(15,-10,ALLOY),(15,3,ALLOY),(12,6,BLACK),
        (9,7,BLACK),(-4,7,RUBBER),(-7,5,RUBBER),(-10,1,RUBBER)]


def bar(f,mesh,a,b,normal,width,height,slot):
    """Chamfered rail with the wide face parallel to a local pane."""
    a,b=V(a),V(b)
    axis=(b-a).normalized()
    u=axis.cross(V(normal)).normalized()
    n=u.cross(axis)
    x,y=width*.5,height*.5
    section=f.rounded(-x,-y,x,y,.48*min(x,y),3)
    rings=[[p+i*u+j*n for i,j in section] for p in (a,b)]
    mesh.grid([row+[row[0]] for row in rings],slot,flip=True)
    for row,sign in zip(rings,(-1,1)):
        f.oface(mesh,row,slot,axis*sign)


# The player and the Gallery use identical parts. Dimensions match HR69Wipers.h.
def wiper_link(f,mesh,foot=V((0,0,0)),end=V((0,0,-.48)),n=V((1,0,0))):
    """One rigid link between the upper drive shaft and the blade saddle."""
    k=Fittings(f,mesh)
    a,b=foot+.039*n,end+.038*n
    bar(f,mesh,a,b,n,.011,.009,BLACK)
    for p in (a,b):
        k.turn(p,n,[(-.007,.009),(.006,.009),(.008,.008),(.008,0)],BLACK,14)
        k.bolt(p+.008*n,n,.004,True)


def wiper_blade(f,mesh,joint=V((0,0,0)),up=Z,side=V((0,1,0)),n=V((1,0,0))):
    """The carrier translates without rotating as the two parallel links swing."""
    k=Fittings(f,mesh)
    bar(f,mesh,joint-.029*side+.033*n,joint+.029*side+.033*n,n,.029,.013,BLACK)
    k.turn(joint,n,[(.012,.011),(.023,.015),(.035,.015),(.035,0)],BLACK,16)
    for sign in (-1,1):
        bar(f,mesh,joint+.023*n,joint+sign*.152*up+.012*n,n,.014,.009,BLACK)
        k.bush(joint+sign*.152*up+.013*n,side,.006,.002,.021,STEEL,14)
    for offset,width,depth,slot in ((.003,.003,.006,RUBBER),(.007,.012,.004,ALLOY),(.011,.011,.006,BLACK)):
        bar(f,mesh,joint-.344*up+offset*n,joint+.344*up+offset*n,n,width,depth,slot)


def wiper(f,mesh,base,top,side,mounts=True,links=True):
    """The hull carries only the shafts. Gallery assemblies show the parked linkage."""
    k=Fittings(f,mesh)
    up=(top-base).normalized()
    n=side.cross(up)
    if n.x<0: n=-n
    pivot=base+.915*up+.35*side
    joint=pivot+.310*side-sqrt(.48**2-.31**2)*up
    for sign in (-1,1):
        foot=pivot+sign*.017*side
        if mounts:
            k.turn(foot,n,[(-.026,0),(-.026,.017),(.012,.017),(.016,.015),(.016,0)],RUBBER,20)
            k.bush(foot+.021*n,n,.015,.007,.012,STEEL,20)
            k.turn(foot,n,[(.021,.008),(.043,.008),(.043,0)],ALLOY,14)
        if links:
            wiper_link(f,mesh,foot,joint+sign*.017*side,n)
    if links:
        wiper_blade(f,mesh,joint,up,side,n)


def opening_port(f,mesh,path,normal):
    """Top-hung vent insert with a separate inner compression ring and two locking dogs."""
    k=Fittings(f,mesh)
    n=V(normal).normalized()
    u=n.cross(Z).normalized()
    v=u.cross(n).normalized()
    frame(mesh,path,n,VENT)
    mid=sum(map(V,path),V((0,0,0)))/len(path)
    radius=max((V(p)-mid).dot(v) for p in path)
    for s in (-1,1):
        foot=mid+s*.123*u+radius*v
        for j in (-1,0,1):
            k.bush(foot+j*.029*u+.010*n,u,.012,.004,.027,BLACK if j else ALLOY,16)
        k.turn(foot+.01*n,u,[(-.046,0),(-.046,.004),(.046,.004),(.046,0)],STEEL,12)
        p=mid+s*.123*u-(radius-.011)*v
        k.turn(p,n,[(-.038,0),(-.038,.014),(-.028,.018),(.007,.018),(.010,.014),(.010,0)],BLACK,20)
        k.bolt(p+.010*n,n,.005,True)
        bar(f,mesh,p-.033*n,p-.053*n-s*.064*u,n,.023,.014,BLACK)
        k.turn(p-.041*n,n,[(0,.009),(.004,.009),(.004,0)],STEEL,16)


def shield(f,mesh,glass,quad,normal,wiped=False):
    """Glazed windscreen bay with a pale inside extrusion and dark outside cap."""
    left,top_left,top_right,right=map(V,quad)
    width=(right-left).length
    height=(top_left-left).length
    def point(u,v):
        return left.lerp(top_left,v).lerp(right.lerp(top_right,v),u)
    # Split a raked compound pane into narrow strips to follow the molded sill.
    count=max(3, ceil(width/.28))
    for i in range(count):
        a,b=i/count,(i+1)/count
        q=[point(a,0),point(b,0),point(b,1),point(a,1)]
        coord=[(a,0),(b,0),(b,1),(a,1)]
        def address(x,y,z):
            # The wiped pane needs physical coordinates across its taper. Encode
            # metres from sill centre, using a reserved U range and FBX's V flip.
            if wiped:
                return (3+y,1-(V((x,y,z))-left).dot((point(.5,1)-point(.5,0)).normalized()))
            return coord[min(range(4), key=lambda j:(q[j]-V((x,y,z))).length_squared)]
        pane(f,glass,q,normal,SCREEN,address)
    # Set both jambs inside the opening. Adjacent frames meet on the post.
    inset=.029/width
    edge=[point(x/width,y/height) for x,y in f.rounded(inset*width,0,width*(1-inset),height,.054,8)]
    frame(mesh,edge,normal,SHIELD)
    k=Fittings(f,mesh)
    for u in (0,1):
        for v in (.09,.91):
            centre=point(abs(u-inset),v)
            axis=(point(1,v)-point(0,v)).cross(point(u,1)-point(u,0)).normalized()
            if axis.dot(normal)<0: axis=-axis
            # Flush stainless fastener and a recessed hex socket.
            k.turn(centre,axis,[(.009,.0045),(.012,.0045),(.013,.0038),(.013,.002)],STEEL,12)
            k.turn(centre,axis,[(.013,.0022),(.011,0)],BLACK,6)


def slider(f,mesh,outline,rim):
    """Recessed smoke panel with runners, inner trim and a bridge pull."""
    k=Fittings(f,mesh)
    frame(mesh,[rim(x,y,3.6) for x,y in outline],Z,HATCH)
    k.line([rim(x,y,3.497) for x,y in outline],.016,'Deck',10,True)
    for a,b in zip(outline,outline[1:]+outline[:1]):
        mesh.face([rim(*p,z) for p,z in ((a,3.492),(a,3.588),(b,3.588),(b,3.492))],BLACK)
    left,right=min(p[0] for p in outline),max(p[0] for p in outline)
    for s in (-1,1):
        y=s*(max(p[1] for p in outline)+.033)
        bar(f,mesh,rim(left-.18,y,3.606),rim(right,y,3.606),Z,.018,.013,ALLOY)
        bar(f,mesh,rim(left-.18,y,3.612),rim(right,y,3.612),Z,.006,.004,BLACK)
        for x in (left-.161,left+.25,right-.023):
            k.bolt(rim(x,y,3.614),Z,.0035,True)
        p=V(rim(left+.056,.073*s,3.6))
        k.turn(p,Z,[(-.018,.017),(.002,.017),(.009,.015),(.012,.009),(.012,0)],BLACK,20)
        k.bolt(p+.011*Z,Z,.005,True)
        k.bush(p-.023*Z,Z,.012,.004,.030,ALLOY,18)
    bar(f,mesh,rim(left+.056,-.089,3.559),rim(left+.056,.089,3.559),Z,.022,.016,BLACK)


def opening_hardware(f,mesh,quad,normal,stay=False):
    """A pair of top hinges, inset fasteners and lever dogs for a raked light."""
    k=Fittings(f,mesh)
    a,b,c,d=map(V,quad)
    n=V(normal).normalized()
    across=(b-a).normalized()
    up=n.cross(across).normalized()
    def stud(p,axis):
        k.turn(p,axis,[(-.003,.005),(.001,.005),(.002,.004),(.002,.002)],STEEL,12)
        k.turn(p,axis,[(.002,.002),(.0008,0)],BLACK,6)
    for s in (-1,1):
        t=.5+.31*s
        at=d.lerp(c,t)
        hinge=at+.021*n
        for j in (-1,0,1):
            k.bush(hinge+j*.026*across,across,.012,.004,.025,ALLOY if j else BLACK,12)
        for v in (-1,1):
            centre=at+v*.026*up+.013*n
            bar(f,mesh,centre-.024*up,centre+.024*up,n,.067,.009,ALLOY)
            for u in (-1,1):
                stud(centre+.005*n+.021*u*across+.011*v*up,n)
        foot=a.lerp(b,t)+.051*up
        k.turn(foot,n,[(-.046,.011),(-.009,.012),(-.006,.023),(.008,.023),(.012,.019),(.012,0)],BLACK,20)
        k.bush(foot+.012*n,n,.019,.006,.005,STEEL,20)
        stud(foot+.015*n,n)
        grip=foot-.048*n
        k.turn(grip,n,[(-.006,0),(-.006,.016),(.014,.016),(.015,.011)],ALLOY,14)
        bar(f,mesh,grip,grip-.077*s*across-.018*n,n,.021,.014,BLACK)
        if stay:
            # Articulated inside stay with a sleeve, a polished piston and two eyes.
            head=d.lerp(c,.5+.46*s)-.067*up-.049*n
            toe=b.lerp(a,.5-.422*s)+.52*up-.049*n
            for p in (head,toe):
                k.turn(p,n,[(-.009,0),(-.009,.013),(.026,.013),(.028,.022),(.050,.022),(.050,0)],BLACK,16)
                stud(p-.009*n,-n)
            k.line([head,head.lerp(toe,.57)],.011,BLACK,12)
            k.line([head.lerp(toe,.55),toe],.0065,STEEL,12)
            k.bush(head.lerp(toe,.56),head-toe,.013,.006,.021,ALLOY,14)
