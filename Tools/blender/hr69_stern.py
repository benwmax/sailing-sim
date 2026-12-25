"""Veyrholm stern. The two Gallery poses share their hardware with the moving stern."""
from math import cos, sin, pi
from mathutils import Vector as V
from rig_hardware import Fittings, X, Y, Z, STEEL, ALLOY, BLACK, RUBBER, CARBON
from hr69_deck import Deck, GRP, TEAK, SIDES, arc, bend

# Height, half width. The two lower chamfers clear the turn of the bilge.
MOUTH = [(.451,1.352),(.455,1.393),(.467,1.431),(.634,1.773),(.658,1.803),(.694,1.817),
         (.729,1.82),(1.521,1.82),(1.56,1.812),(1.592,1.79),(1.614,1.758),(1.622,1.72)]
FACE = -10.96
# Keep these pin centres in step with HR69Platform.h. +X forward, +Y starboard.
HINGE = V((-10.78,0,.45))
RAM_Y = 1.707
HEAD = V((-9.66,0,1.505))
FOOT = V((-11.81,0,.497))


def rake(y,z):
    return .20*(abs(y)/2.6)**3+.11*(abs(y)/2.6)**14+.16*max(0,(1.92-z)/1.70)**3


def across(w,n=40):
    return [w*(2*i/n-1) for i in range(n+1)]


def door_rows():
    for (a,b),(c,d) in zip(MOUTH,MOUTH[1:]):
        n=max(1,round((c-a)/.054))
        for i in range(n):
            yield a+(c-a)*i/n,b+(d-b)*i/n
    yield MOUTH[-1]


