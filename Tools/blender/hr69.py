"""Design 1396. Hull sections in metres from BoatExport, joinery from HR69Layout.inl.
Called by build_fleet.py. See docs/hr69 for the plans, photo key and reconstruction notes.
"""
from bisect import bisect_left
from math import cos, sin, pi
from pathlib import Path
import re
import json
import boat_packs
import moulded
import glazing as gl
from hr69_rig import Rig
from hr69_deck import Deck
from hr69_stern import Stern, rake
import hr69_helm
import ropework as rope
from hr69_inventory import Inventory
from upholstery import panel_grid, drape, PILLOW
from hr69_joinery import Joinery, X, Y, Z

from mathutils import Vector

STEEL, DARK, GRP, TEAK = 'Stainless', 'BlackPlastic', 'Deck', 'Teak'
OAK, EDGE, FABRIC, IVORY, INK, WHITE = 'Oak', 'Edge', 'Slate', 'Linen', 'Marine', 'Porcelain'
GLASS = 'Glazing'
PORTS = [(-7.73,.94), (-1.15,1.80), (2.34,1.11), (5.58,1.03)]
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
        self.parts = Inventory(self)
        self.rig = Rig(self)
        self.g = fleet.Mesh('SM_HR69_Glass')
        self.m = fleet.Mesh('SM_HR69_Interior')
        self.joinery = Joinery(self)
        cabin = list(json.loads(Path(__file__).with_name('hr69_cabin.json').read_text()))
        boat_packs.PACKS['HR69Cabin'] = cabin
        helm = list(json.loads(Path(__file__).with_name('hr69_helm.json').read_text()))
        boat_packs.PACKS['HR69Helm'] = helm
        fleet.SLOTS.extend(cabin+helm+[GLASS])
        self.sections = fleet.CFG['sections']
        self.xs = [x for x, _ in self.sections]
        self.sheer = [(x, row[-1][1]) for x, row in self.sections]
        self.breadth = [(x, row[-1][0]) for x, row in self.sections]

    def section(self, x):
        i = min(max(1, bisect_left(self.xs, x)), len(self.xs)-1)
        a, b = self.sections[i-1], self.sections[i]
        t = (x-a[0]) / (b[0]-a[0])
        return [(mix(l[1], r[1], t), mix(l[0], r[0], t)) for l, r in zip(a[1], b[1])]

    def section_width(self, x, z):
        return sample(self.section(x),z)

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
        xs = sorted(set(self.xs + [-9.96,-9.78] + [x+s*w/2 for x,w in PORTS for s in (-1,1)]))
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
                port = next(((c,w) for c,w in PORTS if abs(x-c) < w/2), None)
                for j in range(len(l)-1):
                    points = [(u,v*s,z) for u,v,z in [l[j],r[j],r[j+1],l[j+1]]]
                    slot = {20:'Bootstripe',22:'Bootstripe',24:'Bootstripe',33:'CoveStripe'}.get(j, 'Antifouling' if j < 20 else 'Topsides')
                    if j==33 and x < -9.78:
                        if r[0][0] == -9.78:
                            f.oface(h,points[1:],slot,(0,s,0))
                            points = [points[0],points[1],points[3]]
                        slot='Topsides'
                    if port and j in (28,29):
                        cx,width=port
                        gl.pane(f,self.g,points,(0,s,0),gl.HULL,
                                lambda u,v,z: ((u-cx)/width+.5,(z-.83)/.40))
                    else:
                        f.oface(h,points,slot,(0,s,-.1))
                        if -8.65 < x < 6.75 and 16 <= j < 35:
                            f.oface(self.m,[(a,b-s*.035,c) for a,b,c in points],OAK if j < 28 else IVORY,(0,-s,0))
            # The Gallery camera faces the starboard fittings at its initial angle.
            # The bright edge below the blue band runs out short of the stem.
            land = sorted(set([-9.77, -9.71, -9.65, 7.63, 7.715, 7.8] +
                              [x for x in xs if -9.65 < x < 7.63]))
            self.parts.deck('GelcoatRubbingStrake' if s > 0 else None, moulded.rubbing_strake, f, h, s, land,
                            self.section_width, self.z, .337)
            deck = Deck(self)
            deck.show('HullOutlet' if s > 0 else None, deck.hull_outlet, -4.40, s, 1.287)
            for x, z in [(-4.275,1.287), (-4.18,1.287), (-.89,.647), (7.10,1.416),
                         (7.24,1.416), (2.846,.41), (2.94,.41), (3.034,.41)]:
                deck.hull_outlet(x, s, z, .017)
            for cx,width in PORTS:
                frame = f.rounded(cx-width/2,.83,cx+width/2,1.23,.034)
                self.parts.deck('PortlightReveal' if s > 0 else None, moulded.portlight, f, h, s, self.section_width,
                                cx, 1.03, width, .40, .034)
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
        gear=Deck(self)
        spring=5.97
        def plank(u,v):
            if u>spring and v:
                v=max(.054,v-(self.w(spring)-self.w(u)))
            return min(v,self.w(u))
        xs = sorted(set(self.xs+[-8.42,.95]+[x+q*l/2 for x,y,l,w in hatches for q in (-1,1)]))
        rail_stations=sorted(set(xs+[spring]))
        for s in (-1,1):
            for a,b in zip(xs,xs[1:]):
                x = (a+b)/2
                inner = 1.92 if -8.42 < x < .95 else 0
                gaps = [(y-w/2,y+w/2) for cx,y,l,w in hatches if abs(cx-x)<l/2]
                ys = sorted(set([inner,3]+[y for i in range(1,36) for y in (i*.085,i*.085+.005) if y>inner]+
                                [v for g in gaps for v in g if v>inner]))
                # Split only the walking surface where the planks start to spring
                # inwards. The headliner below follows the original hull stations.
                spans=[(a,spring),(spring,b)] if a<spring<b else [(a,b)]
                for start,end in spans:
                    for c,d in zip(ys,ys[1:]):
                        if c >= max(self.w(min(spring,start)),self.w(min(spring,end))): break
                        pane = any(lo <= (c+d)/2 <= hi for lo,hi in gaps)
                        if pane: continue
                        slot = DARK if int((c+d)/2/.085) and (c+d)/2%.085<.005 else TEAK
                        f.oface(h,[(u,s*plank(u,v),self.z(u)) for u,v in
                                   [(start,c),(end,c),(end,d),(start,d)]],slot,(0,0,1))
                if -8.6 < x < 6.7:
                    for c,d in zip(ys,ys[1:]):
                        if c >= max(self.w(a),self.w(b)): break
                        if any(lo <= (c+d)/2 <= hi for lo,hi in gaps): continue
                        f.oface(self.m,[(u,s*min(v,self.w(u)),self.z(u)-.028) for u,v in
                                [(a,c),(b,c),(b,d),(a,d)]],IVORY,(0,0,-1))
            f.bar(h,[(x,s*(self.w(x)-.041),self.z(x)+.024) for x in rail_stations],
                  [(.085,.063)]*len(rail_stations),TEAK)
            for x,y,l,w in hatches:
                if not y and s<0: continue
                self.parts.cabin('HatchTrimAndLatches',self.joinery.hatch,x,y*s,l,w)
                with self.parts.record('Deck','SkylightFrameAndDogs',h,self.g):
                    gear.hatch(x,s*y,l,w)
                    gl.pane(f,self.g,[(x+dx*l,s*y+dy*w,self.z(x+dx*l)+.012)
                                     for dx,dy in [(-.5,-.5),(.5,-.5),(.5,.5),(-.5,.5)]],(0,0,1),
                            gl.ROOF,lambda u,v,z: ((u-x)/l+.5,(v-s*y)/w+.5))
        gear.nibbing(spring)
        gear.furniture()
        gear.rails()
        gear.bow()
        self.transom,self.platform=Stern(self).build()

    def mouldings(self):
        # Round the transom quarters, with a slight rake below the garage door.
        # Only the aft overhang changes. No station at or below the waterline moves.
        for mesh in (self.h,self.g):
            for vert in mesh.bm.verts:
                x,y,z=vert.co
                if x< -10.54:
                    t=min(1,(-10.54-x)/.42)
                    vert.co.x+=t*t*rake(y,z)
                # Fillet the four corners of the coachroof, including the return
                # and the trim. Keep a constant flat land for the hatch surrounds.
                if z>2.02 and abs(y)>1.32 and abs(y)<1.93:
                    for end,sign in [(-8.23,-1),(.79,1)]:
                        dist=sign*(x-end)
                        if -.37<dist<.22:
                            vert.co.x-=sign*.19*((dist+.37)/.54)**2*((abs(y)-1.32)/.55)**3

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
                def address(x,y,z):
                    t=(1.92-abs(y))/.148
                    return ((x-mix(a,b,t))/(mix(c,d,t)-mix(a,b,t)),(t-low)/(high-low))
                normal=Vector((0,s,.148/(2.262-self.z((a+c)/2)))).normalized()
                for i in range(1,len(path)-1):
                    gl.pane(f,self.g,[path[0],path[i],path[i+1]],normal,gl.CABIN,address)
                gl.frame(h,path,normal,gl.PORT)
                if n in (5,7):
                    cx=-3.30 if n==5 else -.27
                    frame=[point(x,t) for x,t in f.rounded(cx-.23,.27,cx+.23,.79,.084,6)]
                    self.parts.deck('OpeningPort' if s>0 else None,gl.opening_port,f,h,frame,normal)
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
                    normal=Vector((sign,0,abs(top-x)/(2.262-self.z(x)))).normalized()
                    if pane:
                        with self.parts.record('Deck','ForwardCabinLight' if sign>0 and i==5 else None,h,self.g):
                            gl.pane(f,self.g,q,normal,gl.CABIN,
                                    lambda px,y,z: ((y/(1.92-.148*(px-x)/(top-x))-a)/(b-a),((px-x)/(top-x)-t)/(u-t)))
                            gl.frame(h,gl.soften(q,.035),normal,gl.PORT)
                            if sign>0:
                                gl.opening_hardware(f,h,q,normal)
                    else:
                        # The three forward lights sit in one dark bonded surround.
                        joint=sign>0 and i in (2,4) and t==.07
                        f.oface(h,q,DARK if joint else GRP,normal)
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
                # A radiused white lip above the blue inlay. Both corners roll
                # continuously into the vertical faces at the glazing sill.
                crown = moulded.arc(-.042,.048,.016,180,90) + moulded.arc(.042,.048,.016,90,0)
                profiles.append([rim(-.058,-.01)] + [rim(*p) for p in crown] +
                                [rim(.058,.026),rim(.058,max(-.131,2.308-z)),
                                 rim(.058,2.293-z),rim(-.058,2.293-z),rim(-.058,-.01)])
            h.grid(profiles,GRP,flip=s>0,slot_fn=lambda i,j:'CoveStripe' if j==len(crown)+1 else GRP)
            # Side panes meet at the narrow swept mullion seen in the broadside photo.
            panes=[(Vector((x,s*y,z+.06)),Vector((a,s*b,3.50-.04*b*b)))
                   for (x,y,z),(a,b) in zip(stations[2:],heads)]
            for j,(foot,head) in enumerate(panes[:4]):
                axis=Vector((1,0,.34)) if j==3 else Vector((0,s,.12))
                if j!=0:
                    gl.bar(f,h,foot-.027*axis,head-.027*axis,axis,.078,.058,GRP)
                gl.bar(f,h,foot,head,axis,.058,.035,DARK)
            for i,j in [(0,1),(1,2),(2,3)]:
                a,b=panes[i]
                c,d=panes[j]
                outward=Vector((0,s,.1) if i<2 else (1,.42*s,.34))
                with self.parts.record('Deck','WindscreenPane' if i==2 and s>0 else None,h,self.g):
                    gl.shield(f,h,self.g,(a,b,d,c),outward)
            a,b=panes[3]
            mount=(Vector((a.x,0,a.z)),Vector((b.x,0,b.z)),Vector((0,s,0)))
            gl.wiper(f,h,*mount,links=False)
            self.wiper_mounts.append(mount)
            f.tube(h,[(-4.58,s*1.27,3.55),(-4.52,s*1.27,3.635),(-2.81,s*1.27,3.635),(-2.75,s*1.27,3.55)],.016,STEEL)
            for x in (-4.51,-3.68,-2.82):
                f.tube(h,[(x,s*1.27,3.549),(x,s*1.27,3.622)],.011,STEEL)
        # Use the same opening for the seals, the stays and the hinge mounts.
        a,b=panes[3]
        q=[(v.x,sign*v.y,v.z) for sign,v in ((-1,a),(1,a),(1,b),(-1,b))]
        with self.parts.record('Deck','CentreWindscreen',h,self.g):
            gl.shield(f,h,self.g,[q[0],q[3],q[2],q[1]],Vector((1,0,.35)),wiped=True)
            gl.opening_hardware(f,h,q,Vector((1,0,.35)),stay=True)
        # Rolled perimeter and two flush, transparent sliding panels.
        ys=sorted(set(between(-1.59,1.59,30)+[-.85,-.05,.05,.85]))
        for y,v in zip(ys,ys[1:]):
            def section(w,z):
                return [(x,w,z-.04*w*w) for x in [-5.01+.28*(w/1.59)**6,-4.23,-2.92,-2.125-.38*(w/1.59)**6]]
            for z,up in [(3.493,-1),(3.60,1)]:
                lo,hi=section(y,z),section(v,z)
                for j in range(3):
                    if j==1 and .05<abs((y+v)/2)<.85:
                        # The sliding panel below follows the crown between these cuts.
                        continue
                    f.oface(h,[lo[j],lo[j+1],hi[j+1],hi[j]],GRP,(0,0,up))
            for j,sign in [(0,-1),(3,1)]:
                rows=[]
                for w in (y,v):
                    x,_,z=section(w,3.5465)[j]
                    rows.append([(x+sign*.055*cos(t),w,z+.0535*sin(t)) for t in between(-pi/2,pi/2,9)])
                h.grid(rows,GRP,flip=sign>0)
        for s in (-1,1):
            self.parts.deck('HardtopDripEdge' if s > 0 else None, moulded.drip_edge, f, h, s, -4.73, -2.505,
                            1.59, 3.5465-.04*1.59**2, .107)
            for x in (-4.73,-2.505):
                self.soft(h,(x,1.584*s,3.446),(.108,.109,.107),GRP,.053,.05)
            edge=f.rounded(-4.23,-.40,-2.92,.40,.047,6)
            def rim(x,y,z):
                v=y+.45*s
                return (x,v,z-.04*v*v)
            with self.parts.record('Deck','SlidingRoofLight' if s>0 else None,h,self.g):
                gl.slider(f,h,edge,rim)
                for j in range(10):
                    gl.pane(f,self.g,[rim(x,-.4+.08*v,3.60) for x,v in
                            [(-4.23,j),(-2.92,j),(-2.92,j+1),(-4.23,j+1)]],Z,gl.ROOF,
                            lambda x,y,z: ((x+4.23)/1.31,(y-.45*s)/.80+.5))
            for x in (-4.62,-3.58,-2.7):
                y=1.10*s
                f.lathe(h,x,y,[(.053,3.45),(.05,3.431),(.041,3.428),(0,3.428)],STEEL)
                f.lathe(h,x,y,[(.039,3.427),(0,3.425)],GRP)

    def winch(self,s,tag):
        f,h=self.f,self.h
        x,y=-4.94,s*2.04
        with self.parts.record('Deck','PrimaryWinch',h):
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
            base = Vector((x,y,2.285))
            d, scale = .018, 1.12
            # Both primaries turn clockwise. Tangent from the car, in plan.
            start = rope.entry_angle(base,self.rig.genoa_lead(s),scale,d)
            # The port tail comes off inboard. On starboard it turns aft
            # before crossing to the keeper. Leave room under the stripper.
            release = pi/2 + (-.60 if s<0 else .27)
            arm = release + (.735 if s<0 else .76)
            f.kit_part('Winch70',*base,yaw=arm,scale=scale)
            wrap = rope.winch70(base,Z,X,scale,d,start,release,4)
            f.socket('JibWinch_'+tag,wrap[0])
            # Keeper fixed into the aft coaming. Lead from the stripper to
            # the first bight, over the keeper, then through the hank.
            top = Vector((x-.492,1.823*s,2.337))
            f.tube(h,[top-.142*s*Y-.056*Z,top-.122*s*Y-.019*Z,
                      top+.098*s*Y-.019*Z,top+.114*s*Y+.012*Z],.010,STEEL)
            coil = rope.hank(top,-X,s*Y,-Z,d,.145,.401,5)
            # A slack tail leaves on the jaw tangent, then runs down to
            # the keeper. A cubic keeps the port and starboard leads fair.
            depart = .231*(wrap[-1]-wrap[-2]).normalized()
            blend = rope.tail_curve(wrap[-1],top,depart,-.170*X)
            phase = rope.braid(h,wrap[:-1]+blend+coil[1:],d,rope.SHEET)
            with self.parts.record('Deck','WhippedFigureEight',h):
                a = coil[-1]
                b = a-.115*X+.025*s*Y-.150*Z
                lead = rope.fair([a,a-.039*X+.003*s*Y-.006*Z,a-.087*X+.013*s*Y-.037*Z,
                                  b+.050*Z,b],6)
                rope.stopper(h,lead,-X,s*Y,-Z,d,rope.SHEET,phase)

        self.parts.deck('GenoaTrackAndCar',self.rig.genoa_car,s)
        for i in range(3):
            f.kit_part('Clutch',-4.61,s*(1.51+.062*i),2.31,pi)
        self.parts.deck('ChainplatesAndTurnbuckles',self.rig.chainplates,s,tag)
        for x in (-3.05,0.0,4.16):
            f.kit_part('Scupper',x,s*(self.w(x)-.102),self.z(x),s*pi/2)

    def cockpit(self):
        f,h = self.f,self.h
        self.coachroof()
        for s,tag in [(-1,'P'),(1,'S')]:
            # Coaming tops and the aft and forward returns around the well.
            self.parts.deck('CockpitCoaming', moulded.coaming, f, h, s, -6.56, -3.08,
                            1.373, 1.615, .695, .337, .044, .080)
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
                with self.parts.record('Deck','EscapeHatch' if x<-6 else 'SaloonSkylight',h,self.g,self.m):
                    q=[(left,c,2.315),(right,c,2.315),(right,d,2.315),(left,d,2.315)]
                    gl.pane(f,self.g,q,Z,gl.ROOF,lambda u,v,z: ((u-left)/(right-left),(v-c)/(d-c)))
                    gl.frame(h,[(u,v,2.315) for u,v in f.rounded(left,c,right,d,.045,7)],Z,gl.HATCH)
                    for p,r in zip(q,q[1:]+q[:1]):
                        h.face([p,r,(*r[:2],2.166),(*p[:2],2.166)],GRP)
                    self.outline(self.m,(x,(d+c)/2,2.168),(right-left,d-c),OAK,.02,.033)
                    for y in (c+.11,d-.11):
                        hardware=Deck(self)
                        hardware.hinge(Vector((left,y,2.331)))
                        stud=Vector((right-.036,y,2.315))
                        hardware.k.turn(stud,Z,[(-.032,.012),(.002,.012),(.003,.023),(.010,.023),(.014,.018),(.014,0)],DARK,20)
                        hardware.screw(stud+.014*Z,Z,.007)
                        gl.bar(f,h,stud-.028*Z,stud-Vector((.071,0,.047)),Z,.018,.012,DARK)
            f.box(h,(x,(edge+1.71)/2,2.27),(right-left,1.71-edge,.08),GRP)
        f.box(h,(-6.57,0,1.96),(.044,2.8,.69),GRP)
        for s in (-1,1):
            f.tube(h,[(-7.96,s*1.54,2.31),(-7.90,s*1.54,2.38),(-7.41,s*1.54,2.38),(-7.35,s*1.54,2.31)],.017,STEEL)
            f.bar(h,[(-7.27,s*1.54,2.32),(-7.39,s*1.49,2.32),(-7.43,s*1.37,2.32),(-7.43,s*1.26,2.32)],[(.09,.07)]*4,'CoveStripe')
            f.box(h,(-2.395,1.12*s,2.27),(1.37,1.18,.08),GRP)
            f.box(h,(-3.06,s*.96,1.96),(.04,.88,.69),GRP)
            f.tube(h,[(-3.11,s*.54,1.65),(-3.11,s*.54,2.39),(-1.73,s*.54,2.39)],.026,STEEL)
        cockpit=hr69_helm.Cockpit(self)
        self.wiper_mounts=[]
        with self.parts.record('Deck','CockpitHardtop',h,self.g,cockpit.m) as hardtop:
            self.hardtop()
            cockpit.show('HardtopTrimAndLights',cockpit.hardtop_trim)
        for mount in self.wiper_mounts:
            gl.wiper(f,hardtop,*mount,mounts=False)
        with self.parts.record('Deck','WindscreenWiper') as assembled:
            gl.wiper(f,assembled,*self.wiper_mounts[-1])
        with self.parts.record('Deck','WiperLink') as link:
            gl.wiper_link(f,link)
        with self.parts.record('Deck','WiperBlade') as blade:
            gl.wiper_blade(f,blade)
        self.console=cockpit.build()
        self.traveller = self.parts.deck('TravellerRail',self.rig.traveller)
        f.socket('LazySheetVia',(1.64,0,2.51))

    def furling_gear(self,m):
        """Heel collar, deck organisers, mast track and halyard winches."""
        f=self.f
        self.parts.deck('MastWinchesAndHalyardOrganisers',self.rig.mast_heel)
        # The two lips of the in-mast slot rise from the flared fairlead.
        # Leave the saddle and vang backing plates clear below the feed.
        for s in (-1,1):
            f.tube(m,[(1.091,s*.079,4.39),(1.092,s*.079,30.03)],.017,'Aluminium')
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
                self.parts.deck('SweptSpreader',self.rig.spreader,m,z,pt,level,s,meshes=[m])
                f.socket(('SpreaderTip_' if level==1 else f'Spreader{level}_')+tag,pt,'Mast')
        f.bar(m,[(1.35,0,8.11),(1.96,0,8.12)],[(.31,.06),(.28,.06)],STEEL)
        f.lathe(m,1.8,0,[(.22,8.14),(.28,8.18),(.28,8.36),(.21,8.41),(0,8.43)],'Aluminium',28)
        self.parts.deck('MastheadCrane',self.rig.masthead,m,meshes=[m])

    def boom(self):
        return self.rig.boom()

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
            # Keep the yarn aligned with the pillow, including tilted checks.
            tex=[[(s*a*.5,t*b*.5) for s in uv] for t in uv]
            panel_grid(m,grid,slot,tex,PILLOW,flip=(sign<0)!=stand,slot_fn=pattern if check else None)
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
               (-.148,.467),(-.08,.458),(.018,.453),(.052,.427),(.061,.341),(.067,.267)]
        def warp(u,v,z):
            fullness=min(1,abs(z-.83)*3+.19)
            fold=(.008*sin(10*u+3*z)+.003*sin(22*u+4*z)+.015*u*u)*fullness
            return (-.797+.225*u+.028*z,v-fold,z+.024+.007*sin(12*u+.5)+.008*u)
        us=between(-1,1,40)
        rows=[[warp(u,v,z) for u in us] for v,z in shape]
        drape(m,rows,INK,slot_fn=lambda i,j: IVORY if j in (3,6,33,36) or i in (0,12) else INK)
        for edge in (0,-1):
            f.tube(m,[row[edge] for row in rows],.004,INK,6)
        for i,(x,y,z) in enumerate(rows[0]):
            f.tube(m,[(x,y,z),(x+.006*sin(i),y-.012,z-.043-.009*cos(i))],.003,IVORY,5)

    def louvres(self,x,y,z,w,h,side):
        self.joinery.vent(Vector((x,y,z)),side*Y,w,h)

    def seating(self,x,y,a,b):
        m,j=self.m,self.joinery
        self.soft(m,(x,y,.092),(a-.043,b-.065,.39),OAK,.064)
        self.soft(m,(x,y,.28),(a,b,.057),EDGE,.062)
        count=max(1,round(max(a,b)/.64))
        along=a>=b
        for k in range(count):
            u=x+a*((k+.5)/count-.5) if along else x
            v=y if along else y+b*((k+.5)/count-.5)
            l,w=(a/count-.009,b) if along else (a,b/count-.009)
            j.pad((u,v,.364),X,Y,l,w,.148,roll=.047)
            if along and y>1:
                j.pad((u,v+b/2-.07,.63),X,Z,l,.55,.165,roll=.051,lean=.21)
            elif abs(y)<.3:
                j.pad((u,v-b/2+.081,.593),-X,Z,l,.434,.139,roll=.047,lean=.16)
            elif x>0:
                j.pad((x+a/2-.076,v,.63),-Y,Z,w,.55,.154,roll=.046,lean=.18)
        if abs(y)<.3:
            self.soft(m,(x,y-b/2,.515),(a,.056,.512),OAK,.024,lean=-.16)
            self.louvres(x,y-b/2+.025,.108,.48,.124,-1)
            self.throw()
        if along and y>1:
            for i,u in enumerate((x-a*.32,x+a*.283)):
                self.textile(u,y+.027,.632,.401,.399,.176,IVORY if not i else INK,
                             stand=True,lean=.38,yaw=.117 if i else -.118,check=bool(i))
            self.louvres(x,y-b/2+.022,.103,a*.64,.164,-1)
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
        self.parts.cabin('GalleyMixer' if double else 'BasinMixer',self.joinery.mixer,
                         (u,foot,.809),side,double)

    def galley(self,kind,x,y,a,b):
        f,m,j=self.f,self.m,self.joinery
        if kind=='Fridge':
            j.icebox(x,y,a,b)
            return
        side=-1 if y>1.3 else 1
        y0=y+side*(b/2+.011)
        if kind in ('Sink','Vanity'):
            j.cabinet(x,y,a-.02,b,.267,.724,side,max(1,round(a/.52)))
            self.basins(x,y,a,b,side,kind=='Sink')
            f.box(m,(x,y+side*(b/2-.021),.694),(a-.009,.036,.142),OAK)
            if kind=='Vanity':
                j.vanity(x,y,a,b,side)
                return
            self.soft(m,(-2.666,y,.792),(.054,b+.059,.107),OAK,.024,.012)
            for i in range(3):
                j.door((-2.66,y,.052+i*.227),X,b-.036,.222,pull=.04,hand=0)
            spans=[(-3.77,-2.635)]
        else:
            self.soft(m,(x,y,.328),(a,b,.848),OAK,.022)
            self.soft(m,(x,y,.778),(a+.014,b+.028,.06),WHITE,.023)
            self.parts.cabin('ElectricOvenAndCooktop',j.electric_range,x,y,b)
            self.parts.cabin('SpiceRack',j.pantry,x)
            j.door((x,y-b/2,.068),-Y,.724,.245,pull=.061,hand=0)
            # A narrow stack of five drawers between the cooker and the corner.
            for i in range(5):
                j.door((-3.61,y-b/2,.026+i*.157),-Y,.332,.151,pull=.017,hand=0)
            for i in range(3):
                j.door((-2.267,y-b/2,.079+i*.263),-Y,.782,.256,pull=.071,hand=0)
            for i in range(3):
                self.soft(m,(-2.533+i*.251,y,.81),(.242,.386,.008),WHITE,.017,.002)
                f.ring(m,(-2.533+i*.251,y-.13,.815),Z,.017,.0028,STEEL,18)
            spans=[(-3.77,x-.37),(x+.37,x+a/2)]
        for start,end in spans:
            self.soft(m,((start+end)/2,y0,.793),(end-start,.045,.103),OAK,.021,.012)
            f.box(m,((start+end)/2,y0,.834),(end-start,.048,.006),EDGE)
        f.box(m,(x,y0,-.038),(a-.12,.012,.008),'Light')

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
        k=self.joinery.k
        for i in range(7):
            x,z=-2.11-i*.145,.025+i*.247
            self.soft(m,(x,0,z),(.25,.94,.067),OAK,.098,.019)
            f.box(m,(x-.091,0,z+.11),(.046,.89,.21),EDGE)
            f.box(m,(x+.114,0,z-.033),(.013,.768,.009),'Light')
            for side in (-1,1):
                k.bolt((x+.063,side*.408,z+.033),Z,.009,True)
            for u in (.049,.074):
                f.box(m,(x+u,0,z+.034),(.009,.78,.003),DARK)
        for s in (-1,1):
            f.slab(m,[(-2,-.1),(-3.09,-.1),(-3.09,1.97),(-2, .38)],s*.49,.059,OAK)
            k.line([(-2.18,s*.463,.55),(-2.18,s*.463,.784),(-2.19,s*.463,.837),
                    (-2.919,s*.463,1.993),(-2.952,s*.463,2.028),(-2.996,s*.463,2.041),
                    (-3.063,s*.463,2.041)],.022,STEEL,14)
            k.turn((-2.18,s*.463,.578),Z,[(-.043,.04),(.001,.04),(.016,.026)],STEEL,18)
            k.turn((-3.053,s*.463,2.041),X,[(-.024,.047),(.002,.047),(.017,.026)],STEEL,18)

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
        self.joinery.service_bay(x,y)

    def table(self,k,x,y,l,w):
        f,m=self.f,self.m
        height=.63
        self.soft(m,(x,y,height),(l,w,.065),OAK,.12,.024)
        self.outline(m,(x,y,height-.009),(l-.009,w-.009),EDGE,.011,.12)
        if k=='Table':
            for u in (x-.46,x+.46):
                self.soft(m,(u,y,.233),(.19,.45,.76),EDGE)
                self.soft(m,(u,y,-.062),(.32,.58,.08),OAK)
            for v in (-.24,.24):
                f.box(m,(x,y+v,.665),(l-.05,.005,.003),EDGE)
                for dx in (-.534,.534):
                    q=Vector((x+dx,y+v,.665))
                    self.soft(m,q,(.082,.036,.003),STEEL,.005,.001)
                    self.joinery.k.turn(q,X,[(-.042,.003),(.042,.003)],STEEL,10)
                    for side in (-1,1):
                        for end in (-1,1):
                            self.joinery.k.bolt(q+end*.03*X+side*.011*Y+.002*Z,Z,.003,True)
            # Centre leaf and inlaid lift-out bar lid.
            self.soft(m,(x,y,.663),(.586,.296,.006),EDGE,.042,.002)
            self.soft(m,(x,y,.666),(.58,.29,.005),OAK,.04,.002)
            f.ring(m,(x+.224,y,.67),(0,0,1),.022,.003,STEEL,22)
            for u in (x-.46,x+.46):
                self.soft(m,(u,y,.564),(.236,.511,.114),OAK,.035,.021)
                self.soft(m,(u,y,-.024),(.306,.583,.038),EDGE,.022,.011)
        else:
            self.joinery.cabinet(x,y,l-.02,w-.045,.208,.64,1 if y<0 else -1,2)
            if x>-4:
                self.soft(m,(x,-2.12,.94),(.92,.125,.52),DARK)
                f.box(m,(x,-2.05,.94),(.79,.029,.41),'Instrument')
                for i in range(10):
                    f.tube(m,[(x-.36+.08*i,-2.05,.72),(x-.36+.08*i,-2.026,.72)],.012,STEEL)
                self.chart_table(x)
                self.parts.cabin('VHFAndBreakerPanel',self.joinery.radio,x)
            else:
                self.joinery.dressing_table(x)

    def interior(self):
        f,m = self.f,self.m
        joinery,show=self.joinery,self.parts.cabin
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
        # Radiused door frames and a return rail on the forward bulkhead.
        for s in (-1,1):
            y=-.18+s*.451
            self.soft(m,(.825,y,.858),(.132,.09,1.929),OAK,.044,.014)
            self.soft(m,(.82,y+.024*s,.871),(.122,.019,1.925),EDGE,.009)
            self.soft(m,(.79,s*1.501,.961),(.071,.198,1.723),OAK,.033)
            self.soft(m,(.626,2.03*s,1.262),(.32,.222,1.052),OAK,.055)
            self.louvres(.626,1.911*s,1.283,.226,.783,-s)
            if s<0:
                joinery.door((.82,-1.041,1.379),-X,.407,.625,hand=-1,slots=True)
                self.soft(m,(.779,-1.082,.619),(.092,.86,.063),OAK,.028)
            # The stepped pelmet carries the valance light below the deck edge.
            self.soft(m,(-.705,s*2.1,1.798),(2.485,.268,.075),OAK,.029)
            f.box(m,(-.702,s*1.981,1.758),(2.422,.018,.008),'Light')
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
        show('BulkheadClock',joinery.dial,(.82,.66,1.45),True)
        show('Barometer',joinery.dial,(.82,1.02,1.45),False)
        for x in (-7.5,-4.89,-2.32,-.86,.41,1.95,3.56,5.23):
            for s in (-1,1):
                z=2.159 if x<-6 else (1.542 if x<-3 else (2.17 if x<.85 else self.z(x)-.028))
                with self.parts.record('Cabin','RecessedDownlight',m):
                    f.lathe(m,x,s*.74,[(.072,z),(.066,z-.019),(0,z-.019)],STEEL)
                    f.lathe(m,x,s*.74,[(.056,z-.02),(0,z-.021)],'Light')
        for s in (-1,1):
            for x,width in PORTS:
                show('PortlightLining' if x>4 else None,joinery.portlight,x,width,s)
            for x,l,y in [(-7.34,2.20,2.18),(-3.06,2.2,2.38),(-.71,2.52,2.38),(1.96,2.11,2.16)]:
                show('OverheadLocker' if x==-.71 else None,joinery.cabinet,x,y*s,l,.34,1.54,.38,-s,4)
                self.soft(m,(x,(y-.167)*s,1.331),(l,.112,.049),OAK,.018)
                f.box(m,(x,(y-.199)*s,1.305),(l-.061,.014,.007),'Light')
            # Window sill and horizontal oak strip lining.
            for i in range(5):
                z=.405+i*.082
                path=[(x,s*(self.section_width(x,z)-.063),z) for x in between(-8.44,6.54,68)]
                f.bar(m,path,[(.051,.078)]*len(path),OAK,12)
        joinery.owners_suite()
        joinery.forward_suite()
        joinery.bathrooms()
        joinery.trim()
        for k,a,b,c,d in re.findall(r'HR69\((\w+),\s*([-.\d]+),([-.\d]+),([-.\d]+),([-.\d]+)\)',LAYOUT.read_text()):
            a,b,c,d=map(float,(a,b,c,d))
            x,y,l,w=(a+b)/2,(c+d)/2,b-a,d-c
            if k=='Wall':
                top=self.z(x)-.031 if x>.81 else (1.56 if -6.54<x<-3.07 and abs(y)<1.42 else 2.12)
                # The engine-room bulkhead stops under the companionway sill.
                # Its centre lies just forward of the well, its aft edge inside it.
                if a < -3.08 <= b and c < 0 < d: top=1.56
                if max(abs(c),abs(d))>1.68: top=min(top,self.z(x)-.046)
                self.soft(m,(x,y,(top-.12)/2),(l,w,top+.12),OAK,.024)
                self.soft(m,(x,y,-.054),(l+.016,w+.016,.103),EDGE,.022)
                if l<w:
                    for v in (c,d):
                        f.tube(m,[(x,v,-.09),(x,v,top)],.037,EDGE)
            elif k in ('Double','Bunks'):
                name='OwnerBerth' if x<0 else 'ForwardBerth' if x>4 else 'TwinBunks' if k=='Bunks' else 'GuestBerth'
                show(name,joinery.berth,k,x,y,l,w)
            elif k=='Chair':
                show('SaloonRecliner',joinery.recliner,x,y,l,w)
            elif k=='Seat':
                name='SaloonSettee' if y>1 and l>w and x>-2 else 'CentreBench' if abs(y)<.3 else None
                show(name,self.seating,x,y,l,w)
            elif k in ('Sink','Stove','Fridge','Vanity'):
                name=dict(Sink='TwinGalleySinks',Stove='GalleyRange',Fridge='RefrigeratorDrawers',
                          Vanity='VanityAndMirror')[k]
                show(name,self.galley,k,x,y,l,w)
            elif k=='Engine':
                show('EngineAndFilters',self.machinery,x,y,l,w)
            elif k=='WC':
                show('MarineToilet',joinery.head,x,y)
            elif k=='Stairs':
                show('CompanionwaySteps',self.companionway)
            elif k=='Locker' and x>-7:
                if x<0:
                    joinery.passage(x,y,l,w)
                else:
                    side=-1 if 0<x<2 else 1
                    show('HangingLocker',joinery.cabinet,x,y,l,w,.808,1.82,side,max(1,round(l/.41)))
            elif k=='Console':
                with self.parts.record('Cabin','DrinksCabinet',m,self.g):
                    joinery.drinks(x,y,l,w)
            elif k in ('Desk','Table'):
                name='SaloonTable' if k=='Table' else 'NavigationDesk' if x>-4 else 'DressingTable'
                show(name,self.table,k,x,y,l,w)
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
        return self.z(1.25), (-7.04,2.375,1.12), [self.m.finish(),self.g.finish(),hr69_helm.wheel(self.f),self.console,
            self.transom.finish(),self.platform.finish(),self.traveller,self.rig.sheet_block(),self.rig.sheet_block(lower=True)]
