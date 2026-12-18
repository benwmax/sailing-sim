"""Veyrholm 69. Cabin fittings in boat metres, positive Y to starboard.

Vertical fronts are specified by their centre on the substrate and a normal
pointing into the room. The same construction then fits either hand of a
locker, the companionway, a forward-facing drawer or a transverse bulkhead.
"""
from math import sin, cos, pi, exp, sqrt
from mathutils import Vector
from rig_hardware import Fittings, X, Y, Z, STEEL, BLACK, RUBBER, ALLOY

OAK, EDGE, CLOTH, LINEN, NAVY = 'Oak', 'Edge', 'Slate', 'Linen', 'Marine'
WHITE, LIGHT, SCREEN = 'Porcelain', 'Light', 'CabinWindow'


class Joinery:
    def __init__(self, yacht, mesh=None):
        self.yacht = yacht
        self.f, self.m = yacht.f, mesh if mesh is not None else yacht.m
        self.k = Fittings(self.f, self.m)
        self.show = yacht.parts.cabin

    def soft(self, *args, **kwargs):
        self.yacht.soft(self.m, *args, **kwargs)

    def box(self, *args):
        self.f.box(self.m, *args)

    def front(self, p, n, width, height, depth, slot, r=.012, bevel=.003):
        """Radiused face, including the narrow bevel that catches the valance light."""
        p = Vector(p)
        u = Z.cross(n)
        w,h = width/2,height/2
        r = min(r,w*.94,h*.94)
        e = min(bevel,depth*.45,r*.67)
        rings=[]
        for d,t in [(0,0),(depth-e,0),(depth,e)]:
            corners=self.f.rounded(-w+t,-h+t,w-t,h-t,r-t,4)
            row=[p+u*a+Z*b+d*n for a,b in corners]
            rings.append(row+[row[0]])
        self.m.grid(rings,slot)
        self.f.oface(self.m,rings[-1][:-1],slot,n)
        self.f.oface(self.m,rings[0][:-1],slot,-n)

    def latch(self,p,n):
        self.show('ChromePushLatch',self.push_button,Vector(p),n)

    def push_button(self,p,n):
        # Flush push button, recessed black socket and a double rolled escutcheon.
        self.k.turn(p,n,[(-.006,0),(-.006,.018),(.001,.021),(.003,.021),
                         (.005,.018),(.005,.014),(.001,.013)],STEEL,20)
        self.k.turn(p,n,[(.002,0),(.002,.014),(.004,.014),(.004,0)],BLACK,16)
        self.k.turn(p,n,[(.003,.008),(.011,.008),(.012,.011),(.015,.012),
                         (.018,.011),(.019,.008),(.019,0)],STEEL,20)

    def door(self,p,n,w,h,*,hand=1,pull=None,hinges=False,slots=False):
        p=Vector(p)
        u=Z.cross(n)
        # A dark, narrow reveal in the frame, then a flush veneered panel.
        self.front(p-.002*n,n,w,h,.005,EDGE,.015)
        self.front(p+.002*n,n,w-.008,h-.008,.007,OAK,.012)
        z=pull if pull is not None else (-.19*h if h<.55 else .23*h)
        self.latch(p+hand*u*max(0,w/2-.052)+Z*z+.009*n,n)
        if slots:
            for block in (-1,1):
                for j in range(2):
                    self.front(p+n*.009+u*block*w*.221+Z*(h/2-.022-.014*j),n,
                               .412*w,.007,.0018,EDGE,.003)
        if hinges:
            for v in (-.34,.34):
                q=p-u*hand*(w/2-.005)+v*h*Z+.009*n
                self.front(q,n,.021,.056,.003,STEEL,.004)
                self.k.turn(q+.004*n,Z,[(-.032,0),(-.032,.005),(.032,.005),(.032,0)],STEEL,10)
                self.k.bush(q+.004*n,Z,.006,.004,.021,STEEL,10)

    def vent(self,p,n,w,h):
        # Recessed individual blades, with a chamfered lip over the opening.
        p=Vector(p)
        self.front(p,n,w,h,.003,EDGE)
        count=max(3,round(h/.018))
        step=h/count
        for j in range(count):
            q=p+n*.002+Z*((j+.5)*step-h*.5)
            self.box(q+.004*n,(w+.002,.009,step*.53),OAK)
            self.box(q+.008*n-.002*Z,(w,.002,step*.27),EDGE)

    def cabinet(self,x,y,a,b,z,h,side,doors):
        self.soft((x,y,z),(a,b,h),OAK,.024)
        n=side*Y
        face=Vector((x,y,z))+n*(b/2)
        # Brochure 15, 17, 26. Louvres occupy fixed side stiles, not the doors.
        high=z>1 and h<.6
        grille=min(.144,a*.10) if high and a>.86 else 0
        if grille:
            for sign in (-1,1):
                self.vent(face+X*sign*(a/2-grille*.5-.025),n,grille,h-.114)
        pitch=(a-.054-2*grille)/doors
        for i in range(doors):
            q=face+X*pitch*(i-(doors-1)/2)
            self.door(q,n,pitch-.004,h-.053,hand=side*(1 if i%2 else -1),
                      slots=h>.9,hinges=h>.9)
            if h>.9:
                self.vent(q+n*.01-Z*(h/2-.158),n,pitch-.086,.175)
        if high:
            self.soft(face-.5*h*Z,(a,.06,.044),OAK,.018)
            self.box(face+.011*n-Z*(h/2+.024),(a-.036,.016,.005),LIGHT)

    def pad(self,p,u,v,a,b,thickness,*,lean=0,tufts=(),slot=CLOTH,roll=.031,welt=None):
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
        # Ease the outside of the guest mattresses into the narrowing hull.
        # Fit the whole seam before sweeping the welt so it stays round.
        guest=u==X and v==Y and 1<p.x<3 and abs(p.y)>1
        def point(s,t,inflate,d):
            dx=s*(A-r+inflate)*(1-.064*t**8)
            dy=t*(B-r+inflate)*(1-.067*s**8)
            pos=p+dx*u+dy*v+(d-lean*dy)*n
            if guest:
                sign=1 if p.y>0 else -1
                inset=max(0.,.214*(pos.x-2.21))
                pos.y-=sign*inset*(.5+.5*sign*t)
            return pos
        def top(s,t):
            x,y=s*(A-r),t*(B-r)
            fullness=(1-s*s)*(1-t*t)
            d=H+.016*fullness+.0016*sin(13*s+5*t)*fullness
            for i,j in tufts:
                dist=(x-i)**2+(y-j)**2
                d-=.024*exp(-dist/.0021)+.011*exp(-dist/.00023)
            return point(s,t,0,d)
        grid=[[top(s,t) for s in us] for t in vs]
        self.m.grid(grid,slot)
        rim=[(s,-1) for s in us[:-1]]+[(1,t) for t in vs[:-1]]
        rim+=[(s,1) for s in reversed(us[1:])]+[(-1,t) for t in reversed(vs[1:])]
        rows=[]
        for angle in (-90,-45,0,20,50,75,90):
            t=angle*pi/180
            h=(H-r)*(-1 if t<=0 else 1)+r*sin(t)
            if angle==20:
                rows.append([point(s,vv,r,H-r) for s,vv in rim+[rim[0]]])
            rows.append([point(s,vv,r*cos(t),h) for s,vv in rim+[rim[0]]])
        self.m.grid(rows,slot)
        self.f.oface(self.m,rows[0][:-1],slot,-n)
        self.k.line(rows[3][:-1],.0034,welt or slot,6,closed=True)
        if welt:
            self.k.line(rows[5][:-1],.0026,welt,6,closed=True)

    def recliner(self,x,y,a,b):
        # Port recliners face the table. The shoulders taper into a tucked lumbar pad.
        self.soft((x,y,.021),(a-.08,b-.07,.254),OAK,.065)
        self.soft((x,y,.151),(a-.065,b-.065,.039),EDGE,.044)
        self.yacht.outline(self.m,(x,y,-.063),(a-.072,b-.062),LIGHT,.009,.049)
        for sign in (-1,1):
            self.box((x+sign*.194,y,.195),(.039,b-.16,.052),BLACK)
            self.k.bush(Vector((x+sign*.196,y+.252,.19)),X,.041,.007,.05,STEEL,16)
            self.soft((x+sign*(a/2-.052),y,.392),(.114,b-.07,.333),CLOTH,.056,.05)
            self.pad((x+sign*(a/2-.052),y,.55),X,Y,.117,b-.14,.067,roll=.016)
        self.pad((x,y+.036,.302),X,Y,a-.15,b-.009,.163,roll=.052)
        self.pad((x,y-.285,.671),-X,Z,a-.09,.763,.176,lean=.224,
                 tufts=[(s*.122,h) for s in (-1,1) for h in (-.053,.16)],roll=.055)
        self.pad((x,y-.292,.918),-X,Z,a-.184,.165,.117,lean=.17,roll=.035)
        self.k.line([(x+dx,y+.328,z) for dx,z in [(-.04,.24),(-.04,.186),(.04,.186),(.04,.24)]],.007,STEEL)

    def drinks(self,x,y,a,b):
        # Oak gallery between the seats with restrained stemware (brochure 14–15).
        self.soft((x,y,.211),(a-.02,b-.033,.623),OAK,.021)
        for i in range(3):
            self.door((x,y+b*.5-.017,.033+i*.19),Y,a-.065,.182,hand=0,pull=.015)
        self.soft((x,y,.537),(a,b,.062),OAK,.045,.014)
        q=Vector((x,y+.024,.726))
        self.soft(q-.126*Y,(a-.024,.231,.33),EDGE,.03)
        self.front(q-.009*Y,Y,a-.056,.261,.012,OAK)
        for s in (-1,1):
            self.soft(q+X*s*(a/2-.027)+Y*.085,(.043,.205,.312),OAK,.015)
        for z in (.59,.887):
            self.soft((x,y+.066,z),(a,.498,.044),OAK,.026,.011)
        self.box(q+Z*.134+Y*.109,(a-.079,.016,.009),LIGHT)
        # Thin tinted bowls share the window draw. Model the polished rim
        # and foot separately so they catch the light inside the cabinet.
        glass=Fittings(self.f,self.yacht.g)
        for dx in (-.085,0,.085):
            g=q+X*dx+Y*.096-.114*Z
            self.k.turn(g,Z,[(0,0),(0,.031),(.003,.033),(.006,.029),(.01,.004),
                            (.076,.004),(.082,.008),(.082,0)],ALLOY,20)
            glass.turn(g,Z,[(.077,0),(.079,.008),(.086,.021),(.1,.035),
                            (.113,.04),(.144,.041),(.16,.038),(.178,.034)],'Glazing',24)
            self.k.bush(g+.178*Z,Z,.035,.033,.0024,ALLOY,24)
        for z in (.683,.768):
            self.k.line([(x-a*.46,y+.197,z),(x+a*.46,y+.197,z)],.004,STEEL)

    def reading_light(self,p,n):
        def assembly():
            k=self.k
            k.turn(p,n,[(-.007,0),(-.007,.042),(.007,.046),(.014,.042),(.016,.016),(.032,.012)],STEEL,24)
            q=p+.061*n
            k.turn(q,Z,[(-.012,.011),(.014,.011),(.019,0)],STEEL,18)
            k.line([p+.018*n,q],.011,STEEL)
            axis=(n-.83*Z).normalized()
            k.turn(q,axis,[(-.018,0),(-.018,.019),(.024,.026),(.032,.038),
                           (.063,.043),(.066,.04),(.066,.035)],STEEL,24)
            k.turn(q,axis,[(.065,.035),(.072,.031),(.076,0)],LIGHT,24)
            k.turn(p-.021*Z,n,[(.015,.007),(.024,.007),(.025,0)],BLACK,12)
        self.show('SwivelReadingLight',assembly)

    def outlet(self,p,n):
        self.show('TwinOutlet',self.sockets,p,n)

    def sockets(self,p,n):
        self.front(p,n,.115,.064,.008,WHITE,.008)
        for s in (-1,1):
            c=p+.027*s*Z.cross(n)+.008*n
            self.k.turn(c,n,[(0,.021),(.003,.021),(.004,0)],BLACK,16)
            for dx in (-.006,.006):
                self.k.turn(c+dx*Z.cross(n),n,[(.003,.003),(.005,.003),(.005,0)],STEEL,8)

    def blanket(self,x,y,z,end,navy):
        """A returned fold at the pillow end, then two layers falling over the rounded foot."""
        # Coordinates measured inboard from the edge. The fringe follows the hanging hem.
        curve=[(-.043,-.19),(-.036,-.076),(-.024,-.011),(.018,.023),(.12,.035),
               (.28,.042),(.469,.041),(.631,.036),(.652,.025),(.653,.012),
               (.644,.005),(.524,.009),(.26,.011),(.065,.009),(.006,.005),
               (-.015,-.024),(-.023,-.084),(-.027,-.173)]
        rows=[]
        # Extra rows next to the hem keep its two woven bands narrow.
        curve[5:5]=[(.199,.039),(.212,.04),(.231,.041),(.239,.041)]
        for d,h in curve:
            row=[]
            for j in range(49):
                u=j/24-1
                fold=.009*sin(6*u+d*7)+.0032*sin(12*u-d*4)+.0024*cos(18*u+3*d)
                skew=d*(.074*u+.041*sin(3*u+.51))
                row.append(Vector((x+end*(d+skew+fold*.48),y+u*.236+.135*d+.028*h,
                                   z+h+fold+.007*u+.012*sin(3*u+2.8)*max(0,-h*5))))
            rows.append(row)
        mat=NAVY if navy else LINEN
        stripe=LINEN if navy else CLOTH
        self.m.grid(rows,mat,flip=end>0,slot_fn=lambda i,j:
                    stripe if j in (2,4,43,45) or i in (5,7) else mat)
        for edge in (0,-1):
            self.k.line([row[edge] for row in rows],.0031,stripe,6)
        for j,q in enumerate(rows[0]):
            self.k.line([q,q-.026*Z+.003*X*cos(j),q-.006*end*X+.008*Y*sin(j)-(.056+.008*cos(j*2))*Z],
                        .0035,stripe if j%4==0 else mat,5)

    def berth(self,kind,x,y,a,b):
        # Owner's cabin has two lengthwise cushions, guest berths have transverse joints.
        owner=x<0
        bunks=kind=='Bunks'
        vip=x>4
        end=1 if vip or bunks else -1
        normal=-end*X
        head=x+end*(a/2-.034)
        foot=x-end*a/2
        self.soft((x,y,.09),(a-.065,b-.058,.39),OAK,.121,.019)
        self.soft((x,y,.303),(a,b,.088),OAK,.114,.017)
        self.yacht.outline(self.m,(x,y,-.049),(a-.066,b-.061),LIGHT,.008,.11)
        self.yacht.outline(self.m,(x,y,.332),(a-.012,b-.01),EDGE,.005,.108)
        if b>1:
            for side in (-1,1):
                p=Vector((foot+end*.032,y+side*(b/2-.175),.048))
                self.k.turn(p,normal,[(-.005,.042),(.006,.045),(.011,.041),(.011,0)],BLACK,20)
            self.door(Vector((foot+end*.032,y,.107)),normal,b-.54,.275,hand=0,pull=.071)
        if bunks:
            self.soft((x,y,1.083),(a,b,.081),OAK,.049,.016)
            for sign in (-1,1):
                self.soft((x+sign*(a/2-.03),y,.994),(.061,b,.107),OAK,.019)
            self.yacht.outline(self.m,(x,y,1.116),(a-.012,b-.01),EDGE,.005,.045)
        for z in ([.425,1.21] if bunks else [.425]):
            if owner:
                for s in (-1,1):
                    self.pad((x,y+s*b*.25,z),X,Y,a,b*.5-.004,.176,
                             tufts=[(u,v) for u in (-.51,.12,.65) for v in (-.185,.185)])
            else:
                for i in (-1,1):
                    self.pad((x+i*.25*a,y,z),X,Y,a/2-.004,b,.176,
                             tufts=[(0,v) for v in (-.32,.32)] if vip else [(0,0)])
            # Horizontal padded headboard courses and a pair of wall-mounted reading lamps.
            for i in range(2 if bunks else 5):
                self.soft((head,y,z+.172+i*.161),(.112,b-.004,.162),CLOTH,.042,.032)
            for side in ([-1,1] if b>1 else [0]):
                v=y+side*b*.245
                self.yacht.textile(head-end*(.221+.021*side),v,z+.249+.009*side,
                                   min(.536,b*.74),.397,.211,LINEN,stand=True,
                                   yaw=-end*pi/2+.117*side,lean=.43+.064*side)
                if not bunks:
                    self.yacht.textile(head-end*(.392+.037*side),v-.012,z+.222-.011*side,
                                       .45 if owner else .418,.362 if owner else .264,.175,
                                       NAVY if owner else CLOTH,stand=True,check=owner,
                                       yaw=-end*pi/2+.182*side+.057,lean=.371-.096*side)
            if bunks:
                self.soft((x-.263,y+.248,z+.031),(1.406,.037,.197),OAK,.018)
                self.soft((x-.263,y+.248,z+.133),(1.416,.044,.024),EDGE,.012)
                self.reading_light(Vector((head-.044,y+.15,z+.36)),normal)
                # Concealed strip beneath the upper bunk or the pelmet.
                h=z+.65 if z<1 else 1.679
                self.soft((x,y-.209,h),(a-.042,.091,.049),OAK,.018)
                self.box((x,y-.18,h-.024),(a-.14,.016,.008),LIGHT)
        if bunks:
            for u in (.59,.99):
                self.k.line([(x+u,y+.301,-.1),(x+u,y+.301,1.275),(x+u,y+.284,1.33),
                             (x+u,y+.225,1.334),(x+u,y+.181,1.266)],.016,STEEL,12)
                for z in (.08,1.138):
                    self.k.bush(Vector((x+u,y+.301,z)),Z,.021,.015,.039,STEEL,16)
            for i in range(4):
                p=Vector((x+.79,y+.301,.132+i*.297))
                self.soft(p,(.398,.088,.037),OAK,.024)
                for d in (-.015,.015):
                    self.box(p+Y*d+Z*.018,(.318,.008,.004),RUBBER)
            return
        if b>1:
            self.show('FringedWoolThrow' if vip else 'StripedBerthThrow',self.blanket,foot,y-.208,.53,end,owner)
            for s in (-1,1):
                mount=6.529 if vip else -8.468
                self.reading_light(Vector((mount,y+s*(b*.5+.079),1.207)),normal)
            self.soft((head,y,1.478),(.135,b+.042,.046),OAK,.019)
            self.box((head-end*.055,y,1.454),(.019,b-.031,.009),LIGHT)
        else:
            self.reading_light(Vector((head+.052,y+.244,1.253)),normal)
            self.blanket(foot,y-.068,.53,end,False)

    def bedside(self,p,n,w,depth):
        # Rounded return, raised fiddle and a separate shallow drawer over a locker.
        p=Vector(p)
        c=p-n*(depth/2)
        self.soft(c+.303*Z,(depth,w,.809),OAK,.042)
        self.soft(c+.715*Z,(depth+.032,w+.035,.064),OAK,.051,.016)
        self.yacht.outline(self.m,c+.75*Z,(depth+.011,w+.015),OAK,.012,.045)
        self.door(p+.239*Z,n,w-.064,.464,pull=.138,hinges=True)
        self.door(p+.573*Z,n,w-.064,.163,pull=0,hand=0)

    def owners_suite(self):
        for s in (-1,1):
            self.show('BedsideCabinet',self.bedside,(-7.987,s*1.155,0),X,.595,.492)
            self.soft((-8.294,s*1.296,1.259),(.446,.39,1.011),OAK,.052)
            self.vent(Vector((-8.287,s*1.098,1.4)),-s*Y,.287,.48)
            self.door((-8.071,s*1.296,1.242),X,.325,.793,slots=True)
            self.soft((-8.495,s*.98,1.178),(.054,.273,.86),OAK)
            self.outlet(Vector((-8.468,s*.974,.891)),X)
        # The TV recess and two access panels face the berth, leaving the doors at either side open.
        with self.yacht.parts.record('Cabin','MediaCabinet',self.m):
            self.soft((-5.963,.065,1.119),(.067,1.747,1.027),OAK,.046)
            self.front((-5.996,.065,1.119),-X,1.612,.889,.026,BLACK,.036)
            self.front((-6.021,.065,1.119),-X,1.54,.817,.005,'Instrument')
            for side in (-1,1):
                self.door((-5.951,.065+.391*side,.305),-X,.774,.585,slots=True,hand=-side)
            self.soft((-5.973,.066,.611),(.111,1.726,.048),OAK,.024)
            self.box((-6.014,.067,1.679),(.018,1.7,.012),LIGHT)
            self.soft((-5.971,.066,1.635),(.11,1.772,.104),LINEN,.047)
        for side in (-1,1):
            self.soft((-7.247,side*1.107,-.099),(1.355,.42,.019),OAK,.072)
            self.soft((-7.247,side*1.107,-.09),(1.276,.367,.011),LINEN,.054)

    def forward_suite(self):
        for s in (-1,1):
            self.show('ForwardNightstand',self.bedside,(6.085,s*.851,0),-X,.308,.491)
            self.cabinet(5.321,s*1.424,.91,.235,1.544,.397,-s,2)
            self.cabinet(6.169,s*1.158,.754,.205,1.544,.397,-s,2)
            self.cabinet(4.504,s*1.608,.704,.214,1.544,.397,-s,2)
            self.soft((6.568,s*.841,1.132),(.077,.336,.796),OAK)
            self.outlet(Vector((6.529,s*.817,.877)),-X)
            # Side shelf below the lights, following the hull into the bow.
            path=[(4.769,s*1.329,.62),(5.489,s*1.185,.62),(6.03,s*.993,.62)]
            self.f.bar(self.m,path,[(.399,.054),(.329,.054),(.255,.054)],OAK,16)
        for i in (-1,0,1):
            self.soft((6.545,.659*i,1.594),(.12,.657,.326),OAK)
            self.door((6.484,.659*i,1.594),-X,.622,.291,slots=True)
        self.soft((4.45,1.153,.62),(.634,.671,.06),OAK,.142,.019)
        self.soft((4.45,1.19,.533),(.54,.53,.119),EDGE,.069)
        self.door((4.45,.924,.537),-Y,.461,.096,pull=0,hand=0)
        self.front((4.128,1.125,1.049),X,.608,.743,.033,OAK)
        self.front((4.161,1.125,1.049),X,.554,.685,.006,STEEL)
        self.outlet(Vector((4.12,.749,.791)),X)

    def portlight(self,x,width,s):
        # Follow the changing hull section so the lining never bridges the aperture.
        def edge(dx,z,inset):
            return Vector((x+dx,s*(self.yacht.section_width(x+dx,z)-inset),z))
        for inset,r,slot in [(.055,.033,WHITE),(.077,.009,EDGE)]:
            path=[edge(dx,z,inset) for dx,z in self.f.rounded(-width/2,.83,width/2,1.23,.047,6)]
            self.k.line(path,r,slot,10,closed=True)
        for i in range(8):
            z=.794-i*.053 if i<5 else 1.273+(i-5)*.049
            path=[edge(u*width,z,.061) for u in (-.54,0,.54)]
            self.f.bar(self.m,path,[(.036,.05)]*3,OAK,8)
        rail=[edge(u*width,1.288,.105) for u in (-.539,0,.539)]
        self.f.bar(self.m,rail,[(.093,.06)]*3,OAK,12)
        self.k.line([p-.027*Z-.024*s*Y for p in rail],.006,LIGHT)
        for side in (-1,1):
            self.k.line([edge(side*width*.452,z,.087) for z in (1.25,1.20,1.183)],.007,STEEL)

    def mixer(self,p,side,galley):
        # Swivel neck, cartridge body, lever, aerator and ceramic indicator.
        k=self.k
        p=Vector(p)
        n=Y*side
        k.turn(p,Z,[(0,.035),(.007,.035),(.009,.029),(.011,.026),
                    (.113,.026),(.118,.024),(.119,0)],STEEL,24)
        k.bush(p+.015*Z,Z,.027,.025,.004,BLACK,20)
        if galley:
            bend=[p+.11*Z]
            for i in range(25):
                t=pi*i/24
                bend.append(p+.096*(1-cos(t))*n+(.216+.096*sin(t))*Z)
            mouth=p+.192*n+.191*Z
            k.line(bend+[mouth],.013,STEEL,18)
            grip=p+.065*Z
            k.turn(grip,X,[(.013,.02),(.032,.02),(.035,.017),(.049,.017),(.051,0)],STEEL)
            k.bush(grip+.035*X,X,.018,.014,.003,BLACK)
            k.line([grip+.043*X,grip+.043*X+.089*Z+.016*n],.006,STEEL)
        else:
            mouth=p+.125*n+.078*Z
            self.soft(p+.061*n+.096*Z,(.034,.148,.024),STEEL,.017)
            self.soft(p+.032*n+.133*Z,(.041,.115,.014),STEEL,.018)
            k.turn(p,Z,[(.116,.023),(.127,.023),(.129,0)],STEEL)
        k.turn(mouth,-Z,[(-.01,.016),(.009,.016),(.013,.014),(.013,0)],STEEL)
        k.bush(mouth-.014*Z,Z,.014,.011,.004,BLACK,18)

    def icebox(self,x,y,a,b):
        p=Vector((x+a/2,y,0))
        self.soft((x,y,.346),(a,b,.891),EDGE,.016)
        self.soft((x,y,.778),(a+.012,b+.021,.06),WHITE,.021)
        self.front(p+.367*Z,X,b-.012,.83,.014,BLACK)
        for z in (.169,.567):
            c=p+z*Z+.014*X
            self.front(c,X,b-.037,.392,.013,STEEL)
            q=c+.013*X+.129*Z
            self.front(q,X,.151,.082,.004,BLACK,.009)
            self.front(q+.004*X,X,.129,.059,.003,ALLOY,.007)
            self.front(q+.011*Z+.008*X,X,.106,.032,.003,BLACK,.004)
            self.soft(q+.012*X+.021*Z,(.025,.122,.014),STEEL,.006)
            self.front(c+.013*X-.154*Z+.271*Y,X,.062,.017,.002,BLACK)
        self.soft((x-.098,y,1.423),(.355,b+.241,.569),OAK,.024)
        for s in (-1,1):
            self.door((x+.08,y+.225*s,1.43),X,.446,.501,hand=s,slots=True)
        self.box((x+.046,y,1.138),(.048,b,.009),LIGHT)
        self.outlet(Vector((x-.26,y,.961)),X)

    def electric_range(self,x,y,b):
        p=Vector((x,y-b/2-.021,.475))
        n=-Y
        self.front(p+.024*Y,n,.731,.545,.024,STEEL,.022)
        self.front(p,n,.685,.371,.012,BLACK,.022)
        self.front(p+.013*n-.036*Z,n,.586,.256,.004,SCREEN,.017)
        self.front(p+.017*n-.036*Z,n,.519,.203,.002,BLACK,.012)
        for i in range(6):
            self.front(p+.02*n+Z*(i*.026-.113),n,.468,.004,.0015,ALLOY,.0015)
        for i in range(5):
            q=p+(.204)*Z+X*(i-2)*.124
            self.k.turn(q,n,[(0,.035),(.006,.035),(.009,.029),(.012,0)],STEEL,24)
            self.k.turn(q,n,[(.01,.026),(.035,.026),(.039,.022),(.04,0)],BLACK,20)
            self.front(q+n*.04+.015*Z,n,.003,.013,.002,WHITE,.001)
            for j in range(-3,4):
                d=(X*sin(j*.63)+Z*cos(j*.63))
                self.k.line([q+.002*n+.038*d,q+.002*n+.044*d],.0014,BLACK,5)
        for s in (-1,1):
            self.k.turn(p+s*.288*X+.133*Z,n,[(0,.018),(.042,.018),(.045,0)],STEEL,16)
            self.k.turn(p+s*.309*X-.22*Z,s*X,[(0,.014),(.033,.014),(.033,0)],BLACK,12)
        self.k.line([p+s*.327*X+.044*n+.134*Z for s in (-1,1)],.013,STEEL,16)
        for i in range(17):
            self.front(p+X*(i-8)*.036-.22*Z,n,.026,.009,.002,BLACK,.004)
        # Glass cooktop, separate burner rings and positive pan rail sockets.
        self.soft((x,y,.817),(.733,.412,.023),BLACK,.027)
        for dx in (-.219,0,.219):
            for radius in (.042,.081,.089):
                self.f.ring(self.m,(x+dx,y,.83),(0,0,1),radius,.0019,ALLOY,36)
        for s in (-1,1):
            q=Vector((x+s*.319,y-b/2,.808))
            self.k.turn(q,Z,[(0,.024),(.016,.024),(.019,.016),(.039,.016)],STEEL,18)
        self.k.line([(x-.319,y-b/2,.836),(x-.319,y-b/2-.018,.864),
                     (x-.3,y-b/2-.04,.875),(x+.3,y-b/2-.04,.875),
                     (x+.319,y-b/2-.018,.864),(x+.319,y-b/2,.836)],.012,STEEL,16)

    def pantry(self,x):
        self.soft((x,2.415,1.078),(1.19,.215,.345),WHITE,.042)
        self.front((x,2.306,1.078),-Y,1.062,.249,.008,LINEN,.041)
        self.soft((x,2.298,.958),(1.143,.178,.036),WHITE,.025)
        for j in range(7):
            u=x+(j-3)*.135
            z=.974
            self.k.turn((u,2.266,z),Z,[(0,0),(0,.038),(.007,.042),(.11,.042),
                      (.122,.027),(.135,.027)],(NAVY,EDGE,CLOTH)[j%3],20)
            self.k.turn((u,2.266,z),Z,[(.029,.0425),(.077,.0425)],LINEN,20)
            self.k.turn((u,2.266,z),Z,[(.038,.043),(.042,.043)],NAVY,20)
            self.k.turn((u,2.266,z),Z,[(.129,.032),(.151,.032),(.157,.026),(.157,0)],BLACK,20)
        for s in (-1,1):
            self.k.line([(x+s*.527,2.287,1.018),(x+s*.527,2.21,1.018)],.011,STEEL)
        self.k.line([(x-.53,2.209,1.018),(x+.53,2.209,1.018)],.007,STEEL)
        self.box((x,2.277,1.224),(1.02,.012,.006),LIGHT)
        self.cabinet(-3.844,2.335,.361,.173,1.069,.489,-1,1)

    def vanity(self,x,y,a,b,s):
        n=s*Y
        q=Vector((x,y,0))-b*.5*n
        self.front(q+1.255*Z,n,a-.033,.733,.041,OAK)
        self.front(q+1.328*Z+.04*n,n,a-.094,.493,.012,WHITE)
        self.front(q+1.328*Z+.052*n,n,a-.117,.472,.003,STEEL)
        self.front(q+1.039*Z+.041*n,n,a-.121,.104,.004,EDGE)
        self.soft(q+.976*Z+.074*n,(a-.091,.126,.022),OAK,.009)
        for i in range(2):
            p=q+X*(.058*i-.181)+.095*n+.988*Z
            self.k.turn(p,Z,[(0,.019),(.073,.022),(.086,.011),(.091,0)],WHITE)
            self.k.turn(p,Z,[(.086,.012),(.104,.012),(.104,0)],STEEL,12)
            self.k.line([p+.101*Z,p+.104*Z+.021*n],.003,BLACK,8)
        self.soft(q+.065*n+1.601*Z,(a-.055,.115,.047),OAK,.023)
        self.box(q+.092*n+1.577*Z,(a-.11,.012,.006),LIGHT)
        self.box((x,y+s*b*.36,-.054),(a-.093,.011,.011),LIGHT)

    def head(self,x,y):
        n=Y if y<0 else -Y
        q=Vector((x,y,0))
        # Elliptical china pan with a separate seat, lid, bumpers and hinge barrels.
        self.soft(q+.012*Z,(.282,.265,.226),WHITE,.115,.036)
        self.soft(q+.195*Z,(.323,.349,.197),WHITE,.141,.081)
        self.soft(q+.301*Z,(.34,.358,.034),WHITE,.153,.015)
        self.soft(q+.326*Z,(.319,.342,.026),WHITE,.151,.011)
        for s in (-1,1):
            p=q-.144*n+.083*s*X+.323*Z
            self.k.turn(p,X,[(-.031,0),(-.031,.013),(.031,.013),(.031,0)],STEEL,16)
        self.soft(q-.185*n+.218*Z,(.301,.074,.606),WHITE,.025)
        self.front(q-.148*n+.46*Z,n,.148,.067,.009,WHITE,.017)
        for side in (-1,1):
            self.k.turn(q-.139*n+.034*side*X+.46*Z,n,[(0,.019),(.004,.019),(.005,0)],STEEL,18)

    def shower(self,p,n,height):
        # Adjustable rail and handset, two wall mounts, valve and looped hose.
        k=self.k
        p=Vector(p)
        u=Z.cross(n)
        for z in (.814,height):
            k.turn(p+z*Z,n,[(0,.039),(.009,.039),(.014,.02),(.064,.017),(.066,0)],STEEL)
        k.line([p+.057*n+.778*Z,p+.057*n+(height+.039)*Z],.011,STEEL)
        grip=p+.057*n+(height-.195)*Z
        k.bush(grip,Z,.021,.011,.058,STEEL)
        k.line([grip,grip+.071*u],.012,STEEL)
        grip+=.069*u
        axis=(.36*n+Z).normalized()
        k.turn(grip,axis,[(-.097,.011),(-.087,.016),(.076,.017),(.113,.029),(.15,.026),(.159,0)],STEEL,20)
        head=grip+.13*axis
        d=(n-.37*Z).normalized()
        k.turn(head,d,[(0,.022),(.018,.046),(.031,.048),(.034,.044),(.034,0)],STEEL,24)
        k.turn(head,d,[(.034,.04),(.035,.04),(.035,0)],RUBBER,24)
        for count,r in [(8,.019),(14,.032)]:
            for i in range(count):
                t=i*2*pi/count
                v=head+.035*d+r*(cos(t)*u+sin(t)*axis)
                k.turn(v,d,[(0,.002),(.002,.002),(.002,0)],WHITE,6)
        valve=p+.215*u+.85*Z
        self.front(valve,n,.123,.143,.014,STEEL)
        k.turn(valve,n,[(.013,.03),(.051,.03),(.056,.026),(.056,0)],STEEL)
        k.line([valve+.046*n,valve+.067*n-.068*Z],.008,STEEL)
        start=grip-.09*axis
        end=valve+.043*n-.138*Z
        k.turn(end-.045*n,n,[(0,.024),(.017,.024),(.024,.016),(.053,.015),(.053,0)],STEEL)
        path=[start]
        for i in range(21):
            t=pi*i/20
            path.append(p+n*(.07+.013*sin(t))+u*(.142-.074*cos(t))+Z*(.41-.115*sin(t)))
        k.line(path+[end],.008,ALLOY,10)
        for c in (start,end):
            k.bush(c-.014*Z,Z,.012,.007,.034,STEEL,14)

    def bathrooms(self):
        # Aft ensuite, day head and both forward heads. Keep shower hardware
        # within the jambs and the teak drain boards flush with the carpet.
        for xa,xb,ya,yb,axis in [(-6.63,-4.36,1.04,2.28,-X),
                                 (-3.91,-2.93,-2.36,-1.54,X),
                                 (3.17,4.05,-1.763,-.632,-X),(3.17,4.05,.284,1.766,-X)]:
            u=xa if axis.x>0 else xb
            height=1.517 if xa<0 else 1.806
            mid=(ya+yb)*.5
            self.front((u,mid,(height-.105)*.5),axis,yb-ya,height+.105,.009,WHITE)
            if xa<-5:
                self.front((-5.155,ya,.711),Y,1.591,1.615,.008,WHITE)
            self.soft(((xa+xb)/2,mid,-.092),(xb-xa,yb-ya,.025),WHITE,.045)
            # Leave a drainage gutter at the turn of the bilge. Clipping
            # individual bevels there can fold a board back onto its own sole.
            margin=min(self.yacht.section_width(x,-.09) for x in (xa,xb))-.055
            lo,hi=max(ya,-margin),min(yb,margin)
            count=int((hi-lo)/.083)
            pitch=(hi-lo-.064)/count
            for i in range(count):
                y=lo+.032+(i+.5)*pitch
                self.soft(((xa+xb)/2,y,-.071),(xb-xa-.084,pitch-.006,.017),OAK,.015,.003)
            if xa<-5:
                self.show('ShowerMixerAndHandset',self.shower,(u-.008,1.603,0),axis,1.402)
                # Framed glass return beside the shower, with rail and clips.
                self.f.box(self.yacht.g,(-5.439,2.088,.697),(.011,.395,1.56),'Glazing')
                for z in (-.067,1.47):
                    self.soft((-5.439,2.088,z),(.028,.398,.028),STEEL,.012)
                self.k.line([(-5.439,1.894,z) for z in (-.073,1.469)],.009,STEEL)
                self.k.line([(-5.467,1.866,.32),(-5.467,1.866,1.445)],.012,STEEL)
                for z in (.381,1.361):
                    self.k.line([(-5.439,1.915,z),(-5.467,1.866,z)],.016,STEEL)
            elif xa>0:
                self.shower((u-.008, -.916 if ya<0 else .704,0),axis,1.601)

    def laundry(self,x,y,b):
        # Two front loaders retained by a timber surround. The lower machine
        # has a detergent tray, the upper one has an accessible lint grille.
        for i in range(2):
            p=Vector((x,y,.31+i*.787))
            self.soft(p-b*.5*Y,(.616,b,.781),WHITE,.021)
            self.front(p,Y,.604,.748,.01,WHITE)
            q=p+(.056 if i else -.049)*Z
            k=self.k
            k.turn(q,Y,[(.01,.235),(.029,.234),(.046,.224),(.047,.212)],WHITE,48)
            k.turn(q,Y,[(.046,.215),(.052,.208),(.052,.183),(.042,.169),(.03,.154)],BLACK,48)
            k.turn(q,Y,[(.03,.158),(.035,.146),(.048,.128),(.058,.083),(.061,0)],'Instrument',48)
            k.bush(q+.036*Y,Y,.162,.154,.009,STEEL,40)
            self.front(q+.201*X+.041*Y,Y,.023,.082,.013,ALLOY)
            if i:
                q=p-.262*Z+.012*Y
                self.front(q,Y,.554,.154,.008,WHITE)
                for t in range(11):
                    self.front(q+.122*X+.009*Y+Z*(t-5)*.011,Y,.224,.006,.003,BLACK,.002)
            else:
                c=p+.303*Z+.011*Y
                self.front(c-.19*X,Y,.177,.125,.009,WHITE)
                self.front(c-.19*X-.008*Z+.01*Y,Y,.108,.023,.002,ALLOY)
                self.front(c+.021*X,Y,.216,.089,.011,BLACK)
                for j in range(4):
                    self.front(c+.012*Y+(j*.039-.04)*X,Y,.022,.005,.002,LIGHT,.002)
                d=c+.196*X
                k.turn(d,Y,[(0,.052),(.011,.052),(.013,.038)],STEEL,24)
                k.turn(d,Y,[(.01,.042),(.041,.044),(.045,.036),(.045,0)],WHITE,24)
                for j in range(-4,5):
                    self.front(d+.063*(sin(j*.53)*X+cos(j*.53)*Z),Y,.012,.004,.002,BLACK,.002)

    def wet_locker(self,x,y,b):
        k=self.k
        self.soft((x,y-b+.017,.806),(.621,.046,1.789),WHITE,.019)
        for s in (-1,1):
            self.soft((x+s*.318,y-b*.5,.806),(.042,b,1.796),OAK,.02)
            self.soft((x+s*.286,y-b*.47,1.407),(.031,.075,.115),OAK,.011)
            for z in (.194,1.536):
                q=Vector((x+s*.302,y-.045,z))
                self.front(q,Y,.039,.059,.011,STEEL)
                k.bolt(q+.011*Y,Y,.009,True)
        self.soft((x,y-b/2,1.662),(.644,b,.096),OAK,.019)
        self.soft((x,y-b/2,.023),(.644,b,.247),OAK,.019)
        self.vent((x,y,.026),Y,.518,.134)
        self.box((x,y-.092,1.612),(.531,.023,.007),LIGHT)
        c=Vector((x,y-b*.47,1.407))
        k.line([c-.293*X,c+.293*X],.014,OAK,16)
        for dx in (-.114,.051,.182):
            p=c+dx*X
            hook=[p+.024*(cos(.29*j)*Y+sin(.29*j)*Z) for j in range(13)]
            k.line(hook+[p-.063*Z],.0028,STEEL,6)
            k.line([p-.071*Z,p-.171*Y-.146*Z,p-.176*Y-.162*Z,
                    p+.176*Y-.162*Z,p+.171*Y-.146*Z],.012,WHITE,8,True)
        # A folded oilskin on the aft hanger. Vary the hem and tuck each sleeve.
        rows=[]
        for i in range(23):
            t=i/22
            r=.075+.101*min(1,t*9)
            row=[]
            for j in range(33):
                a=2*pi*j/32
                crease=.011*sin(a*7+t*5)+.008*sin(a*11-t*3)
                row.append(c+X*(-.114+(.078+crease)*cos(a))+Y*(r+crease)*sin(a)
                           -Z*(.046+1.06*t+.027*cos(a*2)*t))
            rows.append(row)
        self.m.grid(rows,NAVY,flip=True)
        k.line(rows[0][:-1],.007,NAVY,8,True)
        k.line(rows[-1][:-1],.005,NAVY,6,True)
        k.line([row[8] for row in rows],.005,RUBBER,6)
        k.line([row[9] for row in rows],.003,LINEN,6)
        self.front(rows[4][8],Y,.015,.037,.009,STEEL,.004)
        for side in (-1,1):
            p=c-.111*X+.118*side*Y
            path=[p-.124*Z,p-.182*Z+.067*X,p-.362*Z+.119*X,p-.61*Z+.116*X,p-.877*Z+.053*X]
            k.line(path,.067,NAVY,14)
            k.bush(path[2],path[3]-path[2],.069,.065,.026,LINEN,16)
            k.bush(path[-1],path[-1]-path[-2],.068,.06,.042,RUBBER,16)

    def passage(self,x,y,a,b):
        end=x+a/2
        self.show('LaundryStack',self.laundry,end-.331,y+b/2-.014,b-.02)
        self.show('WetLocker',self.wet_locker,end-.993,y+b/2,b)
        self.cabinet(x-a/2+.251,y,.502,b,.793,1.79,1,1)
        for u in (end-.651,end-.018):
            self.soft((u,y,.775),(.034,b+.023,1.75),OAK,.016)
        self.soft((end-.331,y,1.581),(.624,b,.203),OAK,.021)
        self.vent((end-.331,y+b/2,1.58),Y,.532,.132)

    def service_bay(self,x,y):
        # Soundproofing, wiring loom, heat exchanger and serviceable filters
        # on the outboard bulkhead. Leave a clear footwell alongside the engine.
        k=self.k
        for i in range(7):
            u=-5.65+.39*i
            self.front((u,.561,.749),-Y,.382,1.55,.009,ALLOY)
            for z in (.034,1.431):
                k.bolt((u,.551,z),-Y,.011)
        for i in range(3):
            v=-.478+.411*i
            self.front((-3.092,v,.742),-X,.401,1.547,.018,ALLOY)
            for z in (.039,1.452):
                k.bolt((-3.11,v,z),-X,.011)
        self.soft((-4.314,.496,1.125),(1.022,.146,.652),WHITE,.022)
        for i in range(3):
            u=-4.65+i*.252
            self.soft((u,.37,1.049),(.166,.121,.177),BLACK,.023)
            self.front((u,.304,1.049),-Y,.116,.113,.016,WHITE)
            for z in (.923,1.181):
                k.turn((u,.372,z),Z,[(-.06,.03),(.061,.03)],STEEL,8)
            k.hose([Vector((u,.379,.94)),Vector((u,.379,.798)),Vector((u-.045,.295,.675))],.019)
            k.hose([Vector((u,.379,1.181)),Vector((u,.379,1.349)),
                    Vector((u+.099,.373,1.349)),Vector((u+.099,.373,1.238))],.017)
        # Finned marine gearbox and water strainer lids.
        q=Vector((x-.534,y-.237,.545))
        k.turn(q,-X,[(-.278,0),(-.278,.103),(-.263,.118),(.038,.118),(.047,.092),
                     (.047,.075),(.065,.069),(.065,0)],'Instrument',24)
        for i in range(12):
            d=Y*cos(i*pi/6)+Z*sin(i*pi/6)
            k.line([q+.237*X+.117*d,q-.027*X+.117*d],.012,'Instrument',8)
            k.bolt(q-.047*X+.083*d,-X,.008)
        for z in (.71,.764):
            k.line([(-4.7,-.023,z),(-4.563,-.095,z),(-4.435,-.095,z)],.017,STEEL)
        for i in range(3):
            c=Vector((-5.75,-.52+i*.245,.778))
            k.bush(c,Z,.104,.068,.034,STEEL,20)
            k.turn(c,Z,[(.004,.079),(.043,.079),(.052,.07),(.052,.032),(.096,.029)],BLACK,18)
            k.turn(c,Z,[(.095,.032),(.127,.032),(.132,0)],STEEL,6)
            k.line([c+.135*Z-.067*X,c+.135*Z+.067*X],.013,NAVY,10)
            for h in (.46,.592):
                k.bush(c-h*Z,Z,.102,.097,.018,STEEL,20)
            k.hose([c+.051*Z,c+.152*X+.051*Z,c+.159*X-.215*Z,c+.576*X-.35*Z],.022)
        # Corrugated exhaust hose with paired band clamps at each union.
        for x0 in (-5.701,-4.565,-3.844):
            for i in range(2):
                c=Vector((x0+.039*i,y+.12,1.16))
                k.bush(c,X,.069,.063,.018,STEEL,18)
                k.turn(c-.069*Y,X,[(-.016,.008),(.018,.008),(.018,0)],STEEL,8)
        for i in range(12):
            k.bush((-5.48+.026*i,y+.12,1.16),X,.068,.063,.011,RUBBER,18)
        self.soft((-4.412,.288,1.516),(1.42,.12,.052),WHITE,.048)
        self.box((-4.412,.288,1.488),(1.356,.065,.009),LIGHT)

    def radio(self,x):
        k=self.k
        p=Vector((x,-2.099,1.324))
        self.soft(p-.074*Y,(1.258,.153,.221),OAK,.047)
        self.front(p,Y,1.193,.183,.009,EDGE)
        self.front(p+.009*Y,Y,1.16,.161,.014,BLACK)
        for i in range(9):
            for z in (-.036,.036):
                q=p+(.037+.058*i)*X+.023*Y+z*Z
                self.front(q,Y,.034,.039,.011,RUBBER,.006)
                self.front(q+Y*.009+Z*.006,Y,.026,.019,.009,ALLOY,.006)
                self.front(q+Z*.024,Y,.019,.004,.002, LIGHT if (i%3==1)!=(z<0) else NAVY)
        q=p-.282*X+.022*Y
        self.front(q,Y,.366,.143,.02,ALLOY)
        self.front(q+.018*Y,Y,.342,.119,.009,BLACK)
        self.front(q+.027*Y+.036*Z,Y,.152,.04,.002,STEEL)
        for i in range(5):
            self.front(q+(i-2)*.04*X+.029*Y-.025*Z,Y,.032,.023,.007,ALLOY,.004)
        for s in (-1,1):
            k.turn(q+s*.129*X,Y,[(.026,.034),(.036,.034),(.041,.027),(.068,.027),(.072,0)],BLACK,18)
        c=q-.231*X+.058*Y
        self.soft(c,(.086,.077,.15),BLACK,.034,.016)
        for i in range(6):
            self.front(c+.039*Y+(.049-i*.009)*Z,Y,.052,.004,.002,ALLOY,.002)
        cord=[c-.059*Z]
        for j in range(145):
            t=j/144
            cord.append(c+(.116*t+.012*sin(24*pi*t))*X+.013*cos(24*pi*t)*Y
                        -(.078+.26*sin(pi*t)+.066*t)*Z)
        k.line(cord+[q-.129*X-.052*Z+.032*Y],.004,BLACK,6)

    def dressing_table(self,x):
        self.soft((x,-1.947,1.075),(1.586,.071,.867),OAK,.032)
        self.front((x,-1.911,1.101),Y,.814,.688,.023,EDGE,.046)
        self.front((x,-1.889,1.101),Y,.781,.651,.006,STEEL,.041)
        for sign in (-1,1):
            self.door((x+.594*sign,-1.912,1.096),Y,.323,.681,hand=sign,slots=True)
            self.box((x+sign*.426,-1.898,1.101),(.009,.009,.662),LIGHT)
        self.outlet(Vector((x+.577,-1.911,.712)),Y)

    def trim(self):
        # Door surrounds follow the gaps in the collision plan. Pocket doors
        # stay stowed behind the partition with the edge pull still accessible.
        for side, v in [(-1,-.595),(1,.245)]:
            for x in (1.42,2.21):
                self.soft((x,v,.788),(.074,.105,1.772),OAK,.034,.014)
                self.soft((x,v,.784),(.026,.109,1.766),EDGE,.012)
            self.soft((1.815,v,1.692),(.876,.108,.082),OAK,.038)
            self.front((2.176,v,.913),-X,.055,.184,.005,STEEL)
            self.front((2.17,v,.913),-X,.039,.139,.003,BLACK)
            self.k.line([(2.167,v,z) for z in (.873,.953)],.007,STEEL)
            q=Vector((1.259,v-side*.036,1.237))
            self.front(q,-side*Y,.085,.094,.009,WHITE)
            self.front(q-side*.009*Y,-side*Y,.059,.064,.008,ALLOY)
            self.soft((1.815,v,-.097),(.764,.08,.017),EDGE,.025,.005)
        for side,v in [(-1,-1.11),(1,.789)]:
            for u in (-.321,.321):
                self.soft((3.137,v+u,.786),(.103,.069,1.767),OAK,.03)
            self.soft((3.137,v,1.697),(.104,.719,.077),OAK,.031)
        # A single level sole, with removable teak panels in the galley.
        for i in range(10):
            self.soft((-3.173,1.193+.074*i,-.093),(1.198,.07,.019),OAK,.009,.004)
        for s in (-1,1):
            for x in (-3.83,-4.44,-5.12,-5.74):
                self.soft((x,s*1.262,1.525),(.591,.092,.026),OAK,.027)
                self.box((x,s*1.262,1.509),(.461,.023,.006),LIGHT)

    def hatch(self,x,y,l,w):
        # Raised ceiling reveal with a recessed blind track and two dog handles.
        z=self.yacht.z(x)-.074
        for dz,r,slot in [(0,.026,WHITE),(.018,.007,EDGE)]:
            self.yacht.outline(self.m,(x,y,z+dz),(l+.021,w+.021),slot,r,.044)
        for s in (-1,1):
            p=Vector((x+l/2-.026,y+w*.261*s,z+.01))
            self.k.turn(p,-Z,[(-.044,.021),(.014,.021),(.018,.014),(.018,0)],STEEL,16)
            self.k.line([p-.021*Z,p-.04*Z-.018*X,p-.04*Z-.089*X],.009,RUBBER,12)
            self.k.bolt(p-.021*Z,-Z,.008,True)
        self.soft((x-l/2-.014,y,z-.005),(.082,w+.062,.046),WHITE,.021)

    def dial(self,p,clock):
        """Paired instruments. The barometer has a separate adjustable reference needle."""
        p=Vector(p)
        k=self.k
        k.turn(p,-X,[(0,0),(0,.122),(.009,.123),(.017,.12),(.021,.104)],EDGE,48)
        k.turn(p,-X,[(.016,.107),(.021,.113),(.048,.113),(.053,.108),
                     (.058,.106),(.058,.101),(.048,.098),(.048,0)],STEEL,48)
        k.bush(p-.034*X,-X,.114,.112,.003,BLACK,48)
        k.turn(p,-X,[(.047,0),(.047,.099),(.05,.099),(.05,0)],LINEN,48)
        for t in (0,2*pi/3,4*pi/3):
            k.bolt(p-.02*X+.115*(sin(t)*Y+cos(t)*Z),-X,.005,True)
        for i in range(60):
            if not clock and 25<i<35:
                continue
            t=i*pi/30
            axis=sin(t)*Y+cos(t)*Z
            start=.077 if i%5==0 else .087
            k.line([p-.051*X+r*axis for r in (start,.094)],.0022 if i%5==0 else .001,BLACK,5)
        if not clock:
            k.bush(p-.051*X,-X,.071,.069,.0018,EDGE,36)
        for i,(t,r) in enumerate([(.721,.084),(2.388,.058)] if clock else [(1.217,.087),(.968,.071)]):
            axis=sin(t)*Y+cos(t)*Z
            q=p-(.054+i*.004)*X
            k.turn(q,axis,[(-.021,0),(-.018,.0032),(.015,.0041),(r,.0008)],
                   EDGE if not clock and i else NAVY,8)
        k.turn(p,-X,[(.047,.009),(.06,.009),(.063,.006),(.063,0)],STEEL,16)
