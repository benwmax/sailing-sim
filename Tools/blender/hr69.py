"""Frers 1396. Hull sections in metres from BoatExport, joinery from HR69Layout.inl.
Called by build_fleet.py. See docs/hr69 for the plans, photo key and reconstruction notes.
"""
from bisect import bisect_left
from math import ceil, cos, sin, pi, atan2
from pathlib import Path
import re
import json
import boat_packs

from mathutils import Vector

STEEL, DARK, GRP, TEAK = 'Stainless', 'BlackPlastic', 'Deck', 'Teak'
OAK, EDGE, FABRIC, IVORY, INK, WHITE = 'Oak', 'Edge', 'Slate', 'Linen', 'Marine', 'Porcelain'
GLASS = 'Glazing'
LAYOUT = Path(__file__).resolve().parents[2] / 'Source/SailingSim/Public/HR69Layout.inl'


def between(a, b, n):
    return [a + (b-a)*i/n for i in range(n+1)]


def mix(a, b, t):
    return a + (b-a)*t


def sample(points, u):
    j = min(max(bisect_left(points, (u,)), 1), len(points)-1)
    a, b = points[j-1], points[j]
    return mix(a[1], b[1], max(0, min((u-a[0]) / max(b[0]-a[0], 1e-8), 1)))