class Stern(Deck):
    def build(self):
        self.frame()
        closed=self.f.Mesh('SM_HR69_Transom')
        deployed=self.f.Mesh('SM_HR69_SwimPlatform')
        self.m=closed
        self.k=Fittings(self.f,closed)
        self.door()
        skin_count=len(closed.bm.faces)
        self.boarding_slot()
        with self.parts.record('Deck','SternLifelines',closed):
            for s in SIDES:
                for h in (.3822,.727):
                    self.wire([V((-10.53,s*1.876,1.914+h)),V((-10.736,s*.826,1.918+h))],True)
        self.m=deployed
        self.k=Fittings(self.f,deployed)
        self.show('TenderGarage',self.garage)
        self.show('InflatableTender',self.tender)
        # Keep the gelcoat, lettering and teak on one rigid leaf. The moving
        # mesh is recorded in its horizontal pose, like the two pin centres.
        with self.parts.record('Deck','BathingPlatform',deployed):
            closed.bm.faces.ensure_lookup_table()
            for face in closed.bm.faces[:skin_count]:
                deployed.face([(HINGE.x-(v.co.z-HINGE.z),-v.co.y,HINGE.z+(v.co.x-HINGE.x))
                               for v in face.verts],self.f.SLOTS[face.material_index])
            self.platform()
            for s in SIDES:
                self.mount(FOOT+s*RAM_Y*Y,-Z)
        for s in SIDES:
            self.show('PlatformRam',self.ram,s)
        self.show('BoardingLadder',self.ladder)
        self.show('TelescopicSwimLadder',self.swim_ladder)
        return closed,deployed

    def frame(self):
        # Cut the shell only above the waterline. The afterbody warp in Yacht.mouldings
        # acts on this entire fixed frame and the capping rail after the deck is built.
        h,f,b=self.m,self.f,self.boat
        bottom=b.section(FACE)[0][0]
        # Keep the same subdivisions above and below the opening so the
        # curved gelcoat meets the seal and both quarters without T-junctions.
        low,high=MOUTH[0][0],MOUTH[-1][0]
        widths=dict(door_rows())
        levels=[bottom,.25,.275,.32,.367,.412]+list(widths)+[1.674,1.732,b.z(FACE)-.105,1.87,b.z(FACE)]
        for s in SIDES:
            for a,c in zip(levels,levels[1:]):
                rows=[]
                for z in (a,c):
                    outer=b.section_width(FACE,z)
                    edge=max(low,min(z,high))
                    inner=widths[edge]*outer/b.section_width(FACE,edge)
                    centre=[inner*i/20 for i in range(20)] if c<=low or a>=high else []
                    flank=[inner+(outer-inner)*i/12 for i in range(13)]
                    rows.append([(FACE,s*y,z) for y in centre+flank])
                h.grid(rows,'Topsides',flip=s>0)
        for s in SIDES:
            path=[(FACE,s*w,z) for z,w in door_rows()]
            for z,w in [MOUTH[0],MOUTH[-1]]:
                edge=[(FACE,s*i*w/20,z) for i in range(20)]
                if z<1: path=edge+path
                else: path+=list(reversed(edge))
            for x,d,mat in [(0,.021,'Topsides'),(.021,.084,RUBBER),(.084,.219,GRP)]:
                h.grid([[(u+t,y,z) for u,y,z in path] for t in (x,d)],mat,flip=s>0)
            self.k.line([(x+.015,y,z) for x,y,z in path],.011,RUBBER,10)
            self.k.line([(x+.07,y,z) for x,y,z in path],.026,BLACK,10)
            self.show('SternLouvre',self.louvre,V((FACE,s*1.887,1.36)))
            self.show('TransomSocket',self.socket_cap,V((FACE,s*.803,1.777)))
        self.show('SternGuardRail',self.guard)
        self.show('SternLight',self.light,V((FACE,0,1.78)))
        f.bar(h,[(FACE+.047,y,b.z(FACE)+.01) for y in across(2.58,46)],[(.094,.041)]*47,TEAK)

    def guard(self):
        # The two outer gates open independently of the braced centre rail.
        k=self.k
        feet=[V((-10.736,s*.826,1.918)) for s in SIDES]
        for p in feet:
            self.socket(p)
            q=p+.193*X-.004*Z
            self.socket(q)
            k.line([q+.021*Z,p+.51*Z],.013,STEEL,12)
        a,b=feet
        k.line(bend([a,a+.727*Z,b+.727*Z,b],.099),.016,STEEL,14)
        k.line([p+.3822*Z for p in feet],.013,STEEL,12)
        k.line([(-10.736,0,1.915),(-10.736,0,2.645)],.014,STEEL)
        self.socket(V((-10.736,0,1.918)))
        self.soft((-10.736,0,2.661),(.107,.132,.021),STEEL,.026)
        self.soft((-10.736,0,2.695),(.093,.121,.06),BLACK,.022,.012)
        for j in range(3):
            self.soft((-10.783,0,2.683+j*.012),(.012,.095,.01),GRP,.005,.003)

    def louvre(self,p):
        k=self.k
        k.line([p+y*Y+z*Z for y,z in self.f.rounded(-.049,-.191,.049,.191,.048,6)],.006,STEEL,8,True)
        self.soft(p+.008*X,(.021,.093,.379),BLACK,.01)
        for i in range(-10,11):
            self.f.bar(self.m,[p-.004*X+s*.04*Y+i*.016*Z for s in SIDES],[(.013,.007)]*2,STEEL,8)

    def socket_cap(self,p):
        k=self.k
        k.turn(p,-X,[(-.007,0),(-.007,.066),(.008,.066),(.014,.062),(.014,0)])
        k.bush(p-.017*X,X,.05,.041,.011,RUBBER)
        k.turn(p,-X,[(.013,.04),(.022,.042),(.027,.038),(.027,0)],STEEL,28)
        k.bush(p-.021*X+.044*Z,Y,.009,.004,.049)
        for a in arc(4,pi/4)[:-1]:
            self.screw(p-.014*X+.055*(Y*cos(a)+Z*sin(a)),-X)

    def light(self,p):
        k=self.k
        self.soft(p-.024*X,(.073,.232,.117),GRP,.034,.022)
        k.turn(p,-X,[(.051,.055),(.064,.055),(.066,.049),(.066,0)],BLACK)
        k.bush(p-.07*X,X,.05,.036,.019)
        k.turn(p,-X,[(.066,.038),(.087,.036),(.092,.029),(.096,0)],GRP,28)
        for s in SIDES:
            self.screw(p-.06*X+s*.082*Y,-X)

    def door(self):
        import bpy
        f,m=self.f,self.m
        rows=[]
        for z,w in door_rows():
            # Carry the seal clearance across every row. Insetting only the
            # two edges folds the small radii back over their neighbours.
            low,high=MOUTH[0][0],MOUTH[-1][0]
            height=low+.011+(z-low)*(1-.022/(high-low))
            rows.append([V((FACE,y,height)) for y in across(w-.017)])
        m.grid(rows,'Topsides',flip=True)
        # The back face is planar, with a slight rebate below the teak.
        rear=HINGE.x-.009
        inside=[[V((rear,p.y,p.z)) for p in row] for row in rows]
        m.grid(inside,'Topsides')
        for i in (0,-1):
            m.grid([rows[i],inside[i]],'Topsides',flip=i!=0)
            m.grid([[row[i] for row in rings] for rings in (rows,inside)],'Topsides',flip=i==0)
        for s in SIDES:
            for y in (.664,1.168):
                self.soft((FACE-.003,s*y,.49),(.014,.188,.051),STEEL,.006,.004)
                self.k.bush((FACE-.009,s*y,.472),Y,.016,.008,.153)
            p=V((FACE,s*1.583,1.486))
            self.k.bush(p,-X,.033,.019,.012)
            self.k.turn(p,-X,[(.004,.02),(.005,0)],RUBBER)
            self.k.bolt(p+.003*-X,-X,.011,True)
        font=bpy.data.curves.new('Transom legend','FONT')
        font.body='Veyrholm 69'
        font.align_x='CENTER'
        font.align_y='CENTER'
        font.space_character=1.04
        font.resolution_u=6
        ob=bpy.data.objects.new('Yard lettering',font)
        bpy.context.collection.objects.link(ob)
        bpy.context.view_layer.update()
        me=ob.to_mesh()
        scale=min(1.93/ob.dimensions.x,.215/ob.dimensions.y)
        for face in me.polygons:
            f.oface(m,[(FACE-.006,me.vertices[k].co.x*scale,1.13+me.vertices[k].co.y*scale) for k in face.vertices],
                    'CoveStripe',-X)
        ob.to_mesh_clear()
        bpy.data.objects.remove(ob,do_unlink=True)
        bpy.data.curves.remove(font)
        for vert in m.bm.verts:
            if abs(vert.co.x-rear)>.0001:
                vert.co.x+=rake(vert.co.y,vert.co.z)

    def boarding_slot(self):
        self.soft((-10.952,1.2135,1.777),(.03,.556,.120),STEEL,.012)
        self.soft((-10.969,1.2135,1.777),(.006,.535,.105),BLACK,.003)

    def garage(self):
        k=self.k
        self.boarding_slot()
        # Lined well, sliding cradle and two roller tracks under the tender.
        self.soft((-9.709,0,.416),(2.34,3.005,.094),GRP,.11)
        self.soft((-9.642,0,1.666),(2.268,3.69,.119),GRP,.044)
        self.soft((-8.675,0,1.077),(.122,3.658,1.258),GRP,.054)
        for s in SIDES:
            self.soft((-9.717,1.846*s,1.115),(2.184,.082,1.041),GRP,.032)
            self.f.bar(self.m,[(-9.717,s*1.384,.423),(-9.717,s*1.835,.65)],
                       [(2.259,.091)]*2,GRP,16)
            self.soft((-9.738,.758*s,.475),(2.186,.092,.023),ALLOY,.012)
            self.soft((-9.738,.758*s,.485),(2.18,.055,.009),BLACK,.004)
            self.soft((HEAD.x,s*RAM_Y,1.576),(.207,.136,.066),GRP,.032)
            self.mount(HEAD+s*RAM_Y*Y,Z)
            self.soft((-9.67,s*.254,.465),(2.328,.022,.006),RUBBER,.008,.002)
            self.soft((-9.663,.757*s,.566),(1.274,.066,.174),ALLOY,.026)
            for x in (-10.224,-9.143):
                self.k.sheave((x,s*.758,.558),Y,.071,.086,.011,BLACK,20)
            self.soft((-9.684,1.191*s,1.595),(.683,.072,.027),ALLOY,.021)
            self.soft((-9.684,1.191*s,1.582),(.654,.05,.016),GRP,.017)
        self.soft((-10.292,0,.616),(.095,2.127,.135),STEEL,.021)
        for i in range(-5,6):
            self.k.bolt((-10.34,i*.189,.615),-X,.013)
        for y in (-.456,0,.456):
            self.soft((-8.763,y,1.368),(.081,.421,.338),GRP,.03)
            self.k.bush((-8.808,y,1.456),X,.032,.015,.013)

    def tender(self):
        k=self.k
        # Athwartships, bow to starboard. Circular sections carry the rub strakes
        # and the seat patches around the bow without seams at the corners.
        points=[]
        for s in SIDES:
            side=[(s*.514,y,z,r) for y,z,r in [(-1.639,1.034,.031),(-1.598,1.031,.116),
                  (-1.507,1.03,.192),(-1.394,1.03,.232),(-1.194,1.03,.238),(.574,1.03,.238),(.90,1.052,.237)]]
            points+=side if s<0 else list(reversed(side))
            if s<0:
                points+=[(.514*cos(t),.9+.549*sin(t),1.052+.081*sin(t),.237) for t in arc(20,pi,-pi)[1:-1]]
        pts=[V((x-9.698,y,z)) for x,y,z,r in points]
        normals=[]
        for i,p in enumerate(pts):
            n=Z.cross(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized()
            normals.append(n)
        rows=[]
        for p,n,(_,y,z,r) in zip(pts,normals,points):
            rows.append([p+r*(n*cos(t)+Z*sin(t)) for t in arc(32)])
        self.m.grid(rows,'NonSkid')
        for z,r,mat in [(-.058,.011,BLACK),(-.019,.026,ALLOY),(.018,.009,CARBON)]:
            k.line([p+n*(w-.003)+z*Z for p,n,(_,y,h,w) in zip(pts,normals,points)],r,mat,10)
        for s in SIDES:
            x=-9.698+.514*s
            for y in (-1.153,.906):
                for d,w,mat in [(0,.055,ALLOY),(.049,.012,CARBON)]:
                    k.bush((x,y+d,1.031 if y<0 else 1.052),Y,.241,.235,w,mat,32)
            for y in (-.919,.673):
                p=V((x,y,1.251))
                k.turn(p,Z,[(-.016,.061),(.024,.059),(.028,.034),(.047,.026),(.047,0)],RUBBER,16)
                k.bush(p+.053*Z,Y,.021,.013,.024,STEEL,16)
            k.line([V((x,-.919+1.592*i/18,1.305-.028*sin(pi*i/18))) for i in range(19)],.009,BLACK)
            for y in (-1.314,1.02):
                p=V((x+.222*s,y,1.119 if y<0 else 1.159))
                self.soft(p,(.041,.25,.081),ALLOY,.019)
                k.line(bend([p-.091*Y,p-.091*Y+.042*s*X,p+.091*Y+.042*s*X,p+.091*Y],.033),.014,RUBBER)
            self.soft((-9.698,s*.418,1.151),(1.07,.201,.047),ALLOY,.02)
        self.soft((-9.698,-.115,.849),(1.078,2.39,.331),GRP,.315,.131)
        self.soft((-9.698,-1.266,1.034),(.822,.04,.533),ALLOY,.019)
        for y in (-.592,.471):
            k.line(bend([(-10.49,y,1.005),(-10.485,y,1.294),(-10.154,y,1.311),
                         (-9.203,y,1.313),(-8.913,y,1.258),(-8.912,y,.669),
                         (-10.48,y,.669),(-10.49,y,1.005)],.223),.009,'Rope',10)
            self.soft((-10.49,y,1.005),(.022,.045,.108),STEEL,.01)

    def mount(self,p,heel):
        # Lugs and pin stay on the surface they are bolted to.
        k=self.k
        self.soft(p+.049*heel,(.171,.115,.014),STEEL,.018,.005)
        for j in SIDES:
            k.lens(p+j*.026*Y,heel,Y,.047,.023,.041,.012,STEEL,.01)
            for i in SIDES:
                k.bolt(p+.041*heel+j*.035*Y+i*.058*X,-heel,.007,True)
        k.clevis(p,Y,.009,.071)

    def ram(self,s):
        # A telescoping cylinder fits in the side channel when fully retracted.
        # Capture the port pieces once. Unreal instances them on both sides.
        k=self.k
        top,base=HEAD+s*RAM_Y*Y,FOOT+s*RAM_Y*Y
        d=(base-top).normalized()
        with self.parts.record('Deck','PlatformCylinder',self.m):
            k.lens(top,d,Y,.073,.023,.017,.027,STEEL,.01)
            k.turn(top,d,[(.055,0),(.055,.017),(.083,.037),(.126,.037),(.13,.032),
                          (.875,.032),(.884,.038),(.909,.038),(.914,.033),(.914,.025),(.862,.025)],STEEL,28)
            k.bush(top+.914*d,d,.028,.023,.015,BLACK)
            k.line(bend([top+.084*d,top+.12*d-.071*Z,top+.234*d-.074*Z,top+.76*d-.05*Z,
                         top+.879*d-.03*Z],.052),.006,BLACK)
        with self.parts.record('Deck','PlatformSleeve',self.m):
            k.turn(top,d,[(.888,.023),(1.541,.023),(1.545,.028),(1.574,.028),
                          (1.58,.023),(1.58,.015),(1.544,.015)],STEEL,28)
            k.bush(top+1.581*d,d,.021,.014,.012,BLACK)
        with self.parts.record('Deck','PlatformPiston',self.m):
            k.lens(base,-d,Y,.073,.023,.017,.027,STEEL,.01)
            k.turn(base,-d,[(.047,0),(.047,.019),(.068,.02),(.082,.014),(.824,.014),(.824,0)],STEEL,20)

    def cassette(self,p):
        # Flush slide-out swim ladder cassette, separate from the ladder onto the deck.
        self.soft(p-.006*Z,(.221,.544,.011),BLACK,.097,.004)
        self.soft(p-.004*Z,(.211,.535,.012),TEAK,.094,.004)
        self.soft(p-.003*Z,(.149,.482,.014),STEEL,.069,.004)
        for s in SIDES:
            q=p+.164*s*Y+.004*Z
            self.k.bush(q,Z,.041,.029,.006)
            self.k.turn(q,Z,[(.002,.03),(.003,0)],BLACK)
            self.k.line([q+.005*Z+.02*(X*sin(a)+Y*cos(a)) for a in arc(20)[:-1]],.004,STEEL,8,True)
        p=V((-11.934,0,.375))
        self.soft(p,(.017,.483,.108),STEEL,.008)
        self.soft(p-.008*X,(.015,.452,.083),RUBBER,.007)

    def swim_ladder(self):
        k=self.k
        # The narrow ladder slides out at the centre of the trailing edge.
        hinge=V((-12.068,0,.375))
        axis=V((-.172,0,-1)).normalized()
        with self.parts.record('Deck','SwimLadderSlide',self.m):
            self.slide(hinge,.184)
        with self.parts.record('Deck','SwimLadderHandles',self.m):
            for s in SIDES:
                p=hinge+s*.184*Y
                k.line(bend([p+.087*X,p+.087*X+.255*Z,p+.013*X+.298*Z],.049),.013,STEEL,14)
                k.bush(p+.087*X+.126*Z,Z,.017,.012,.162,BLACK)
        self.stages('Swim',hinge,axis,.184,.263,.254,.315)

    def slide(self,hinge,width):
        k=self.k
        for s in SIDES:
            p=hinge+s*width*Y
            k.lens(p,X,Y,.207,.027,.026,.032,STEEL,.01)
            k.clevis(p,Y,.009,.062)

    def stages(self,name,hinge,axis,width,pitch,tread,length):
        # Each rung travels with its own pair of nested tubes and end collars.
        k=self.k
        for j in range(4):
            with self.parts.record('Deck',name+'LadderStage'+str(j+1),self.m):
                for s in SIDES:
                    p=hinge+s*width*Y
                    if j==0:
                        for t in SIDES:
                            k.lens(p+t*.022*Y,axis,Y,.071,.023,.02,.009,STEEL,.01)
                    q=p+axis*(.039+j*pitch)
                    r=.021-.003*j
                    end=length-.039
                    k.turn(q,axis,[(0,r),(end-.027,r),(end-.021,r+.003),(end-.004,r+.003),
                                   (end,r),(end,0)],STEEL,18)
                    k.bush(q+(end-.017)*axis,axis,r+.004,r,.013,BLACK,16)
                    if j==3:
                        k.turn(q+axis*end,axis,[(-.029,.017),(-.024,.022),(0,.022),(0,0)],RUBBER)
                p=hinge+axis*(tread+j*pitch)
                k.line([p+s*width*Y for s in SIDES],.014,STEEL,14)
                if name=='Swim':
                    self.soft(p+.012*Z,(.067,.323,.022),BLACK,.01)
                    for i in (-1,0,1):
                        self.f.box(self.m,p+i*.016*X+.024*Z,(.006,.311,.003),RUBBER)
                else:
                    self.soft(p+.017*Z,(.091,.444,.024),ALLOY,.009)
                    for i in (-1,0,1):
                        self.soft(p+.03*Z+i*.024*X,(.015,.414,.006),RUBBER,.006,.002)
                    for s in SIDES:
                        k.bolt(p+s*.25*Y,s*Y,.008,True)

    def platform(self):
        f,m,k=self.f,self.m,self.k
        p=V((-11.36,0,.442))
        # Taper the inlay into the bevelled lower corners of the door.
        for inset,z,slot in [(0,.001,RUBBER),(.007,.003,TEAK),(.06,.004,RUBBER),(.065,.006,TEAK)]:
            path=[(-.527+inset,-1.65+inset),(-.497+inset,-1.695+inset),
                  (.273-inset,-1.695+inset),(.503-inset,-1.248+inset),(.503-inset,1.248-inset),
                  (.273-inset,1.695-inset),(-.497+inset,1.695-inset),(-.527+inset,1.65-inset)]
            ring=[p+x*X+y*Y+z*Z for x,y in path]
            f.oface(m,ring,slot,Z)
            m.grid([[q-t*Z for q in ring+[ring[0]]] for t in (.009,0)],slot)
        for j in range(-20,21):
            end=.438-max(0,abs(j)*.078-1.183)*.515
            f.box(m,p+.078*j*Y+.007*Z+(end-.462)*.5*X,(end+.462,.004,.002),BLACK)
        self.show('SwimLadderCassette',self.cassette,p-.284*X+.015*Z)
        for s in SIDES:
            for y in (.664,1.168):
                t=V((HINGE.x,y*s,HINGE.z))
                self.soft(t,(.17,.197,.014),STEEL,.021)
                k.clevis(t+.009*Z,Y,.008,.176)
                for j in (-1,0,1):
                    k.bush(t+.01*Z+j*.056*Y,Y,.016,.008,.053,STEEL)
                for dx in SIDES:
                    for dy in SIDES:
                        self.screw(t+.062*dx*X+.073*dy*Y+.007*Z)

    def ladder(self):
        hinge=V((-10.997,1.2135,1.777))
        axis=V((-.440,0,-1.327)).normalized()
        with self.parts.record('Deck','BoardingLadderSlide',self.m):
            self.slide(hinge,.2375)
        self.stages('Boarding',hinge,axis,.2375,.320,.246,.438)