class Yacht:
    def __init__(self, fleet):
        self.f = fleet
        self.h = fleet.hull
        self.g = fleet.Mesh('SM_HR69_Glass')
        self.m = fleet.Mesh('SM_HR69_Interior')
        cabin = list(json.loads(Path(__file__).with_name('hr69_cabin.json').read_text()))
        boat_packs.PACKS['HR69Cabin'] = cabin
        fleet.SLOTS.extend(cabin+[GLASS])
        self.sections = fleet.CFG['sections']
        self.xs = [x for x, _ in self.sections]
        self.sheer = [(x, row[-1][1]) for x, row in self.sections]
        self.breadth = [(x, row[-1][0]) for x, row in self.sections]

    def section(self, x):
        i = min(max(1, bisect_left(self.xs, x)), len(self.xs)-1)
        a, b = self.sections[i-1], self.sections[i]
        t = (x-a[0]) / (b[0]-a[0])
        return [(mix(l[1], r[1], t), mix(l[0], r[0], t)) for l, r in zip(a[1], b[1])]

    def z(self, x):
        return sample(self.sheer, x)

    def w(self, x):
        return sample(self.breadth, x)

    def soft(self, mesh, pos, dims, slot, radius=.025, bevel=.008, yaw=0, lean=0):
        """Joinery with rolled corners. Multiple bevel rings also give the cushions their piping."""
        x, y, z = pos
        a, b, h = [d/2 for d in dims]
        r = min(a*.98, b*.98, radius)
        e = min(bevel, r*.95, h*.97)
        loops = []
        for dz, inset in [(-h,e), (-h+.29*e,.29*e), (-h+e,0), (h-e,0), (h-.29*e,.29*e), (h,e)]:
            xy = self.f.rounded(-a+inset, -b+inset, a-inset, b-inset, r-inset, 4)
            loop = [(x+u*cos(yaw)-v*sin(yaw), y+u*sin(yaw)+v*cos(yaw)+lean*dz, z+dz) for u, v in xy]
            loops.append(loop+[loop[0]])
        mesh.grid(loops, slot)
        for i, up in [(0,-1), (-1,1)]:
            self.f.oface(mesh, loops[i][:-1], slot, (0,0,up))

    def outline(self, m, pos, dims, slot, gauge=.005, r=.035):
        x,y,z = pos
        a,b = dims
        lo,hi=y-b/2,y+b/2
        if m is self.m and z<1 and max(abs(lo),abs(hi))>1.3:
            # Fit the entire piping/LED run before sweeping it. Clipping a tube
            # after the sweep collapses its cross-section against the hull.
            width=min(sample(self.section(u),z-gauge) for u in (x-a/2-gauge,x+a/2+gauge))-.031-gauge
            lo,hi=max(lo,-width),min(hi,width)
            r=min(r,(hi-lo)*.49)
        path = [(u,v,z) for u,v in self.f.rounded(x-a/2,lo,x+a/2,hi,r)]
        self.f.tube(m, path+[path[0]], gauge, slot, 6, False)

    def shell(self):
        h, f = self.h, self.f
        # Preserve every immersed station. Insert longitudinal seams at the boot stripes,
        # stainless rubbing strip, cove band and the four pairs of real window apertures.
        ports = [(-7.73,.94), (-1.15,1.80), (2.34,1.11), (5.58,1.03)]
        xs = sorted(set(self.xs + [-9.96,-9.78] + [x+s*w/2 for x,w in ports for s in (-1,1)]))
        rows = []
        for x in xs:
            sec = self.section(x)
            bottom, top = sec[0][0], sec[-1][0]
            # A fixed row count keeps the turn of the bilge continuous.
            zs = [mix(bottom, max(bottom,0), (i/20)**1.65) for i in range(20)]
            zs += [0,.084,.117,.22,.25,.32,.52,.73,.83,1.03,1.23,1.32,top-.36,top-.31,top-.105,top]
            rows.append([(x,sample(sec,max(bottom,z)),max(bottom,z)) for z in zs])
        for s in (-1,1):
            for l,r in zip(rows, rows[1:]):
                x = (l[0][0]+r[0][0])/2
                port = any(abs(x-c) < w/2 for c,w in ports)
                for j in range(len(l)-1):
                    points = [(u,v*s,z) for u,v,z in [l[j],r[j],r[j+1],l[j+1]]]
                    slot = {20:'Bootstripe',22:'Bootstripe',24:'Bootstripe',33:'CoveStripe'}.get(j, 'Antifouling' if j < 20 else 'Topsides')
                    if j==33 and x < -9.78:
                        if x > -9.96:
                            f.oface(h,points[1:],slot,(0,s,0))
                            points = [points[0],points[1],points[3]]
                        slot='Topsides'
                    if port and j in (28,29):
                        f.oface(self.g,points,GLASS,(0,s,0))
                    else:
                        f.oface(h,points,slot,(0,s,-.1))
                        if -8.65 < x < 6.75 and 16 <= j < 35:
                            f.oface(self.m,[(a,b-s*.035,c) for a,b,c in points],OAK if j < 28 else IVORY,(0,-s,0))
            for cx,width in ports:
                frame = f.rounded(cx-width/2,.83,cx+width/2,1.23,.034)
                for inside in (False,True):
                    path = [(x,s*(sample(self.section(x),z)+(-.045 if inside else .003)),z) for x,z in frame]
                    f.tube(self.m if inside else h, path+[path[0]], .028, EDGE if inside else DARK, 8,False)
                # Splayed reveal across the thickness of the shell.
                for a,b in zip(frame,frame[1:]+frame[:1]):
                    h.face([(x,s*(sample(self.section(x),z)+d),z) for (x,z),d in [(a,0),(b,0),(b,-.05),(a,-.05)]],DARK)
            f.tube(h,[(x,s*self.w(x),self.z(x)-.065) for x in xs], .022,STEEL,8)
        for row,sign in [(rows[-1],1)]:
            for a,b in zip(row,row[1:]):
                f.oface(h,[(x,y*s,z) for (x,y,z),s in [(a,-1),(a,1),(b,1),(b,-1)]],'Topsides',(sign,0,0))

    def deck(self):
        f,h = self.f,self.h
        # Planks laid around the coachroof with visible caulking and flush skylights.
        hatches = [(1.99,.91,.57,.54),(3.64,.84,.45,.31),(5.00,0,.52,.58),(5.61,0,.52,.58)]
        xs = sorted(set(self.xs+[-8.42,.95]+[x+q*l/2 for x,y,l,w in hatches for q in (-1,1)]))
        for s in (-1,1):
            for a,b in zip(xs,xs[1:]):
                x = (a+b)/2
                inner = 1.92 if -8.42 < x < .95 else 0
                gaps = [(y-w/2,y+w/2) for cx,y,l,w in hatches if abs(cx-x)<l/2]
                ys = sorted(set([inner,3]+[y for i in range(1,36) for y in (i*.085,i*.085+.005) if y>inner]+
                                [v for g in gaps for v in g if v>inner]))
                for c,d in zip(ys,ys[1:]):
                    if c >= max(self.w(a),self.w(b)): break
                    pane = any(lo <= (c+d)/2 <= hi for lo,hi in gaps)
                    slot = GLASS if pane else (DARK if int((c+d)/2/.085) and (c+d)/2%.085<.005 else TEAK)
                    f.oface(self.g if pane else h, [(u,s*min(v,self.w(u)),self.z(u)) for u,v in [(a,c),(b,c),(b,d),(a,d)]],slot,(0,0,1))
                    if not pane and -8.6 < x < 6.7:
                        f.oface(self.m,[(u,s*min(v,self.w(u)),self.z(u)-.028) for u,v in [(a,c),(b,c),(b,d),(a,d)]],IVORY,(0,0,-1))
            f.bar(h,[(x,s*(self.w(x)-.041),self.z(x)+.024) for x in xs],[(.085,.063)]*len(xs),TEAK)
            for x,y,l,w in hatches:
                if not y and s<0: continue
                self.outline(h,(x,y*s,self.z(x)+.006),(l,w),DARK,.022)
                for v in (-.12,.12):
                    f.box(h,(x-l/2,s*y+v,self.z(x)+.021),(.063,.054,.018),STEEL)
            for x,y,l,w in [(-9.55,.54,.79,.83),(-9.62,2.15,.98,.48),(7.55,.34,.82,.6)]:
                self.outline(h,(x,y*s,self.z(x)+.009),(l,w),DARK,.007)
                f.lathe(h,x-l*.38,y*s,[(.032,self.z(x)+.001),(.032,self.z(x)+.016),(0,self.z(x)+.016)],STEEL)
            # Gates, sockets, double lifelines and rigid pushpit/pulpit.
            rails = [-9.64,-8.18,-6.12,-4.12,-3.14,-1.05,.94,3,5.09,7.10,8.70,9.68]
            points = [(x,s*(self.w(x)-.105),self.z(x)) for x in rails]
            for x,y,z in points:
                f.kit_part('Stanchion',x,y,z,height=.735)
            for dz in (.375,.735):
                pp = [(x,y,z+dz) for x,y,z in points]
                f.tube(h,pp[:-1],.0055,STEEL,6)
            for x in (-10.1,-9.39,-3.56,8.82):
                f.cleat(x,s*(self.w(x)-.22),self.z(x),atan2(s*(self.w(x+.1)-self.w(x-.1)),.2),.25)
            f.socket('Backstay_'+('S' if s>0 else 'P'),(-10.28,s*2.14,self.z(-10.28)+.08))
            f.tube(h,[(-10.28,s*2.14,self.z(-10.28)),(-10.22,s*2.13,self.z(-10.28)+.18)],.039,STEEL)
        self.outline(h,(-10.51,0,self.z(-10.51)+.008),(.56,3.11),DARK,.009)
        self.stern()
        self.foredeck()

    def stern(self):
        """The swim ladder is stowed inside the flush garage door when sailing."""
        import bpy
        f,h=self.f,self.h
        x=-10.96
        # Split the transom across the centreline to carry the camber of the door.
        sec=self.section(x)
        levels=sorted([sec[0][0]]+between(.265,self.z(x),33))
        for a,b in zip(levels,levels[1:]):
            for t,u in zip(between(-1,1,30),between(-1,1,30)[1:]):
                f.oface(h,[(x,v*sample(sec,z),z) for z,v in [(a,t),(b,t),(b,u),(a,u)]],'Topsides',(-1,0,0))
        outline=f.rounded(-1.50,.50,1.50,1.65,.063,7)
        # Draw the reveal in narrow strips so it follows the curvature in plan.
        path=[]
        for a,b in zip(outline,outline[1:]+outline[:1]):
            n=max(1,ceil((Vector(a)-Vector(b)).length/.07))
            path.extend([(x-.005,mix(a[0],b[0],t),mix(a[1],b[1],t)) for t in between(0,1,n)[:-1]])
        f.tube(h,path+[path[0]],.008,'Rubber',8,False)
        for s in (-1,1):
            for y in (.59,1.16):
                f.box(h,(x-.011,s*y,.517),(.023,.165,.036),STEEL)
            self.soft(h,(x-.013,s*.644,1.774),(.026,.092,.049),STEEL,.011)
            f.tube(h,[(x-.02,s*.644,1.774),(x-.032,s*.644,1.774)],.016,GRP)
            f.tube(h,[(-10.51,s*1.52,1.90),(-10.51,s*1.52,2.61),(-10.50,s*1.58,2.667),
                      (-10.48,s*2.23,2.667),(-10.43,s*2.39,2.667),(-10.28,s*2.47,2.667),(-9.64,s*2.49,2.66)],.018,STEEL)
            f.tube(h,[(-10.51,s*1.52,2.29),(-10.48,s*2.23,2.29),(-10.43,s*2.39,2.29),
                      (-10.28,s*2.47,2.29),(-9.64,s*2.49,2.30)],.014,STEEL)
            for y in (1.52,2.30):
                f.lathe(h,-10.51,s*y,[(.048,1.90),(.048,1.93),(.025,1.943),(.021,1.992)],STEEL)
            f.tube(h,[(-10.51,s*2.30,1.925),(-10.475,s*2.30,2.667)],.018,STEEL)
            for dz in (.375,.735):
                f.tube(h,[(-10.51,s*1.52,1.932+dz),(-10.51,0,1.90+dz)],.005,STEEL,8)
                f.tube(h,[(-10.51,s*1.45,1.93+dz),(-10.51,s*1.28,1.927+dz)],.012,STEEL)
            # Hydraulic tensioners aligned to the real backstay sockets.
            origin=Vector((-10.28,2.14*s,self.z(-10.28)+.08))
            line=(Vector((.936,0,31.32))-origin).normalized()
            for a,b,r,mat in [(0,.23,.018,STEEL),(.23,.30,.032,DARK),(.30,.87,.04,'Aluminium'),(.87,.94,.043,DARK),(.94,1.23,.014,STEEL)]:
                f.tube(h,[origin+line*a,origin+line*b],r,mat,16)
            f.kit_part('Padeye',-10.28,s*2.14,self.z(-10.28))
        f.bar(h,[(x+.047,v,self.z(x)+.01) for v in between(-2.58,2.58,46)],[(.094,.041)]*47,TEAK)
        # Blender's built-in lettering is triangulated into the gelcoat band pack.
        font=bpy.data.curves.new('Transom legend','FONT')
        font.body='Ocean Cruiser 69'   # the game's name for her, never the builder's
        font.align_x='CENTER'
        font.align_y='CENTER'
        font.space_character=1.04
        font.resolution_u=6
        ob=bpy.data.objects.new('Yard lettering',font)
        bpy.context.collection.objects.link(ob)
        bpy.context.view_layer.update()
        me=ob.to_mesh()
        scale=2.12/ob.dimensions.x
        for face in me.polygons:
            f.oface(h,[(x-.008,me.vertices[k].co.x*scale,1.13+me.vertices[k].co.y*scale) for k in face.vertices],
                    'CoveStripe',(-1,0,0))
        ob.to_mesh_clear()
        bpy.data.objects.remove(ob,do_unlink=True)
        bpy.data.curves.remove(font)

    def mouldings(self):
        # Round the transom quarters, with a slight rake below the garage door.
        # Only the aft overhang changes. No station at or below the waterline moves.
        for mesh in (self.h,self.g):
            for vert in mesh.bm.verts:
                x,y,z=vert.co
                if x< -10.54:
                    t=min(1,(-10.54-x)/.42)
                    vert.co.x+=t*t*(.20*(abs(y)/2.6)**3+.11*(abs(y)/2.6)**14+.16*max(0,(1.92-z)/1.70)**3)
                # Fillet the four corners of the coachroof, including the return
                # and the trim. Keep a constant flat land for the hatch surrounds.
                if z>2.02 and abs(y)>1.32 and abs(y)<1.93:
                    for end,sign in [(-8.23,-1),(.79,1)]:
                        dist=sign*(x-end)
                        if -.37<dist<.22:
                            vert.co.x-=sign*.19*((dist+.37)/.54)**2*((abs(y)-1.32)/.55)**3

    def foredeck(self):
        f,h=self.f,self.h
        # Recessed stainless channel, cheeks and twin nylon rollers, lock pin and bobstay.
        f.bar(h,[(9.48,0,2.145),(9.88,0,2.177),(10.29,0,2.196),(11.20,0,2.22),(11.26,0,2.225)],
              [(.45,.097),(.47,.147),(.33,.14),(.23,.103),(.184,.08)],GRP,20)
        for s in (-1,1):
            f.slab(h,[(10.52,2.234),(10.65,2.171),(11.245,2.17),(11.272,2.262),(11.208,2.318),(10.7,2.30)],s*.105,.013,STEEL)
            for x in (10.75,11.18):
                f.tube(h,[(x,s*.102,2.242),(x,s*.128,2.242)],.019,STEEL,6)
            f.ttube(h,[(9.97,s*.037,.46),(10.12,s*.035,.67),(11.02,s*.033,1.958),(11.18,s*.033,2.17)],
                    [.018,.012,.012,.021],STEEL)
            f.tube(h,[(8.7,s*(self.w(8.7)-.105),self.z(8.7)+.735),(9.68,s*(self.w(9.68)-.105),2.89),
                      (9.98,s*.214,2.90),(10.032,s*.208,2.85),(10.032,s*.208,2.595),
                      (9.985,s*.214,2.531),(9.68,s*(self.w(9.68)-.105),2.531)],.017,STEEL)
            f.tube(h,[(9.99,s*.212,2.54),(9.86,s*.168,2.18)],.016,STEEL)
            f.tube(h,[(9.685,s*.20,2.85),(9.75,s*.20,2.85)],.034,DARK)
            f.tube(h,[(9.745,s*.20,2.85),(9.761,s*.20,2.85)],.028,GRP)
        for x in (10.75,11.18):
            f.ttube(h,[(x,y,2.242) for y in (-.10,-.07,0,.07,.10)],[.055,.055,.024,.055,.055],DARK,18)
        # Plough anchor: swept cheeks, hollow shank, toe, pin and chain swivel.
        f.bar(h,[(10.41,0,2.305),(10.69,0,2.31),(11.19,0,2.31),(11.305,0,2.25),(11.349,0,2.067)],
              [(.036,.035),(.035,.067),(.036,.096),(.034,.116),(.043,.12)],STEEL,12)
        for s in (-1,1):
            pts=[(10.65,.007*s,1.952),(11.40,0,2.065),(11.54,.20*s,2.073),(11.535,.30*s,1.974),
                 (11.35,.254*s,1.91),(10.78,.085*s,1.947)]
            for i in range(1,5): f.oface(h,[pts[0],pts[i],pts[i+1]],STEEL,(0,0,-1))
            f.tube(h,pts+[pts[0]],.009,STEEL,7,False)
        f.tube(h,[(10.22,0,2.29),(10.49,0,2.304)],.024,STEEL)
        f.bar(h,[(8.61,.117,2.164),(9.34,.117,2.203),(9.92,.082,2.25),(10.4,0,2.264)],
              [(.117,.15),(.119,.042),(.109,.029),(.108,.027)],STEEL)
        # Short-link cable follows the crowned deck up to the fairlead.
        for j in range(36):
            x=8.64+.045*j
            y=.116*min(1,(10.24-x)/.39)
            z=max(self.z(x)+.025,2.23+.067*max(0,x-9.40))
            f.ring(h,(x,y,z),(0,j%2,1-j%2),.029,.0065,STEEL,12,6)
        for x,r in [(8.64,.125),(8.97,.082)]:
            z=self.z(x)
            for a,b,ra,rb,mat in [(0,.025,1.18,1.15,STEEL),(.025,.08,1,.72,DARK),(.08,.103,.72,1,STEEL),
                                  (.103,.132,1,.7,STEEL),(.132,.165,.7,1,DARK),(.165,.25,1,.65,STEEL)]:
                f.lathe(h,x,0,[(ra*r,z+a),(rb*r,z+b),(0,z+b)],mat,32)
            f.lathe(h,x,0,[(.034,z+.25),(.034,z+.27),(0,z+.27)],DARK,8)
        for s in (-1,1):
            f.kit_part('DeckPlate',8.31,s*.32,self.z(8.31))
        f.socket('ForestayTack',(9.61,0,2.38))
        f.lathe(h,9.61,0,[(.123,2.18),(.155,2.238),(.137,2.27),(.103,2.283),(.097,2.338),(.144,2.353),(.144,2.37),(.069,2.381),(0,2.381)],DARK,36)
        for j in range(4):
            f.ring(h,(9.61,0,2.294+.013*j),(0,0,1),.105,.0065,'Rope',36,6)

    def coachroof(self):
        """Raked ports and rolled shoulder, from the broadside on brochure p.6."""
        f,h=self.f,self.h
        for s in (-1,1):
            # Longitudinal cuts at the four windows. Each jamb has its own rake.
            # Reserve the last 70 mm for the moulded radius onto the deckhouse top.
            def point(x,t):
                return (x,s*(1.92-.148*t),mix(self.z(x)-.012,2.25,t))
            cuts=[(-8.42,-8.25),(-7.96,-7.77),(-7.48,-7.29),(-7.12,-6.95),(-6.60,-6.43),
                  (-3.99,-3.61),(-2.09,-1.99),(-1.75,-1.70),(.50,.16),(.95,.81)]
            for n,((a,b),(c,d)) in enumerate(zip(cuts,cuts[1:])):
                def uv(u,t):
                    return point(mix(mix(a,b,t),mix(c,d,t),u),t)
                if n not in (1,3,5,7):
                    f.oface(h,[uv(0,0),uv(1,0),uv(1,1),uv(0,1)],GRP,(0,s,0))
                    continue
                # Stitch a radiused aperture into its surround. The inner and outer
                # outlines have corresponding vertices, including the four corners.
                low,high=(.20,.73) if n<5 else (.095,.942)
                path=[]
                for u,t in f.rounded(0,low,1,high,.095,6):
                    # Leave a 42 mm jamb on both sides. Without the inset,
                    # the vertical edge of the port folds onto its surround.
                    edge=(.042+.041*min(u,1-u)/.095)/(c-a)
                    u=edge if u<.5 else 1-edge
                    path.append(uv(u,t))
                corners=[uv(0,0),uv(1,0),uv(1,1),uv(0,1)]
                for j,p in enumerate(path):
                    q=path[(j+1)%len(path)]
                    f.oface(h,[corners[j//7],corners[((j+1)//7)%4],q,p],GRP,(0,s,0))
                for i in range(1,len(path)-1):
                    f.oface(self.g,[path[0],path[i],path[i+1]],GLASS,(0,s,1))
                f.tube(h,path+[path[0]],.022,DARK,10,False)
                inside=[(x,y-s*.033,z-.009) for x,y,z in path]
                f.tube(h,inside+[inside[0]],.027,GRP,8,False)
                if n in (5,7):
                    # Inset opening vent with two dogs and a top hinge.
                    cx=-3.30 if n==5 else -.27
                    frame=[point(x,t) for x,t in f.rounded(cx-.23,.27,cx+.23,.79,.084,6)]
                    f.tube(h,frame+[frame[0]],.019,DARK,10,False)
                    for x in (cx-.128,cx+.128):
                        u,y,z=point(x,.75)
                        f.tube(h,[(u-.043,y,z),(u+.043,y,z)],.017,STEEL)
                        u,y,z=point(x,.32)
                        f.tube(h,[(u,y,z),(u,y-s*.043,z),(u+.07,y-s*.043,z)],.011,DARK)
            # Carry the shoulder radius round the end returns.
            for (a,b),(c,d) in zip(cuts,cuts[1:]):
                def shoulder(x,delta):
                    return [(x+delta*(1-cos(t)),s*(1.71+.062*cos(t)),2.25+.06*sin(t))
                            for t in between(0,pi/2,7)]
                left,right=shoulder(b,.02 if b<0 else -.02),shoulder(d,.02 if d<0 else -.02)
                h.grid([left,right],GRP,flip=s<0)
            # Ventilation grilles, with recess and six overlapping blades.
            for x in (-5.93,-5.65):
                for k in range(6):
                    z=2.033+k*.023
                    y=s*(1.92-.148*(z-self.z(x)+.012)/(2.25-self.z(x)+.012))
                    f.box(h,(x,y,z),(.237,.018,.022),DARK)
                    f.box(h,(x,y+s*.013,z+.009),(.235,.025,.009),GRP)
            # Stainless fairlead eyes just below the toe rail.
            for x in (-3.78,-.92):
                f.ring(h,(x,s*(self.w(x)-.035),self.z(x)-.21),(0,s,0),.027,.009,STEEL,20)
        for x,top,edge,sign in [(-8.42,-8.25,-8.23,-1),(.95,.81,.79,1)]:
            def front(t,v):
                return (mix(x,top,t),v*(1.92-.148*t),mix(self.z(x)-.012,2.25,t))
            divs = [-1,-.90,-.47,-.40,.40,.47,.90,1] if sign>0 else [-1,-.28,.28,1]
            for i,(a,b) in enumerate(zip(divs,divs[1:])):
                for t,u in [(0,.07),(.07,.94),(.94,1)]:
                    pane = i%2 and t==.07
                    q = [front(t,a),front(t,b),front(u,b),front(u,a)]
                    f.oface(self.g if pane else h,q,GLASS if pane else GRP,(sign,0,1))
                    if pane: f.tube(h,q+[q[0]],.023,DARK,8,False)
            h.grid([[(mix(top,edge,1-cos(t)),s*(1.71+.062*cos(t)),2.25+.06*sin(t))
                     for t in between(0,pi/2,7)] for s in (-1,1)],GRP,flip=sign>0)

    def hardtop(self):
        f,h=self.f,self.h
        # Elevated coaming carrying the swept windscreen. The blue inlay climbs
        # from the traveller to the base of the windscreen with a white lip.
        stations=[(-7.28,1.54,2.315),(-6.55,1.54,2.315),(-5.05,1.54,2.338),
                  (-3.51,1.54,2.405),(-2.33,1.51,2.492),(-2.02,.78,2.505),(-1.97,0,2.507)]
        heads=[(-4.65,1.415),(-3.65,1.46),(-2.62,1.42),(-2.35,.71),(-2.31,0)]
        for s in (-1,1):
            profiles=[]
            for j,(x,y,z) in enumerate(stations):
                def rim(out,dz):
                    return (x+out*(j>=5),s*(y+out*(j<=4)),z+dz)
                profiles.append([rim(-.058,-.01),rim(-.058,.051),rim(-.049,.064),rim(.049,.064),
                                 rim(.058,.049),rim(.058,.026),rim(.058,max(-.131,2.308-z)),
                                 rim(.058,2.293-z),rim(-.058,2.293-z),rim(-.058,-.01)])
            h.grid(profiles,GRP,flip=s>0,slot_fn=lambda i,j:'CoveStripe' if j==5 else GRP)
            panes=[]
            for j,((x,y,z),(a,b)) in enumerate(zip(stations[2:],heads)):
                foot=(x,s*y,z+.06)
                head=(a,s*b,3.50-.04*b*b)
                if b:
                    f.bar(h,[foot,head],[(.083,.103),(.067,.092)],DARK)
                    f.tube(h,[(x+s*.005,s*y,z+.06),(a,b*s,head[2])],.03,DARK,12)
                panes.append((foot,head))
            for i,((a,b),(c,d)) in enumerate(zip(panes,panes[1:])):
                f.oface(self.g,[a,b,d,c],GLASS,(1,s,0))
                for p,q in [(a,c),(b,d)]: f.tube(h,[p,q],.019,DARK,8)
            # Hinges, handles and paired wipers against the forward glazing.
            f.tube(h,[(-2.35,s*.53,3.46),(-2.39,s*.53,3.46)],.042,STEEL)
            f.tube(h,[(-2.35,s*.53,3.46),(-2.15,s*.31,2.893)],.011,DARK)
            f.bar(h,[(-2.034,s*.282,2.645),(-2.269,s*.34,3.276)],[(.018,.025)]*2,DARK)
            f.tube(h,[(-1.995,s*.29,2.55),(-2.066,s*.29,2.61),(-2.066,s*.40,2.61)],.014,DARK)
            f.tube(h,[(-4.58,s*1.27,3.55),(-4.52,s*1.27,3.635),(-2.81,s*1.27,3.635),(-2.75,s*1.27,3.55)],.016,STEEL)
            for x in (-4.51,-3.68,-2.82):
                f.tube(h,[(x,s*1.27,3.549),(x,s*1.27,3.622)],.011,STEEL)
        # Rolled perimeter and two flush, transparent sliding panels.
        ys=sorted(set(between(-1.59,1.59,30)+[-.85,-.05,.05,.85]))
        for y,v in zip(ys,ys[1:]):
            def section(w,z):
                return [(x,w,z-.04*w*w) for x in [-5.01+.28*(w/1.59)**6,-4.23,-2.92,-2.125-.38*(w/1.59)**6]]
            for z,up in [(3.493,-1),(3.60,1)]:
                lo,hi=section(y,z),section(v,z)
                for j in range(3):
                    if j==1 and .05<abs((y+v)/2)<.85:
                        if up==1: f.oface(self.g,[lo[j],lo[j+1],hi[j+1],hi[j]],GLASS,(0,0,1))
                        continue
                    f.oface(h,[lo[j],lo[j+1],hi[j+1],hi[j]],GRP,(0,0,up))
            for j,sign in [(0,-1),(3,1)]:
                rows=[]
                for w in (y,v):
                    x,_,z=section(w,3.5465)[j]
                    rows.append([(x+sign*.055*cos(t),w,z+.0535*sin(t)) for t in between(-pi/2,pi/2,9)])
                h.grid(rows,GRP,flip=sign>0)
        for s in (-1,1):
            f.bar(h,[(-4.73,1.59*s,3.446),(-2.505,1.59*s,3.446)],[(.095,.106)]*2,GRP)
            for x in (-4.73,-2.505):
                self.soft(h,(x,1.584*s,3.446),(.108,.109,.107),GRP,.053,.05)
            edge=f.rounded(-4.23,-.40,-2.92,.40,.047,6)
            def rim(x,y,z):
                v=y+.45*s
                return (x,v,z-.04*v*v)
            for z in (3.496,3.61):
                path=[rim(x,y,z) for x,y in edge]
                f.tube(h,path+[path[0]],.02,DARK if z>3.6 else GRP,10,False)
            for a,b in zip(edge,edge[1:]+edge[:1]):
                h.face([rim(*p,z) for p,z in [(a,3.49),(a,3.6),(b,3.6),(b,3.49)]],DARK)
            for x in (-4.62,-3.58,-2.7):
                y=1.10*s
                f.lathe(h,x,y,[(.053,3.45),(.05,3.431),(.041,3.428),(0,3.428)],STEEL)
                f.lathe(h,x,y,[(.039,3.427),(0,3.425)],GRP)

    def winch(self,s,tag):
        f,h=self.f,self.h
        x,y=-4.94,s*2.04
        # Swept foot moulding against the coachroof and its caulked teak cap.
        loops=[]
        for z,a,b,rad,dy in [(1.831,.56,.30,.114,-.085),(1.89,.67,.38,.163,-.081),
                            (2.196,.755,.492,.171,-.068),(2.238,.781,.526,.178,-.06),(2.255,.742,.51,.17,-.06)]:
            ring=[(x+u,y+v+s*dy,z) for u,v in f.rounded(-a/2,-b/2,a/2,b/2,rad,7)]
            loops.append(ring+[ring[0]])
        h.grid(loops,GRP)
        self.soft(h,(x,y-.06*s,2.267),(.734,.505,.038),TEAK,.163,.013)
        self.outline(h,(x,y-.06*s,2.284),(.684,.465),DARK,.004,.149)
        for dx in (-.217,.217):
            for i in (-1,1):
                f.lathe(h,x+dx,y+s*(-.057+i*.087),[(.039,2.285),(.041,2.292),(.033,2.30),(0,2.30)],STEEL,24)
                f.lathe(h,x+dx,y+s*(-.057+i*.087),[(.029,2.299),(.027,2.306),(0,2.306)],DARK,20)
        f.kit_part('Winch70',x,y,2.285,yaw=-s*.7,scale=1.12)
        # Four wraps and the turn over the self tailer, down to the hanging coil.
        wrap=[]
        for a in between(0,8*pi,128):
            r=.121-.006*a/(8*pi)
            wrap.append((x+r*cos(a),y+s*r*sin(a),2.391+a*.003))
        wrap.extend([(x+.109,y+.034*s,2.50),(x+.098,y+.088*s,2.552),(x+.03,y+.13*s,2.554),
                     (x-.066,y+.116*s,2.554),(x-.119,y+.051*s,2.553),(x-.235,y-.053*s,2.49),
                     (x-.36,y-.121*s,2.344),(x-.41,y-.137*s,2.21)])
        f.tube(h,wrap,.010,'Rope',8)
        for j in range(5):
            path=[]
            for a in between(0,2*pi,42):
                path.append((x-.454+(.059+j*.009)*sin(a)*(1-.43*cos(a)),s*(1.853+j*.014+.02*sin(2*a)-.061*cos(a)),
                             2.089+(.169-.008*j)*cos(a)))
            f.tube(h,path,.008,'Rope',7,False)
        f.tube(h,[(x-.454,1.805*s,2.26),(x-.454,1.815*s,2.322),(x-.454,1.693*s,2.329)],.012,STEEL)
        for z in (2.174,2.19):
            f.ring(h,(x-.454,1.864*s,z),(0,0,1),.069,.008,DARK,22)
        f.socket('JibWinch_'+tag,(x,y,2.42))
        f.kit_part('GenoaTrackHeavy',-.71,2.25*s,self.z(-.68),length=3.14)
        f.socket('JibLead_'+tag,(-.68,s*2.25,self.z(-.68)+.12))
        for i in range(3):
            f.kit_part('Clutch',-4.61,s*(1.51+.062*i),2.31,pi)
        for item,u in [('Upper',.21),('Lower',.03)]:
            y,z=s*2.56,self.z(u)
            f.socket('Chainplate'+item+'_'+tag,(u,y,self.z(.21)+.145))
            self.soft(h,(u,y,z+.012),(.145,.130,.028),STEEL,.035)
            for dx in (-.048,.048):
                for dy in (-.04,.04):
                    f.lathe(h,u+dx,y+dy,[(.011,z+.025),(.011,z+.039),(0,z+.039)],STEEL,6)
            f.tube(h,[(u,y,z+.013),(u,y,z+.137)],.022,STEEL)
            f.tube(h,[(u,y-.035,z+.115),(u,y+.035,z+.115)],.013,DARK)
            f.kit_part('Turnbuckle',u,y,z+.118,pi/2)
        for x in (-3.05,0.0,4.16):
            f.kit_part('Scupper',x,s*(self.w(x)-.102),self.z(x),s*pi/2)

    def wheel(self):
        """One pivot-centred wheel used at both consoles. +X points towards the bow."""
        f=self.f
        m=f.Mesh('SM_HR69_Wheel')
        f.ring(m,(0,0,0),(1,0,0),.45,.023,'Rubber',112,14)
        f.ring(m,(0,0,0),(1,0,0),.428,.004,STEEL,112,6)
        for a in between(0,2*pi,10)[:-1]:
            def at(r,dx=0): return (dx,r*cos(a),r*sin(a))
            f.ttube(m,[at(.055,.019),at(.107,.018),at(.406,.001),at(.432)],[.013,.008,.006,.012],STEEL,12)
            f.tube(m,[at(.042,-.019),at(.042,-.029)],.006,STEEL,6)
        f.ttube(m,[(u,0,0) for u in (.079,.046,.027,-.018,-.028)],[.043,.069,.073,.068,.06],STEEL,40)
        f.tube(m,[(-.03,0,0),(-.04,0,0)],.045,DARK,36)
        f.tube(m,[(-.04,0,0),(-.047,0,0)],.023,STEEL,8)
        for angle in between(0,2*pi,200)[:-1]:
            f.tube(m,[(-.015,.433*cos(angle),.433*sin(angle)),(-.013,.433*cos(angle+.018),.433*sin(angle+.018))],.0017,'Aluminium',5)
        for a in between(-.041,.041,10):
            f.ring(m,(0,.45*sin(a),.45*cos(a)),(0,cos(a),-sin(a)),.023,.0028,'Rope',16)
        return m.finish()

    def pedestal(self,s):
        f,h=self.f,self.h
        y=s*.88
        self.soft(h,(-5.385,y,1.663),(.466,.54,.067),GRP,.117,.024)
        self.soft(h,(-5.39,y,2.106),(.284,.349,.887),GRP,.087,.02)
        self.soft(h,(-5.382,y,2.55),(.312,.683,.128),GRP,.072,.037)
        self.soft(h,(-5.38,y,2.704),(.341,.796,.326),GRP,.083,.047)
        self.soft(h,(-5.544,y,2.73),(.042,.458,.242),'Rubber',.018,.013)
        f.box(h,(-5.566,y,2.73),(.01,.393,.193),'CabinWindow')
        for z in (2.62,2.842):
            for dy in (-.203,.203):
                f.tube(h,[(-5.565,y+dy,z),(-5.57,y+dy,z)],.0048,STEEL,8)
        f.box(h,(-5.574,y,2.73),(.002,.002,.188),'Aluminium')
        for dy in (-.292,.292):
            self.soft(h,(-5.552,y+dy,2.717),(.017,.095,.219),DARK,.008)
            for j in range(3):
                z=2.645+j*.072
                f.tube(h,[(-5.56,y+dy,z),(-5.575,y+dy,z)],.027,STEEL,22)
                f.tube(h,[(-5.573,y+dy,z),(-5.58,y+dy,z)],.021,'Rubber',22)
                f.ring(h,(-5.58,y+dy,z),(1,0,0),.012,.0018,GRP,18)
                f.tube(h,[(-5.582,y+dy,z+.003),(-5.582,y+dy,z+.016)],.002,GRP)
        # Compass hood, graduated card and lubber line.
        f.lathe(h,-5.38,y,[(.101,2.861),(.101,2.879),(.088,2.891),(.081,2.902),(0,2.902)],STEEL,44)
        f.lathe(h,-5.38,y,[(.088,2.884),(.089,2.923),(.081,2.951),(.06,2.964),(0,2.975)],DARK,44)
        for j in range(-10,11):
            a=j*pi/24
            f.tube(h,[(-5.47+.09*(1-cos(a)),y+.09*sin(a),2.911),(-5.47+.09*(1-cos(a)),y+.09*sin(a),2.918+.01*(j%3==0))],.0016,GRP,6)
        f.tube(h,[(-5.476,y,2.905),(-5.463,y,2.954),(-5.421,y,2.969)],.003,'Wood')
        f.tube(h,[(-5.37,y,2.46),(-5.621,y,2.46)],.047,STEEL,24)
        f.tube(h,[(-5.532,y,2.46),(-5.554,y,2.46)],.081,DARK,30)
        for d in (-1,1):
            f.tube(h,[(-5.357,y+d*.313,2.82),(-5.30,y+d*.33,2.92),(-5.26,y+d*.294,2.93),
                      (-5.26,y+d*.125,2.93),(-5.29,y+d*.095,2.854)],.011,STEEL)
        if s>0:
            f.tube(h,[(-5.39,y+.38,2.679),(-5.39,y+.425,2.679)],.057,STEEL,24)
            f.ttube(h,[(-5.39,y+.43,2.679),(-5.39,y+.438,2.723),(-5.343,y+.439,2.893)],[.031,.019,.011],STEEL)
            f.tube(h,[(-5.343,y+.43,2.893),(-5.343,y+.506,2.893)],.025,DARK,18)

    def cockpit(self):
        f,h = self.f,self.h
        self.coachroof()
        for s,tag in [(-1,'P'),(1,'S')]:
            # Coaming tops and the aft and forward returns around the well.
            f.box(h,(-4.82,s*1.545,2.27),(3.48,.33,.08),GRP)
            f.box(h,(-4.82,s*1.395,1.96),(3.48,.044,.69),GRP)
            self.soft(h,(-4.23,s*1.125,1.82),(2.18,.54,.38),GRP,.069)
            self.soft(h,(-6.23,s*1.11,1.82),(.61,.54,.38),GRP,.069)
            for x in (-6.23,-4.95,-4.23,-3.51):
                self.soft(h,(x,s*1.12,2.055),(.60 if x < -6 else .71,.53,.09),'NonSkid',.045,.035)
            self.soft(h,(-4.23,s*1.335,2.26),(2.17,.105,.37),'NonSkid',.05,.038,lean=s*.18)
            self.pedestal(s)
            self.winch(s,tag)
            f.tube(h,[(-1.69,s*1.49,2.31),(-1.63,s*1.49,2.392),(-.25,s*1.49,2.392),(-.19,s*1.49,2.31)],.016,STEEL)
        # Saloon skylights and aft escape hatch, with deep reveals through the headliner.
        for start,end,left,right,openings in [
                (-8.23,-6.56,-8.16,-7.35,[(-.43,.43)]),
                (-1.71,.79,-1.07,-.58,[(-1.33,-.87),(.87,1.33)])]:
            for a,b in [(start,left),(right,end)]:
                f.box(h,((a+b)/2,0,2.27),(b-a,3.42,.08),GRP)
            x=(left+right)/2
            edge=-1.71
            for c,d in openings:
                f.box(h,(x,(c+edge)/2,2.27),(right-left,c-edge,.08),GRP)
                edge=d
                q=[(left,c,2.315),(right,c,2.315),(right,d,2.315),(left,d,2.315)]
                f.oface(self.g,q,GLASS,(0,0,1))
                self.outline(h,(x,(d+c)/2,2.32),(right-left,d-c),DARK,.028,.037)
                for p,r in zip(q,q[1:]+q[:1]):
                    h.face([p,r,(*r[:2],2.166),(*p[:2],2.166)],GRP)
                self.outline(self.m,(x,(d+c)/2,2.168),(right-left,d-c),OAK,.02,.033)
                for y in (c+.11,d-.11):
                    f.box(h,(left,y,2.336),(.083,.064,.02),STEEL)
            f.box(h,(x,(edge+1.71)/2,2.27),(right-left,1.71-edge,.08),GRP)
        f.box(h,(-6.57,0,1.96),(.044,2.8,.69),GRP)
        for s in (-1,1):
            f.tube(h,[(-7.96,s*1.54,2.31),(-7.90,s*1.54,2.38),(-7.41,s*1.54,2.38),(-7.35,s*1.54,2.31)],.017,STEEL)
            f.bar(h,[(-7.27,s*1.54,2.32),(-7.39,s*1.49,2.32),(-7.43,s*1.37,2.32),(-7.43,s*1.26,2.32)],[(.09,.07)]*4,'CoveStripe')
            f.box(h,(-2.395,1.12*s,2.27),(1.37,1.18,.08),GRP)
            f.box(h,(-3.06,s*.96,1.96),(.04,.88,.69),GRP)
            f.tube(h,[(-3.11,s*.54,1.65),(-3.11,s*.54,2.39),(-1.73,s*.54,2.39)],.026,STEEL)
        f.box(h,(-4.82,0,1.60),(3.48,2.77,.06),TEAK)
        for y in between(-.8,.8,20):
            f.box(h,(-4.82,y,1.631),(3.48,.005,.002),DARK)
        for x in (-4.87,-4.01):
            f.tube(h,[(x,0,1.62),(x,0,2.32)],.075,STEEL)
        self.soft(h,(-4.44,0,2.335),(1.37,.68,.062),'Wood',.095)
        self.outline(h,(-4.44,0,2.373),(1.33,.64),TEAK,.011,.08)
        for y in (-.17,.17):
            f.box(h,(-4.44,y,2.368),(1.32,.007,.003),STEEL)
        self.hardtop()
        f.kit_part('TravellerHeavy',-7.04,0,2.31,pi/2,length=2.32)
        f.socket('LazySheetVia',(1.64,0,2.51))

    def furling_gear(self,m):
        """Heel collar, deck organisers, mast track, halyard winches and gooseneck."""
        f=self.f
        z=self.z(1.25)
        self.soft(m,(1.25,0,z+.013),(.63,.536,.039),STEEL,.152)
        for r,d,mat in [(.226,.055,DARK),(.206,.087,STEEL),(.202,.104,DARK)]:
            f.lathe(m,1.25,0,[(r,z+.031),(r,z+d),(0,z+d)],mat,44)
        for a in between(0,2*pi,12)[:-1]:
            f.lathe(m,1.25+.263*cos(a),.241*sin(a),[(.013,z+.031),(.013,z+.044),(0,z+.044)],STEEL,6)
        for s in (-1,1):
            for dx in (-.12,0,.12):
                x=1.25+dx
                y=.268*s
                for off in (-.026,.026):
                    f.tube(m,[(x,y+off,z+.035),(x,y+off,z+.145)],.022,STEEL,10)
                f.tube(m,[(x,y-.022,z+.115),(x,y+.022,z+.115)],.041,DARK,18)
                f.tube(m,[(x,y-.05,z+.115),(x,y+.05,z+.115)],.01,STEEL,10)
                f.tube(m,[(x+.028,y,z+.12),(x+.022,y,z+.24),(x+.01,s*.165,2.75),(x,s*.146,3.01)],.008,'Rope',8)
            f.bar(m,[(1.236,s*.139,2.67),(1.236,s*.151,3.35)],[(.145,.046)]*2,'Aluminium')
            yy=s*.156
            for a,b,ra,rb,mat in [(0,.025,.112,.112,DARK),(.025,.055,.11,.069,STEEL),(.055,.164,.069,.059,STEEL),
                                  (.164,.19,.059,.092,STEEL),(.19,.223,.092,.088,DARK),(.223,.247,.088,.032,STEEL)]:
                f.ttube(m,[(1.236,yy+a*s,3.145),(1.236,yy+b*s,3.145)],[ra,rb],mat,22)
            for dy in (.077,.097,.117):
                f.ring(m,(1.236,yy+s*dy,3.145),(0,1,0),.075,.009,'Rope',26,8)
            for k in range(4):
                f.tube(m,[(1.242+(.101+.008*k)*cos(a),s*(.225+.017*k+.029*sin(a)),2.637+(.448-.029*k)*sin(a)) for a in between(0,2*pi,38)],.008,'Rope',7,False)
            f.tube(m,[(1.074,s*.082,z+.193),(1.074,s*.082,30.03)],.017,'Aluminium')
            for h in (3.91,4.07):
                self.soft(m,(1.101,s*.048,h),(.247,.133,.069),STEEL)
        f.tube(m,[(1.021,0,3.788),(1.021,0,4.143)],.033,STEEL,22)
        for h in (2.41,2.43):
            f.tube(m,[(1.018,0,h),(1.179,0,h)],.045,STEEL)
        # Bands around the hydraulic furling motor and its service hatch.
        for a,b,r,mat in [(2.07,2.19,.163,DARK),(2.19,2.22,.168,STEEL),(2.22,2.37,.16,'Aluminium')]:
            f.lathe(m,1.25,0,[(r,a),(r,b),(0,b)],mat,36)
        self.soft(m,(1.439,0,2.553),(.032,.151,.251),DARK,.014)
        for y in (-.051,.051):
            for h in (2.453,2.653): f.tube(m,[(1.449,y,h),(1.46,y,h)],.008,STEEL,8)

    def spreaders(self,m):
        self.furling_gear(m)
        f=self.f
        for level,(z,x,y) in enumerate([(9.53,.38,2.46),(16.55,.52,2.26),(23.39,.64,2.00)],1):
            f.socket('LowerTang' if level==1 else f'Tang{level}',(1.25,0,z-.09),'Mast')
            for s,tag in [(-1,'P'),(1,'S')]:
                pt=(x,s*y,z+.12)
                f.bar(m,[(1.25,s*.10,z),pt],[(.21,.105),(.107,.063)],'Aluminium')
                f.socket(('SpreaderTip_' if level==1 else f'Spreader{level}_')+tag,pt,'Mast')
                f.tube(m,[(1.09,s*.06,2.16),(1.09,s*.06,z)],.008,'Rope',6)
        f.bar(m,[(1.35,0,8.11),(1.96,0,8.12)],[(.31,.06),(.28,.06)],STEEL)
        f.lathe(m,1.8,0,[(.22,8.14),(.28,8.18),(.28,8.36),(.21,8.41),(0,8.43)],GRP,28)
        f.tube(m,[(1.25,0,31.26),(1.25,0,31.77)],.013,STEEL)

    def boom(self):
        f=self.f
        m=f.Mesh('SM_HR69_Boom')
        x,z=f.RIG['main_luff_x'],f.RIG['boom_z']
        end=x-f.RIG['main_foot_chord']-.06
        f.bar(m,[(u,0,z-.113) for u in [end,end+.13,x-.25,x]],[(.17,.24),(.204,.345),(.204,.345),(.14,.20)],'Aluminium',16)
        f.tube(m,[(end+.08,0,z+.067),(x,0,z+.067)],.018,DARK)
        for u in (-7.04,-1.48):
            f.ring(m,(u,0,z-.295),(0,1,0),.064,.014,STEEL)
        # A telescoping rigid vang sharing the vertical axis of the boom pivot.
        base,head=Vector((x,0,2.42)),Vector((-1.48,0,z-.35))
        for a,b,r,mat in [(0,.064,.044,STEEL),(.064,.096,.056,DARK),(.096,.365,.042,STEEL),
                          (.365,.392,.069,DARK),(.392,.914,.067,'PaintedAluminium'),(.914,.94,.071,DARK),(.94,1,.043,STEEL)]:
            f.tube(m,[base.lerp(head,a),base.lerp(head,b)],r,mat,20)
        for pos in (base,head):
            f.tube(m,[pos-Vector((0,.085,0)),pos+Vector((0,.085,0))],.023,STEEL)
        for u in (-7.04,-1.48,end+.21):
            for s in (-1,1):
                f.slab(m,[(u-.117,z-.222),(u-.03,z-.369),(u+.03,z-.369),(u+.117,z-.222)],s*.054,.013,STEEL)
                f.tube(m,[(u,.048*s,z-.348),(u,.073*s,z-.348)],.017,DARK,6)
        for y in (-.099,.099):
            f.tube(m,[(end+.16,y,z+.007),(x-.24,y,z+.007)],.009,DARK)
        f.tube(m,[(end+.135,-.102,z-.079),(end+.135,.102,z-.079)],.066,DARK,28)
        f.tube(m,[(end+.135,-.114,z-.079),(end+.135,.114,z-.079)],.023,STEEL,8)
        f.socket('Boom_Mainsheet',(-7.04,0,z-.35),'Boom')
        f.socket('Boom_Clew',(end+.06,0,z+.08),'Boom')
        f.socket('Boom_Vang',(-1.48,0,z-.35),'Boom')
        return m.finish(origin=(x,0,z))

    def rudder(self):
        f=self.f
        m=f.Mesh('SM_HR69_Rudder')
        x,y,_=f.CFG['foils'][1]['center']
        x+=.17
        f.foil(m,[(.12,x+.19,.87),(-.4,x+.16,.856),(-1.57,x+.01,.64),(-1.97,x-.11,.47),(-2.06,x-.20,.36)],'Keel',.145,y)
        # Cant the port blade outwards. The game mirrors it on the starboard stock.
        for v in m.bm.verts: v.co.y-=v.co.z*.14
        f.tube(m,[(x,y,-.12),(x,y,.36)],.062,STEEL)
        f.socket('RudderPivot',(x,y,0))
        f.socket('RudderPivot_1',(x,-y,0))
        return m.finish(origin=(x,y,0))

    def appendages(self):
        f,h=self.f,self.h
        f.foil(h,[(-.84,2.10,3.87),(-1.10,1.96,3.63),(-1.22,1.82,3.36),(-2.25,1.22,2.75),
                  (-2.35,1.12,2.79),(-2.52,.94,3.32),(-2.62,.54,2.62),(-2.70,-.20,1.08)],'Keel',.17)
        x,y,z=f.CFG['engines'][0]['position']
        f.tube(h,[(x-.13,0,z),(x+2.47,0,z+.46)],.039,STEEL)
        f.tube(h,[(x+.52,0,z+.09),(x+.54,0,-.38)],.046,'Keel')
        f.ttube(h,[(x-.21,0,z),(x-.08,0,z),(x+.18,0,z)],[.024,.085,.071],STEEL)
        for a in between(0,2*pi,3)[:-1]:
            blade=[(x+u,r*cos(a+v),z+r*sin(a+v)) for u,r,v in
                   [(-.05,.05,0),(-.071,.28,0),(-.04,.37,.17),(.023,.38,.46),(.071,.30,.61),(.051,.06,.5)]]
            h.face(blade,STEEL)
    def textile(self,x,y,z,a,b,depth,slot,*,stand=False,lean=.24,yaw=0,check=False):
        """Puffed faces sewn together on a pinched, piped perimeter."""
        f,m=self.f,self.m
        def surface(u,v,s):
            bulge=max(0,(1-u*u)*(1-v*v))**.47
            folds=.055*cos(18*u+2*v)*v**6+.064*sin(17*v+3*u)*u**6
            thick=s*depth*(.021+.5*bulge*(1+folds))
            p=u*a*.5*(1-.066*v*v+.027*v**8)
            q=v*b*.5*(1-.088*u*u+.035*u**8)
            r,t=(thick+lean*q,q) if stand else (q,thick)
            return (x+p*cos(yaw)-r*sin(yaw),y+p*sin(yaw)+r*cos(yaw),z+t+.009*sin(u*pi*1.7)*v)
        uv=between(-1,1,18)
        for sign in (-1,1):
            grid=[[surface(u,v,sign) for u in uv] for v in uv]
            def pattern(i,j):
                if i in (4,13) or j in (4,13): return IVORY
                return INK if (i//5+j//5)%2==0 else FABRIC
            m.grid(grid,slot,flip=(sign<0)!=stand,slot_fn=pattern if check else None)
            seam=grid[0]+[row[-1] for row in grid[1:]]+grid[-1][-2::-1]+[row[0] for row in grid[-2:0:-1]]
            if sign<0: back=seam
            else:
                m.grid([back+[back[0]],seam+[seam[0]]],slot)
                f.tube(m,seam+[seam[0]],.0035,IVORY if check else slot,6,False)

    def throw(self):
        """Woven throw draped over the centre bench. Stripes follow the folds."""
        m,f=self.m,self.f
        shape=[(-.47,.473),(-.473,.56),(-.49,.72),(-.487,.782),(-.469,.815),(-.427,.829),
               (-.35,.831),(-.304,.824),(-.265,.803),(-.238,.761),(-.213,.613),(-.177,.496),
               (-.148,.479),(-.08,.477),(.018,.486)]
        def warp(u,v,z):
            fullness=min(1,abs(z-.83)*3+.19)
            fold=(.013*sin(18*u+3*z)+.007*sin(36*u+4*z)+.021*u*u)*fullness
            return (-.797+.225*u+.028*z,v-fold,z+.009*sin(12*u+.5)+.017*u)
        us=between(-1,1,40)
        rows=[[warp(u,v,z) for u in us] for v,z in shape]
        m.grid(rows,INK,slot_fn=lambda i,j: IVORY if j in (3,6,33,36) or i in (0,12) else INK)
        for edge in (0,-1):
            f.tube(m,[row[edge] for row in rows],.004,INK,6)
        for i,(x,y,z) in enumerate(rows[0]):
            f.tube(m,[(x,y,z),(x+.006*sin(i),y-.012,z-.043-.009*cos(i))],.003,IVORY,5)

    def louvres(self,x,y,z,w,h,side):
        f,m=self.f,self.m
        n=max(3,round(h/.019))
        f.box(m,(x,y,z),(w,.008,h),DARK)
        for j in range(n):
            v=z-h/2+h*(j+.5)/n
            f.box(m,(x,y+side*.006,v),(w+.002,.014,h/n*.59),OAK)

    def lamp(self,x,y,z):
        f,m=self.f,self.m
        f.tube(m,[(x,y,z),(x+.048,y,z)],.044,STEEL,22)
        f.tube(m,[(x+.04,y,z),(x+.12,y,z),(x+.15,y,z-.041)],.012,STEEL)
        f.ttube(m,[(x+.135,y,z-.02),(x+.17,y,z-.061),(x+.18,y,z-.08)],[.027,.051,.054],STEEL,26)
        f.tube(m,[(x+.18,y,z-.08),(x+.184,y,z-.088)],.047,'Light',26)

    def cabinet(self, x,y,a,b,z,h,side,doors=3):
        """Flush doors within a stile, chrome push catches and ventilation slots."""
        m,f=self.m,self.f
        self.soft(m,(x,y,z),(a,b,h),OAK,.024)
        dy=y+side*b*.5
        pitch=(a-.058)/doors
        for k in range(doors):
            u=x+pitch*(k-(doors-1)/2)
            w=pitch-.006
            self.soft(m,(u,dy,z),(w,.013,h-.055),EDGE,.006,.002)
            self.soft(m,(u,dy+.004*side,z),(w-.008,.015,h-.065),OAK,.006,.003)
            pull=u+(1 if k%2==0 else -1)*max(0,w/2-.058)
            level=z+(.23 if h>.5 else -.19)*h
            for d,r,mat in [(.017,.023,STEEL),(.020,.019,DARK),(.031,.014,STEEL)]:
                f.tube(m,[(pull,dy,level),(pull,dy+side*d,level)],r,mat,20)
            if k in (0,doors-1) and w>.25:
                self.louvres(u+(-1 if k==0 else 1)*w*.28,dy+side*.012,z+(h-.32)*.43,min(.178,w*.32),min(.31,h-.127),side)
        if z>1:
            f.box(m,(x,dy,z-h/2-.014),(a,.09,.031),EDGE)
            f.box(m,(x,dy+side*.032,z-h/2-.031),(a-.018,.017,.006),'Light')

    def bedding(self,kind,x,y,a,b):
        f,m=self.f,self.m
        self.soft(m,(x,y,.12),(a-.093,b-.077,.45),OAK,.125,.024)
        self.soft(m,(x,y,.354),(a,b,.062),EDGE,.14,.021)
        self.outline(m,(x,y,-.034),(a-.084,b-.068),'Light',.008,.12)
        end=-1 if x<0 or y>1 else 1
        for z in ([.49,1.22] if kind=='Bunks' else [.49]):
            double=b>1
            for side in ([-1,1] if double else [0]):
                v=y+side*b*.25
                width=b*.5 if double else b
                self.soft(m,(x,v,z),(a,width-.004,.215),FABRIC,.084,.042)
                self.outline(m,(x,v,z+.055),(a-.004,width-.009),IVORY,.003,.083)
                for i in range(5 if double else 3):
                    self.soft(m,(x+end*(a/2-.061),v,z+.175+i*.154),
                              (.134,width-.007,.15),FABRIC,.057,.046)
                self.textile(x+end*(a/2-.38),v,z+.152,.43,width*.84,.173,IVORY,yaw=side*.066)
                if double:
                    self.textile(x+end*(a/2-.265),v,z+.361,.47,.437,.225,INK,
                                 stand=True,yaw=-end*pi/2+.068*side,lean=.34,check=True)
            if double:
                # Folded wool blanket and separate selvedge across the foot of the bed.
                for j in range(3):
                    self.soft(m,(x-end*.22*a,y+.011*j,z+.126+j*.031),(.445,b-.082,.036),INK,.029,.014,yaw=.008*j)
                for u in (-.178,-.149,.155,.179):
                    f.box(m,(x-end*.22*a+u,y+.017,z+.207),(.012,b-.123,.003),IVORY,.015)
            if kind=='Bunks':
                f.tube(m,[(x-.7,y+b/2,z+.035),(x-.7,y+b/2,z+.25),(x+.24,y+b/2,z+.25),(x+.24,y+b/2,z+.035)],.018,EDGE)
        if x<0:
            for s in (-1,1):
                self.lamp(-8.485,.735*s,1.516)
                for j in range(3):
                    u=-7.15+j*.153
                    f.box(m,(u,s*.847,.133),(.137,.017,.243),OAK)
            for v in (-.53,.53):
                self.soft(m,(-6.567,v,.147),(.02,.451,.27),EDGE,.009)
                self.soft(m,(-6.556,v,.147),(.023,.441,.255),OAK,.009)
                f.tube(m,[(-6.55,v,.195),(-6.52,v,.195)],.019,STEEL)
        if kind=='Bunks':
            for i in range(4):
                self.soft(m,(x+.79,y+b/2,.21+i*.24),(.38,.085,.038),EDGE)
            for u in (.59,.99): f.tube(m,[(x+u,y+b/2,-.1),(x+u,y+b/2,1.31)],.016,STEEL)

    def seating(self,kind,x,y,a,b):
        m,f=self.m,self.f
        self.soft(m,(x,y,.092),(a-.043,b-.065,.39),OAK,.064)
        self.soft(m,(x,y,.28),(a,b,.057),EDGE,.062)
        count=max(1,round(max(a,b)/.64))
        along=a>=b
        for k in range(count):
            u=x+a*((k+.5)/count-.5) if along else x
            v=y if along else y+b*((k+.5)/count-.5)
            l,w=(a/count-.009,b) if along else (a,b/count-.009)
            self.soft(m,(u,v,.364),(l,w,.148),FABRIC,.086,.054)
            self.outline(m,(u,v,.385),(l-.008,w-.008),IVORY,.004,.078)
            if along and y>1:
                self.soft(m,(u,v+b/2-.064,.63),(l,.165,.55),FABRIC,.081,.06,lean=.21)
            elif abs(y)<.3:
                self.soft(m,(u,v-b/2+.081,.593),(l,.139,.434),FABRIC,.068,.05,lean=-.16)
            elif x>0:
                self.soft(m,(x+a/2-.076,v,.63),(.154,w,.55),FABRIC,.074,.046)
        if abs(y)<.3:
            self.soft(m,(x,y-b/2,.515),(a,.056,.512),OAK,.024,lean=-.16)
            for i in range(5):
                f.box(m,(x,y-b/2-.001,.036+i*.019),(.28,.008,.009),EDGE)
        if kind=='Chair':
            self.soft(m,(x,y-.32,.71),(a-.04,.17,.75),FABRIC,.082,.064,lean=-.22)
            for s in (-1,1):
                self.soft(m,(x+s*(a/2-.05),y,.46),(.11,b-.09,.29),FABRIC,.054,.036)
                self.soft(m,(x+s*(a/2-.05),y,.607),(.12,b-.15,.05),OAK,.054,.02)
        if along and y>1:
            for i,u in enumerate((x-a*.32,x+a*.283)):
                self.textile(u,y+.027,.632,.401,.399,.176,IVORY if not i else INK,
                             stand=True,lean=.38,yaw=.117 if i else -.118,check=bool(i))
            self.louvres(x,y-b/2+.025,.103,a*.64,.164,-1)
        if kind=='Chair' or (along and y>1):
            self.outline(m,(x,y,-.067),(a-.049,b-.065),'Light',.009,.07)

    def basins(self,x,y,a,b,side,double):
        """Recess each bowl through the countertop. The two bowls share one mixer."""
        f,m=self.f,self.m
        centres=[x-.031,x+.449] if double else [x]
        mid=x+.209
        for i,u in enumerate(centres):
            left=mid if i else x-a/2
            right=mid if i+1<len(centres) else x+a/2
            depth=min(.148,b*.39)
            corners=[(left,y-b/2,.809),(right,y-b/2,.809),(right,y+b/2,.809),(left,y+b/2,.809)]
            loops=[]
            for z,shrink in [(.809,0),(.814,.008),(.814,.016),(.804,.021),(.674,.038),(.656,.048),(.651,.071)]:
                w=.212-shrink
                d=depth-shrink
                contour=f.rounded(u-w,y-d,u+w,y+d,min(.064,d*.93),8)
                ring=[(px,py,z) for px,py in contour]
                loops.append(ring+[ring[0]])
            for j,(p,q) in enumerate(zip(loops[0],loops[0][1:])):
                f.oface(m,[corners[j//9],corners[((j+1)//9)%4],q,p],WHITE,(0,0,1))
            finish=STEEL if double else WHITE
            m.grid(loops,finish,flip=True)
            f.oface(m,loops[-1][:-1],finish,(0,0,1))
            f.lathe(m,u,y,[(.034,.652),(.034,.657),(0,.657)],DARK)
            f.ring(m,(u,y,.657),(0,0,1),.033,.004,STEEL,24)
            for dy in (-.015,-.005,.005,.015):
                f.box(m,(u,y+dy,.658),(.047,.004,.005),STEEL)
        for s in (-1,1):
            f.box(m,(x+s*(a/2-.007),y,.786),(.014,b,.046),WHITE)
            f.box(m,(x,y+s*(b/2-.007),.786),(a,.014,.046),WHITE)
        u=mid if double else x
        foot=y-(b/2-.041)*side
        f.lathe(m,u,foot,[(.032,.809),(.032,.819),(.026,.822),(.026,.916),(.017,.925)],STEEL,24)
        curve=[(u,foot,.916)]+[(u,foot+side*.092*(1-cos(t)),1.013+.092*sin(t)) for t in between(0,pi,18)]
        f.tube(m,curve,.015,STEEL,16)
        f.tube(m,[(u,foot+.184*side,1.017),(u,foot+.184*side,.984)],.019,STEEL,16)
        f.tube(m,[(u,foot,.865),(u+.059,foot,.865),(u+.059,foot,.948)],.009,STEEL)

    def galley(self,kind,x,y,a,b):
        f,m=self.f,self.m
        side=-1 if abs(y)>1.3 else 1
        if y<0: side=1
        basin=kind in ('Sink','Vanity')
        height=.724 if basin else .85
        self.cabinet(x,y,-.02+a,b,height/2-.095,height,side,max(1,round(a/.52)))
        if basin:
            self.basins(x,y,a,b,side,kind=='Sink')
            f.box(m,(x,y+side*(b/2-.018),.698),(a,.036,.144),OAK)
        else:
            self.soft(m,(x,y,.778),(a+.014,b+.028,.06),WHITE,.023)
        if kind=='Vanity':
            self.soft(m,(x,y-side*b*.5,1.235),(a-.08,.034,.65),EDGE,.015)
            f.box(m,(x,y-side*(b*.5-.021),1.235),(a-.12,.013,.60),STEEL)
            f.tube(m,[(x-a*.39,y-side*.12,1.568),(x+a*.39,y-side*.12,1.568)],.008,'Light')
            return
        if kind!='Fridge':
            y0=y+side*(b/2+.011)
            for start,end in ([(-3.77,-2.635)] if basin else [(-3.77,x-.37),(x+.37,x+a/2)]):
                self.soft(m,((start+end)/2,y0,.793),(end-start,.045,.103),OAK,.021,.012)
                f.box(m,((start+end)/2,y0,.834),(end-start,.048,.006),EDGE)
            f.box(m,(x,y0,.01),(a-.12,.012,.008),'Light')
        if kind=='Sink':
            self.soft(m,(-2.666,y,.792),(.054,b+.059,.107),OAK,.024,.012)
            for j in range(3):
                z=.056+j*.218
                self.soft(m,(-2.647,y,z),(.037,b-.038,.211),OAK,.015)
                f.tube(m,[(-2.63,y,z+.056),(-2.603,y,z+.056)],.017,STEEL)
        if kind=='Stove':
            self.soft(m,(x,y,.818),(.73,.41,.023),DARK)
            for dx in (-.225,0,.225):
                for radius in (.042,.081,.089):
                    f.ring(m,(x+dx,y,.83),(0,0,1),radius,.0021,'Aluminium',28)
            self.soft(m,(x,y-b/2-.022,.479),(.71,.05,.51),STEEL)
            f.box(m,(x,y-b/2-.05,.452),(.59,.019,.31),'CabinWindow')
            for i in range(5):
                u=x-.24+.12*i
                f.tube(m,[(u,y-b/2-.092,.676),(u,y-b/2-.035,.676)],.028,DARK,18)
                f.tube(m,[(u,y-b/2-.094,.676),(u,y-b/2-.094,.694)],.002,WHITE)
            for v,z in [(y-b/2-.105,.606),(y-b/2-.059,.882)]:
                f.tube(m,[(x-.319,y-b/2,z-.061),(x-.319,v,z),(x+.319,v,z),(x+.319,y-b/2,z-.061)],.014,STEEL)
            for j in range(7):
                u=x-.382+.131*j
                f.lathe(m,u,2.388,[(.042,.995),(.042,1.104),(.025,1.12),(.024,1.139),(0,1.139)],(INK,IVORY,EDGE)[j%3])
                f.lathe(m,u,2.388,[(.028,1.135),(.028,1.16),(0,1.16)],DARK)
                f.lathe(m,u,2.388,[(.0424,1.036),(.0424,1.081)],IVORY)
            self.soft(m,(x,2.39,.975),(1.27,.164,.043),OAK)
            f.tube(m,[(x-.63,2.315,1.04),(x+.63,2.315,1.04)],.009,STEEL)
            self.cabinet(-3.76,2.337,.35,.18,1.072,.474,-1,1)
            for j in range(4):
                u=x+.637
                self.soft(m,(u,1.887,.066+.181*j),(.48,.039,.175),OAK,.012)
                f.tube(m,[(u,1.869,.103+.181*j),(u,1.842,.103+.181*j)],.017,STEEL,20)
        if kind=='Fridge':
            for j in (0,1):
                z=.153+j*.406
                self.soft(m,(x+a/2,y,z),(.052,b-.039,.399),STEEL)
                self.soft(m,(x+a/2+.033,y,z+.102),(.04,.327,.044),DARK)
                f.tube(m,[(x+a/2+.06,y-.149,z+.12),(x+a/2+.06,y+.149,z+.12)],.012,STEEL)
            # Cabinet over the back of the U, with concealed light under the shelf.
            self.soft(m,(x-.1,y,1.433),(.352,b+.27,.59),OAK,.044)
            for s in (-1,1):
                v=y+s*.23
                f.box(m,(x+.083,v,1.43),(.022,.453,.443),EDGE)
                self.soft(m,(x+.095,v,1.43),(.02,.445,.433),OAK,.009)
                f.tube(m,[(x+.101,y+s*.051,1.279),(x+.138,y+s*.051,1.279)],.014,STEEL)
            f.box(m,(x+.034,y,1.134),(.044,b,.014),'Light')

    def chart_table(self,x):
        f,m=self.f,self.m
        # Indexed almanacs with page blocks, binding and gold bands.
        for i,slot in enumerate((INK,EDGE,FABRIC,INK)):
            u=x-.60+.06*i
            h=.227+.019*sin(2*i)
            f.box(m,(u,-1.915,.667+h/2),(.047,.203,h-.014),IVORY)
            self.soft(m,(u,-1.807,.667+h/2),(.057,.022,h),slot,.01,.004)
            for side in (-1,1):
                f.box(m,(u+side*.026,-1.918,.667+h/2),(.005,.218,h),slot)
            for z in (.701,.71,.79,.85):
                f.box(m,(u,-1.795,z),(.045,.002,.003),OAK)
            f.box(m,(u,-1.795,.821),(.043,.002,.031),EDGE if i!=1 else INK)
        # Paper logbook with a central gutter, ruled leaves and a pen.
        u=x+.196
        self.soft(m,(u,-1.813,.672),(.48,.284,.013),INK,.012)
        for side in (-1,1):
            v=u+side*.116
            self.soft(m,(v,-1.813,.684),(.229,.274,.017),IVORY,.008)
            for i in range(12):
                f.box(m,(v,-1.91+i*.019,.693),(.196,.001,.0007),FABRIC)
            f.box(m,(v-.061,-1.806,.693),(.001,.219,.0007),EDGE)
        for a,b,r,slot in [(0,.026,.005,STEEL),(.026,.11,.007,INK),(.11,.119,.007,STEEL),(.119,.16,.008,INK)]:
            f.tube(m,[(u+t,-1.74-t*.51,.70) for t in (a,b)],r,slot)
        # Fiddle and task lamp with flexible neck.
        self.soft(m,(x,-1.59,.673),(1.25,.03,.045),OAK,.014)
        f.lathe(m,x+.548,-2.08,[(.052,.657),(.048,.69),(0,.694)],STEEL)
        f.tube(m,[(x+.548,-2.08,.69),(x+.548,-2.08,1.08),(x+.53,-2.06,1.152),
                  (x+.48,-2.01,1.184),(x+.422,-1.924,1.184)],.012,STEEL)
        f.lathe(m,x+.422,-1.924,[(.065,1.113),(.054,1.167),(.022,1.197),(0,1.197)],DARK,24)
        f.lathe(m,x+.422,-1.924,[(0,1.111),(.055,1.111),(.056,1.116)],'Light',24)

    def companionway(self):
        f,m=self.f,self.m
        for i in range(7):
            x,z=-2.11-i*.145,.025+i*.247
            self.soft(m,(x,0,z),(.25,.94,.067),OAK,.098,.019)
            f.box(m,(x-.091,0,z+.11),(.046,.89,.21),EDGE)
            f.box(m,(x+.114,0,z-.033),(.013,.768,.009),'Light')
            for u in (.049,.074):
                f.box(m,(x+u,0,z+.034),(.009,.78,.003),DARK)
        for s in (-1,1):
            f.slab(m,[(-2,-.1),(-3.09,-.1),(-3.09,1.97),(-2, .38)],s*.49,.059,OAK)
            f.tube(m,[(-2.18,s*.463,.55),(-2.18,s*.463,.84),(-2.92,s*.463,2.02),(-3.06,s*.463,2.06)],.022,STEEL)

    def machinery(self,x,y,a,b):
        """Insulated machinery bay under the centre cockpit, reached from the port passage."""
        f,m = self.f,self.m
        for s in (-1,1):
            v=y+s*.208
            f.box(m,(x,v,.015),(a,.093,.183),STEEL)
            for u in (-.65,.08,.65):
                f.lathe(m,x+u,v,[(.07,.071),(.07,.18),(.053,.206),(0,.213)],DARK)
        self.soft(m,(x,y,.41),(1.19,.42,.56),'Instrument',.071,.024)
        self.soft(m,(x,y,.72),(1.21,.45,.139),DARK,.065,.042)
        for i in range(6):
            u=x-.47+.183*i
            self.soft(m,(u,y,.788),(.144,.37,.045),DARK,.023)
            f.tube(m,[(u,y-.03,.77),(u,y-.23,.787),(u-.054,y-.254,.738),(u-.054,y-.254,.35)],.013,STEEL)
            f.lathe(m,u,y+.082,[(.024,.8),(.024,.835),(0,.835)],STEEL,8)
        f.ttube(m,[(x-.46,y,.38),(x-.68,y,.38),(x-.78,y,.32),(x-.86,y,.29)],[.211,.211,.111,.065],STEEL,20)
        f.tube(m,[(x-.85,y,.29),(-5.83,.15,.006)],.039,STEEL)
        for r in (.21,.151,.076):
            f.ring(m,(x+.602,y,.42),(1,0,0),r,.016,STEEL,28)
        for i in range(2):
            u=x+.16+.175*i
            f.lathe(m,u,y-.264,[(.058,.32),(.073,.35),(.073,.55),(.065,.58),(0,.58)],WHITE,16)
        f.tube(m,[(x+.56,y+.12,.57),(x+.56,y+.12,1.06),(x+.48,y+.12,1.16),(-5.73,y+.12,1.16),
                  (-5.81,y+.12,1.07),(-5.81,y+.12,.51)],.064,DARK,14)
        for u in (-5.64,-4.97,-4.30,-3.63):
            f.ring(m,(u,y+.12,1.16),(1,0,0),.064,.009,STEEL,16)
        for i in range(7):
            f.box(m,(-5.65+i*.39,.58,.76),(.38,.03,1.57),IVORY)
        for i in range(3):
            f.lathe(m,-5.75,-.52+i*.245,[(.098,-.08),(.098,.75),(.07,.79),(0,.79)],WHITE,18)
            f.tube(m,[(-5.75,-.52+i*.245,.79),(-5.75,-.52+i*.245,1.38)],.01,STEEL)
        for i in range(9):
            f.box(m,(-5.2+i*.23,-.37,-.095),(.201,.49,.011),STEEL)

    def interior(self):
        f,m = self.f,self.m
        # The carpeted sole follows the turn of the bilge at every station.
        sole = [(x,sample(self.section(x),-.105)-.028) for x in between(-8.58,6.65,76)]
        for (a,c),(b,d) in zip(sole,sole[1:]):
            f.oface(m,[(a,-c,-.105),(a,c,-.105),(b,d,-.105),(b,-d,-.105)],IVORY,(0,0,1))
        # Shape the ceiling round the stair opening and the underside of the cockpit.
        for x0,x1,w,z,a in [(-8.23,-8.16,1.67,2.19,0),(-8.16,-7.35,1.67,2.19,.43),(-7.35,-6.55,1.67,2.19,0),
                            (-6.55,-3.08,1.38,1.565,0),(-3.08,-1.71,1.67,2.19,.527),(-1.71,-1.07,1.67,2.19,0),
                            (-1.07,-.58,.87,2.19,0),(-1.07,-.58,1.67,2.19,1.33),(-.58,.79,1.67,2.19,0)]:
            for s in (-1,1):
                for j in range(6):
                    v=a+(w-a)*(j+.5)/6
                    self.soft(m,((x0+x1)/2,s*v,z),(x1-x0,(w-a)/6-.004,.041),IVORY,.008,.005)
                if z<1.8:
                    f.box(m,((x0+x1)/2,s*w,(z+1.80)/2),(x1-x0,.041,abs(z-1.80)+.06),OAK)
                else:
                    # Recessed backer behind the longitudinal seams.
                    f.box(m,((x0+x1)/2,s*(a+w)/2,2.212),(x1-x0,w-a,.012),EDGE)
                    if w>1:
                        f.box(m,((x0+x1)/2,s*w,z-.016),(x1-x0,.093,.07),OAK)
        for s in (-1,1):
            f.tube(m,[(-2.75,s*.63,2.18),(-2.68,s*.63,2.09),(.39,s*.63,2.09),(.46,s*.63,2.18)],.022,OAK,12)
            for x in (-1.7,-.61):
                f.tube(m,[(x,s*.63,2.18),(x,s*.63,2.09)],.018,STEEL)
        # Oak return over the low passage either side of the stairs.
        for s in (-1,1):
            self.soft(m,(-3.037,s*.96,1.887),(.046,.871,.642),OAK,.022)
            self.soft(m,(-3.023,s*.96,1.576),(.062,.875,.058),EDGE)
        self.throw()
        # Radiused door frames and a return rail on the forward bulkhead.
        for s in (-1,1):
            y=-.18+s*.451
            self.soft(m,(.825,y,.858),(.132,.09,1.929),OAK,.044,.014)
            self.soft(m,(.82,y+.024*s,.871),(.122,.019,1.925),EDGE,.009)
            self.soft(m,(.79,s*1.501,.961),(.071,.198,1.723),OAK,.033)
            self.soft(m,(.626,2.03*s,1.262),(.32,.222,1.052),OAK,.055)
            self.louvres(.626,1.911*s,1.283,.226,.783,-s)
            # Ceiling panelling with thin hardwood inlay.
            for i in range(1,6):
                for start,end in [(-1.71,-1.07),(-.58,.79)]:
                    f.box(m,((start+end)/2,s*i*1.67/6,2.171),(end-start,.009,.008),EDGE)
            f.tube(m,[(-1.71,s*1.634,2.099),(.72,s*1.634,2.099)],.009,'Light')
            f.box(m,(-.88,s*1.911,1.816),(3.24,.034,.008),'Light')
        self.soft(m,(.817,-.18,1.821),(.142,.985,.087),OAK,.039)
        # Engine access in the port passage. Seat the rubber seal in a rounded
        # jamb and terminate the sea rail before the opening on each side.
        for u in (-5.55,-4.77):
            self.soft(m,(u,-.736,.728),(.062,.108,1.63),OAK,.029,.013)
            f.tube(m,[(u,-.787,-.08),(u,-.787,1.52)],.01,'Rubber')
            for z in (.201,1.24):
                f.tube(m,[(u,-.79,z),(u,-.806,z)],.024,STEEL,16)
        for a,b in [(-5.872,-5.62),(-4.685,-3.134)]:
            for u in (a,b):
                f.tube(m,[(u,-.758,1.076),(u,-.845,1.076)],.016,STEEL,12)
            f.tube(m,[(a-.016,-.843,1.076),(b+.016,-.843,1.076)],.026,OAK,16)
            f.box(m,((a+b)/2,-.779,-.058),(b-a,.011,.008),'Light')
        self.louvres(-3.949,-.778,.264,1.16,.27,-1)
        for u in (-3.09,-5.91):
            self.soft(m,(u,-1.18,1.545),(.091,.829,.092),EDGE,.038,.02)
        # Matching clock and barometer on the saloon bulkhead.
        for y,angles in [(.66,(.77,2.58)),(1.02,(1.98,))]:
            f.tube(m,[(.82,y,1.45),(.78,y,1.45)],.122,EDGE,36)
            f.tube(m,[(.781,y,1.45),(.765,y,1.45)],.105,IVORY,36)
            f.ring(m,(.767,y,1.45),(1,0,0),.107,.009,STEEL,40)
            for a in between(0,2*pi,12)[:-1]:
                f.tube(m,[(.762,y+r*cos(a),1.45+r*sin(a)) for r in (.077,.093)],.0026,DARK,6)
            for a,r in zip(angles,(.083,.059)):
                f.tube(m,[(.759,y,1.45),(.759,y+r*cos(a),1.45+r*sin(a))],.004,INK,6)
        for x in (-7.5,-4.89,-2.32,-.86,.41,1.95,3.56,5.23):
            for s in (-1,1):
                z=2.159 if x<-6 else (1.542 if x<-3 else (2.17 if x<.85 else self.z(x)-.028))
                f.lathe(m,x,s*.74,[(.072,z),(.066,z-.019),(0,z-.019)],STEEL)
                f.lathe(m,x,s*.74,[(.056,z-.02),(0,z-.021)],'Light')
        for s in (-1,1):
            for x,l,y in [(-7.34,2.20,2.18),(-3.06,2.2,2.38),(-.71,2.52,2.38),(1.96,2.11,2.16)]:
                self.cabinet(x,y*s,l,.34,1.54,.38,-s,4)
                f.box(m,(x,(y-.167)*s,1.325),(l,.102,.045),EDGE)
            # Window sill and horizontal oak strip lining.
            for x in between(-8.32,6.42,67):
                for j in range(5):
                    z=.405+j*.082
                    w=sample(self.section(x),z)
                    f.box(m,(x,s*(w-.063),z),(.22,.051,.078),OAK)
        for k,a,b,c,d in re.findall(r'HR69\((\w+),\s*([-.\d]+),([-.\d]+),([-.\d]+),([-.\d]+)\)',LAYOUT.read_text()):
            a,b,c,d=map(float,(a,b,c,d))
            x,y,l,w=(a+b)/2,(c+d)/2,b-a,d-c
            if k=='Wall':
                top=1.86 if x>.81 else (1.56 if -6.54<x<-3.07 and abs(y)<1.42 else 2.12)
                if max(abs(c),abs(d))>1.68: top=min(top,self.z(x)-.046)
                self.soft(m,(x,y,(top-.12)/2),(l,w,top+.12),OAK,.024)
                self.soft(m,(x,y,-.054),(l+.016,w+.016,.103),EDGE,.022)
                if l<w:
                    for v in (c,d):
                        f.tube(m,[(x,v,-.09),(x,v,top)],.037,EDGE)
            elif k in ('Double','Bunks'):
                self.bedding(k,x,y,l,w)
            elif k in ('Chair','Seat'):
                self.seating(k,x,y,l,w)
            elif k in ('Sink','Stove','Fridge','Vanity'):
                self.galley(k,x,y,l,w)
            elif k=='Engine':
                self.machinery(x,y,l,w)
            elif k=='WC':
                f.lathe(m,x,y,[(.12,-.1),(.096,.07),(.172,.245),(.17,.27),(0,.27)],WHITE,18)
                f.ring(m,(x,y,.29),(0,0,1),.145,.024,WHITE,24)
                self.soft(m,(x,y,.327),(.34,.35,.043),IVORY,.16)
            elif k=='Stairs':
                self.companionway()
            elif k=='Locker':
                self.cabinet(x,y,l,w,.808,1.82,-1 if y>0 else 1,max(1,round(l/.41)))
            elif k in ('Desk','Table','Console'):
                height=.63 if k!='Console' else .56
                self.soft(m,(x,y,height),(l,w,.065),OAK,.12,.024)
                self.outline(m,(x,y,height-.009),(l-.009,w-.009),EDGE,.011,.12)
                if k=='Table':
                    for u in (x-.46,x+.46):
                        self.soft(m,(u,y,.233),(.19,.45,.76),EDGE)
                        self.soft(m,(u,y,-.062),(.32,.58,.08),OAK)
                    for v in (-.24,.24):
                        f.box(m,(x,y+v,.665),(l-.05,.005,.003),EDGE)
                    # Centre leaf and inlaid lift-out bar lid.
                    self.soft(m,(x,y,.663),(.586,.296,.006),EDGE,.042,.002)
                    self.soft(m,(x,y,.666),(.58,.29,.005),OAK,.04,.002)
                    f.ring(m,(x+.224,y,.67),(0,0,1),.022,.003,STEEL,22)
                    for u in (x-.46,x+.46):
                        self.soft(m,(u,y,.564),(.236,.511,.114),OAK,.035,.021)
                        self.soft(m,(u,y,-.024),(.306,.583,.038),EDGE,.022,.011)
                else:
                    self.cabinet(x,y,l-.02,w-.045,.208,.64,1 if y<0 else -1,2)
                    if k=='Desk' and x>-4:
                        self.soft(m,(x,-2.12,.94),(.92,.125,.52),DARK)
                        f.box(m,(x,-2.05,.94),(.79,.029,.41),'Instrument')
                        for i in range(10):
                            f.tube(m,[(x-.36+.08*i,-2.05,.72),(x-.36+.08*i,-2.026,.72)],.012,STEEL)
                        self.chart_table(x)
        # Keep the outer joinery on the inboard side of the curved hull, including
        # the bases of the outboard lockers and the forward mattress corners.
        cache={}
        for v in m.bm.verts:
            x,y,z=v.co
            key=round(x,3)
            if key not in cache: cache[key]=self.section(x)
            sec=cache[key]
            width=max(.001,sample(sec,z)-.026)
            v.co.y=max(-width,min(width,y))
            # Leave the raised headliner inside the coachroof, including its end
            # returns. The lower clamp is only for joinery out under the side decks.
            if x>.81 or x < -8.245 or abs(y)>1.74: v.co.z=min(z,self.z(x)-.034)
            if -6.548<x<-3.082 and abs(y)<1.38: v.co.z=min(v.co.z,1.58)

    def build(self):
        self.shell()
        self.deck()
        self.cockpit()
        self.appendages()
        self.mouldings()
        self.interior()
        return self.z(1.25), (-7.04,2.375,1.12), [self.m.finish(),self.g.finish(),self.wheel()]
