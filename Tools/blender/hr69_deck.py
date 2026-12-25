"""Veyrholm deck fittings, in the boat frame. See docs/hr69 for the photo and dimension key."""
from math import sin, cos, pi, atan2
from mathutils import Vector as V
from rig_hardware import Fittings, X, Y, Z, STEEL, ALLOY, BLACK, RUBBER, CARBON

GRP, TEAK = 'Deck', 'Teak'
SIDES = (-1,1)


def arc(n, start=0, sweep=2*pi):
    return [start+sweep*i/n for i in range(n+1)]


def bend(points, radius):
    """Tangent transitions on tube rails. Retain the straight lengths at the ends."""
    p = list(map(V,points))
    out = [p[0]]
    for a,b,c in zip(p,p[1:],p[2:]):
        r = min(radius,.45*(a-b).length,.45*(c-b).length)
        u,v = b+r*(a-b).normalized(), b+r*(c-b).normalized()
        for i in range(7):
            t = i/6
            out.append(u.lerp(b,t).lerp(b.lerp(v,t),t))
    return out+[p[-1]]


class Deck:
    def __init__(self,yacht):
        self.boat = yacht
        self.f,self.m = yacht.f,yacht.h
        self.k = Fittings(self.f,self.m)
        self.parts = yacht.parts

    def show(self,name,build,*args):
        self.parts.deck(name,build,*args,meshes=[self.m])

    def soft(self,*args):
        self.boat.soft(self.m,*args)

    def screw(self,p,n=Z,r=.005):
        """Low countersunk head for repeated fixings on the walking surface."""
        self.k.turn(p,n,[(-.002,r),(.0004,r),(.001,r*.86),(.001,r*.41)],STEEL,10)
        self.k.turn(p,n,[(.001,r*.43),(.0006,0)],BLACK,6)

    def hull_outlet(self, x, side, z, r=.064):
        """Recessed outlet with a rolled throat and a thin bedding gasket."""
        beam = self.boat.section_width
        dx = (beam(x+.04,z)-beam(x-.04,z))/.08
        dz = (beam(x,z+.03)-beam(x,z-.03))/.06
        normal = V((-dx,side,-dz)).normalized()
        p = V((x,side*beam(x,z),z))
        k = self.k
        k.turn(p,normal,[(-.12*r,1.02*r),(.035*r,1.02*r),(.058*r,.96*r),(.058*r,.65*r)],RUBBER,28)
        k.turn(p,normal,[(.03*r,r),(.088*r,r),(.12*r,.95*r),(.12*r,.73*r),
                         (.138*r,.69*r),(.136*r,.64*r),(.105*r,.60*r),(.052*r,.60*r)],STEEL,32)
        k.turn(p,normal,[(.075*r,.61*r),(.065*r,.46*r),(.06*r,0)],BLACK,28)
        if r > .035:
            u = normal.cross(Z).normalized()
            v = u.cross(normal)
            for a in arc(6)[:-1]:
                self.screw(p+normal*(.12*r)+.84*r*(cos(a)*u+sin(a)*v), normal, .004)

    def anchor(self):
        # Sections of the rolled hollow shank. The lower tangent seats in both roller grooves.
        k,f,m = self.k,self.f,self.m
        eye = V((10.514,0,2.312))
        k.lens(eye,X,Y,.08,.035,.042,.031,STEEL,.0125,24)
        k.bush(eye,Y,.021,.012,.035)
        stations = [(10.586,2.273,2.353,.031),(10.84,2.274,2.383,.041),
                    (11.08,2.275,2.403,.055),(11.154,2.275,2.403,.061),
                    (11.20,2.271,2.396,.061),(11.245,2.258,2.38,.061),
                    (11.285,2.236,2.361,.061),(11.34,2.205,2.332,.061),
                    (11.37,2.182,2.316,.061),(11.385,2.154,2.308,.061),
                    (11.392,2.118,2.304,.061),(11.401,2.010,2.299,.061),
                    (11.504,2.018,2.245,.061),(11.524,2.035,2.227,.06)]
        rows = []
        for x,b,t,w in stations:
            loop = [(x,y,z) for y,z in f.rounded(-w/2,b,w/2,t,.009,4)]
            rows.append(loop+[loop[0]])
        m.grid(rows,STEEL)
        for i,n in [(0,-X),(-1,X)]:
            f.oface(m,rows[i][:-1],STEEL,n)
        # Compound concave wings, with a heavy chisel tip, turned lips and welded crown.
        # Each station describes centre height, edge rise, half beam and ballast depth.
        shape = [(11.094,1.845,0,.005,.009),(11.117,1.875,.005,.042,.032),
                 (11.165,1.928,.011,.082,.061),(11.225,1.967,.023,.131,.094),
                 (11.305,1.992,.042,.172,.108),(11.40,2.012,.066,.207,.092),
                 (11.468,2.022,.084,.226,.054),(11.55,2.036,.096,.249,.024),
                 (11.71,2.075,.074,.287,.015),(11.793,2.108,.049,.292,.012)]
        for s in SIDES:
            rows=[]
            for x,z,r,w,d in shape:
                def pt(t,under):
                    y = w*t
                    return V((x-.043*t*t*max(0,(x-11.52)/.273),s*y,
                              z+r*t**2.1-under*(.009+(d-.009)*(1-t**1.5)**2)))
                rows.append([pt(i/10,0) for i in range(11)]+[pt(i/10,1) for i in reversed(range(11))])
            m.grid(rows,STEEL,flip=s>0)
            for i,n in [(0,-X),(-1,X)]:
                f.oface(m,rows[i],STEEL,n)
            k.line([row[10]-.005*Z for row in rows],.006,STEEL)
            k.line([(11.478,s*.029,2.153),(11.573,s*.117,2.143),(11.75,s*.288,2.154)],.013,STEEL,14)
            k.line([(11.392,s*.031,2.011),(11.45,s*.034,2.022),(11.523,s*.032,2.032)],.006,STEEL)
        # Open anti-fouling bow and trip-line eye.
        k.line(bend([(11.48,0,2.096),(11.61,0,2.271),(11.769,0,2.16),(11.79,0,2.106)],.039),.011,STEEL,14)
        k.bush((11.739,0,2.122),Y,.026,.013,.038)

    def swivel(self):
        k=self.k
        p=V((10.514,0,2.312))
        k.clevis(p,Y,.011,.075)
        for s in SIDES:
            k.lens(p+s*.027*Y,-X,Y,.079,.024,.034,.017,STEEL,.012)
        k.turn(p,X,[(-.16,0),(-.16,.022),(-.149,.031),(-.125,.035),(-.091,.035),
                    (-.087,.032),(-.086,.027),(-.081,.027),(-.08,.035),(-.061,.035),(-.055,.031),(-.055,0)],STEEL,32)
        k.bush(p-.084*X,X,.033,.025,.004,BLACK)
        q=p-.186*X
        for s in SIDES:
            k.lens(q+s*.019*Z,X,Z,.049,.017,.024,.014,STEEL,.009)
        k.clevis(q,Z,.008,.054)

    def sprit(self):
        f,m,k=self.f,self.m,self.k
        f.bar(m,[(9.51,0,2.13),(9.88,0,2.148),(10.25,0,2.167),(10.91,0,2.183),(11.155,0,2.186)],
              [(.45,.102),(.462,.139),(.349,.14),(.305,.107),(.281,.096)],GRP,24)
        for s in SIDES:
            f.bar(m,[(10.00,s*.151,2.207),(10.31,s*.13,2.226),(11.13,s*.123,2.231)],
                  [(.091,.021),(.065,.02),(.055,.02)],TEAK)
            f.slab(m,[(10.45,2.216),(10.52,2.197),(11.071,2.154),(11.172,2.131),(11.22,2.144),
                      (11.249,2.188),(11.245,2.248),(11.225,2.292),(11.195,2.31),(11.138,2.316),
                      (11.047,2.29),(10.873,2.284),(10.762,2.31),(10.69,2.308),(10.478,2.269)],s*.096,.014,STEEL)
            k.line(bend([(10.47,s*.096,2.265),(10.72,s*.096,2.31),(10.88,s*.096,2.284),
                         (11.047,s*.096,2.29),(11.176,s*.096,2.321),(11.237,s*.096,2.283)],.052),.007,STEEL)
            for x in (10.525,10.936,11.025):
                k.bolt((x,s*.103,2.243),s*Y,.009,True)
        for x in (10.733,11.165):
            p=V((x,0,2.216))
            # A deep V and cylindrical seat, with the two halves spaced for the shank.
            k.turn(p,Y,[(-.086,.016),(-.086,.071),(-.081,.077),(-.061,.077),(-.023,.059),
                        (.023,.059),(.061,.077),(.081,.077),(.086,.071),(.086,.016),(-.086,.016)],BLACK,36)
            k.clevis(p,Y,.015,.21)
            for s in SIDES:
                k.bush(p+s*.087*Y,Y,.038,.0155,.005)
        # Removable keeper spanning the anchor, pinned into two stainless ears.
        p=V((10.627,0,2.385))
        for s in SIDES:
            k.lens(p+s*.095*Y,-Z,Y,.11,.021,.042,.012,STEEL,.009)
        k.clevis(p,Y,.008,.206)
        k.bush(p,Y,.014,.008,.16,RUBBER,24)
        # Bobstay terminates below the channel, clear of the weighted toe.
        a,b=V((9.952,0,.526)),V((11.048,0,2.117))
        k.turn((9.902,0,.526),X,[(-.023,.058),(.003,.058),(.009,.049),(.01,0)])
        u=(b-a).normalized()
        for end,axis,heel in [(a,u,-X),(b,-u,Z)]:
            k.lens(end,heel,Y,.071,.029,.05,.017,STEEL,.011)
            k.clevis(end,Y,.01,.061)
            for s in SIDES:
                k.lens(end+s*.019*Y,axis,Y,.059,.022,.016,.014,STEEL,.011)
            k.turn(end,axis,[(.04,0),(.04,.023),(.077,.023),(.091,.016),(.206,.016),(.21,.012),(.21,0)])
        k.line([a+u*.19,b-u*.19],.011,STEEL,14)

    def windlass(self,base):
        k=self.k
        self.soft(base-.006*Z+.011*X,(.446,.341,.03),RUBBER,.132)
        self.soft(base+.02*Z+.011*X,(.44,.333,.041),STEEL,.132,.015)
        for s in SIDES:
            for t in SIDES:
                k.bolt(base+s*.151*X+t*.096*Y+.039*Z,Z,.011,True)
        k.turn(base,Z,[(.034,0),(.034,.133),(.05,.133),(.062,.12),(.065,.082),(.118,.082),
                       (.122,.119),(.13,.127),(.143,.127),(.15,.119),(.15,0)],STEEL,48)
        k.bush(base+.092*Z,Z,.087,.081,.057,CARBON,40)
        # Eight pockets in the chainwheel. The pressure finger holds the links into the teeth.
        for a in arc(8)[:-1]:
            n=V((cos(a),sin(a),0))
            for s in SIDES:
                self.soft(base+.099*n+(.092+s*.019)*Z,(.039,.034,.021),STEEL,.008,.004,a)
        k.turn(base,Z,[(.149,0),(.149,.094),(.157,.096),(.166,.089),(.167,0)],BLACK,40)
        k.turn(base,Z,[(.162,0),(.162,.11),(.168,.122),(.175,.124),(.181,.118),(.194,.095),
                       (.208,.084),(.23,.078),(.251,.077),(.269,.081),(.279,.092),(.287,.112),
                       (.293,.115),(.301,.112),(.304,.101),(.304,.063),(.301,.06),(.301,0)],STEEL,56)
        k.bush(base+.305*Z,Z,.058,.037,.007,BLACK,36)
        k.turn(base,Z,[(.301,.034),(.309,.038),(.319,.035),(.319,.017),(.302,.017)],STEEL,12)
        k.turn(base,Z,[(.316,.017),(.316,0)],BLACK,8)
        for a in arc(6)[:-1]:
            self.screw(base+.304*Z+.084*V((cos(a),sin(a),0)),Z,.006)
        # Rounded hawse throat, guide hood and pivoted arm.
        p=base-.114*X-.05*Y
        k.bush(p+.051*Z,Z,.057,.04,.035)
        k.turn(p,Z,[(.049,.04),(.049,0)],BLACK)
        self.soft(p-.031*X+.094*Z,(.068,.129,.12),STEEL,.03,.024)
        self.soft(p-.012*X+.157*Z,(.105,.143,.027),STEEL,.044,.012)
        pin=base+.171*X+.042*Y
        k.turn(pin,Z,[(.036,.027),(.149,.027),(.156,.023),(.156,0)])
        k.bolt(pin+.156*Z,Z,.013,True)
        k.line(bend([pin+.095*Z,base+.146*X+.159*Y+.095*Z,base-.038*X+.162*Y+.095*Z,
                     base-.111*X+.116*Y+.095*Z],.051),.014,STEEL,14)
        k.bush(base+.014*X+.15*Y+.095*Z,Z,.022,.009,.035,BLACK)

    def pedal(self,p,s):
        k=self.k
        k.turn(p,Z,[(-.005,0),(-.005,.061),(.011,.061),(.016,.057),(.016,0)],STEEL,28)
        k.turn(p,Z,[(.014,.044),(.024,.043),(.031,.037),(.031,0)],RUBBER,28)
        k.line([p+.033*Z-s*.021*X,p+.033*Z+s*.021*X],.003,GRP,8)
        k.line([p+.033*Z-.018*Y,p+.033*Z+s*.021*X,p+.033*Z+.018*Y],.003,GRP,8)
        self.soft(p-.053*X+.023*Z,(.021,.074,.026),BLACK,.01)
        k.bush(p-.052*X+.03*Z,Y,.011,.005,.079)
        k.turn(p-.056*X+.067*Z,-X,[(-.01,0),(-.01,.041),(-.006,.05),(.003,.052),(.01,.047),(.01,0)],BLACK,28)

    def stopper(self,p):
        k=self.k
        self.soft(p-.032*Z,(.242,.161,.026),STEEL,.029)
        for s in SIDES:
            q=p+s*.052*Y+.049*Z
            k.lens(q,-Z,Y,.082,.038,.097,.015,STEEL,.011)
            for t in SIDES:
                k.bolt(p+s*.051*Y+t*.097*X-.019*Z,Z,.008)
        k.clevis(p+.049*Z,Y,.01,.126)
        k.bush(p+.049*Z,Y,.023,.01,.088)
        for s in SIDES:
            k.lens(p+.049*Z+s*.021*Y,(-.6,0,-1),Y,.062,.022,.013,.016,STEEL,.011)
        k.line(bend([p+.049*Z,p+.075*X+.093*Z,p+.114*X+.093*Z],.013),.009,STEEL)
        k.bush(p+.104*X+.093*Z,X,.013,.008,.067,RUBBER)

    def chain(self,points):
        # Walk backwards from the swivel. Pitch is measured between link centres,
        # not along the projected X axis. Consecutive links lie in orthogonal planes.
        k=self.k
        steps=[(b-a).length for a,b in zip(points,points[1:])]
        u=.013
        link=0
        for a,b,d in zip(points,points[1:],steps):
            along=(b-a)/d
            while u<d:
                c=a+along*u
                side=along.cross(Z if abs(along.z)<.9 else X).normalized()
                if link%2: side=along.cross(side)
                k.line([c+along*(s*.010+.016*cos(t))+side*.016*sin(t)
                        for s in SIDES for t in arc(8,-s*pi/2,pi)],.0065,STEEL,8,True)
                u+=.039
                link+=1
            u-=d

    def bow(self):
        with self.parts.record('Deck','BowRollerAndAnchor',self.m):
            self.show('BowspritAndRollers',self.sprit)
            self.show('PloughAnchor',self.anchor)
            self.show('AnchorSwivel',self.swivel)
            base=V((8.49,-.012,self.boat.z(8.49)))
            self.show('ElectricWindlass',self.windlass,base)
            for s in SIDES:
                self.show('WindlassFootSwitch',self.pedal,V((8.23,.309*s,self.boat.z(8.23))),s)
            lead=[base+.114*Y+.092*Z,V((8.82,.148,2.208)),V((9.16,.18,2.224)),
                  V((9.49,.218,2.249)),V((9.734,.214,2.265)),V((9.958,.135,2.283)),
                  V((10.165,.025,2.303)),V((10.328,0,2.312))]
            with self.parts.record('Deck','ChainChannel',self.m):
                for y,z,w,h in [(0,-.033,.094,.021),(-.043,-.008,.009,.039),(.043,-.008,.009,.039)]:
                    self.f.bar(self.m,[p+y*Y+z*Z for p in lead[1:-1]],[(w,h)]*(len(lead)-2),STEEL)
                for p in lead[1:-1]:
                    self.soft(p-.067*Z,(.066,.075,.072),STEEL,.016)
            self.show('ChainStopper',self.stopper,lead[1].lerp(lead[2],.49))
            wrap=[base+.092*Z+.114*V((cos(t),sin(t),0)) for t in arc(9,pi/2,pi/2)[1:]]
            self.show('AnchorChain',self.chain,list(reversed(lead))+wrap+[base+V((-.114,-.038,.085)),base+V((-.114,-.055,.048))])
        self.show('HeadsailFurler',self.boat.rig.furler)

    def socket(self,p):
        k=self.k
        k.turn(p,Z,[(-.005,0),(-.005,.048),(.004,.048),(.007,.044),(.007,.03),(.015,.023),
                    (.048,.021),(.05,.018),(.05,0)],STEEL,20)
        for t in arc(3)[:-1]:
            self.screw(p+.037*V((cos(t),sin(t),0))+.007*Z)
        self.screw(p+.031*Z+.02*Y,Y)

    def post(self,p):
        k=self.k
        self.socket(p)
        k.turn(p,Z,[(.042,.017),(.741,.017),(.746,.014),(.748,0)],STEEL,18)
        for h in (.3822,.727):
            k.bush(p+h*Z,Z,.02,.016,.033,STEEL,16)

    def railfoot(self,x,s):
        return V((x,s*(self.boat.w(x)-.122),self.boat.z(x)))

    def stanchion(self,p,u):
        self.f.kit_part('Stanchion',*p,yaw=atan2(u.y,u.x),height=.735)
        for h in (.3822,.727):
            self.k.bush(p+h*Z,u,.009,.005,.037,STEEL,14)
            self.k.bush(p+h*Z,u,.006,.004,.043,RUBBER,12)

    def terminal(self,p,u,gate):
        k=self.k
        # Pin centres are shared by the welded tang, fork and removable eye.
        v=Z.cross(u).normalized()
        c=p+.043*u
        k.lens(c,-u,v,.032,.014,.014,.008,STEEL,.005,8)
        k.clevis(c,v,.0045,.028)
        if gate:
            k.lens(c,u,v,.056,.012,.008,.021,STEEL,.005,10)
            k.line(bend([c-.008*u,c-.015*u+.022*Z,c+.01*u+.026*Z,c+.111*u+.014*Z,
                         c+.133*u+.014*Z],.011),.005,STEEL,9)
            k.bush(c+.084*u,u,.016,.011,.035,STEEL,16)
            k.bush(c+.084*u,u,.0165,.014,.016,BLACK,16)
        else:
            for s in SIDES:
                k.lens(c+.008*s*v,u,v,.041,.011,.009,.006,STEEL,.005,8)
            for i in range(5):
                k.bush(c+(.102+i*.005)*u,u,.007,.005,.002,STEEL,10)
        k.turn(c,u,[(.034,0),(.034,.011),(.042,.012),(.049,.01),(.051,.006),
                    (.137,.006),(.137,0)],STEEL,12)
        k.turn(c,u,[(.127,.006),(.127,.012),(.14,.012),(.14,.009),(.187,.009),(.19,.005),(.19,0)],STEEL,8)

    def wire(self,pts,gate=False):
        a,b=pts[0],pts[-1]
        u,v=(pts[1]-a).normalized(),(pts[-2]-b).normalized()
        self.show('PelicanHook' if gate else 'LifelineTurnbuckle',self.terminal,a,u,gate)
        self.terminal(b,v,False)
        path=[]
        nodes=[a+.229*u]+pts[1:-1]+[b+.229*v]
        for p,q in zip(nodes,nodes[1:]):
            for i in range(8):
                t=i/8
                path.append(p.lerp(q,t)-Z*(.015*(q-p).length**2*t*(1-t)))
        self.k.line(path+[nodes[-1]],.004,STEEL,8)

    def gate(self,a,b):
        for p,dx in ((a,-.39),(b,.39)):
            self.post(p)
            q=self.railfoot(p.x+dx,1 if p.y>0 else -1)
            self.socket(q)
            self.k.line(bend([q+.023*Z,q+.084*Z,p+.586*Z],.057),.013,STEEL,12)
        for z in (.3822,.727):
            self.wire([p+z*Z for p in (a,b)],True)

    def pulpit(self,a,s):
        k=self.k
        self.post(a)
        b,c=self.railfoot(9.25,s),V((9.991,s*.199,2.203))
        self.socket(b)
        self.socket(c)
        mid,top=.3822*Z,.727*Z
        k.line(bend([a+top,b+top,(10.007,s*.229,2.91),c],.122),.016,STEEL,16)
        k.line(bend([a+mid,b+mid,(9.999,s*.213,2.54)],.084),.013,STEEL,12)
        k.line([b,b+top],.015,STEEL,12)
        with self.parts.record('Deck','PulpitLight',self.m):
            p=V((9.834,s*.266,2.824))
            k.line([p,p+.08*Z],.015,STEEL)
            k.turn(p,X,[(-.052,0),(-.052,.029),(-.038,.042),(.014,.042),(.021,.037),(.021,0)],BLACK,24)
            k.bush(p+.02*X,X,.044,.034,.014)
            k.turn(p,X,[(.02,.034),(.039,.034),(.045,.03),(.049,0)],GRP,24)
            for i in range(3):
                k.bush(p+(.024+.006*i)*X,X,.035,.033,.002,ALLOY,20)

    def pushpit(self,a,s):
        k=self.k
        b,c=V((-10.521,s*2.316,1.914)),V((-10.53,s*1.876,1.914))
        self.post(a)
        self.post(c)
        self.socket(b)
        k.line([b,b+.727*Z],.015,STEEL)
        for h in (.3822,.727):
            k.line(bend([a+h*Z,(-10.234,s*2.537,1.91+h),(-10.521,s*2.506,1.914+h),
                         b+h*Z,c+h*Z],.142),.015,STEEL,14)
        foot=V((-10.32,s*1.864,1.91))
        self.socket(foot)
        k.line([foot+.016*Z,c+.55*Z],.013,STEEL,12)
        return c

    def cleat(self,p,u):
        k,f,m=self.k,self.f,self.m
        v=Z.cross(u)
        yaw=atan2(u.y,u.x)
        self.soft(p,(.244,.11,.021),RUBBER,.043,.005,yaw)
        self.soft(p+.016*Z,(.24,.105,.026),STEEL,.041,.009,yaw)
        for s in SIDES:
            foot=p+s*.073*u
            k.turn(foot,Z,[(.025,0),(.025,.038),(.032,.036),(.041,.029),(.072,.022),
                           (.086,.025),(.097,.033),(.102,0)],STEEL)
            for t in SIDES:
                k.bolt(foot+s*.019*u+t*.031*v+.028*Z,Z,.007,True)
        path=[(-.205,.097,.014,.017),(-.199,.096,.033,.028),(-.099,.112,.058,.041),
              (0,.115,.06,.044),(.099,.112,.058,.041),(.199,.096,.033,.028),(.205,.097,.014,.017)]
        f.bar(m,[p+u*x+z*Z for x,z,w,h in path],[(w,h) for x,z,w,h in path],STEEL,20)

    def rails(self):
        k=self.k
        for s in SIDES:
            row=[self.railfoot(x,s) for x in (-9.58,-8.18,-6.12,-4.12,-3.14,-1.05,.94,3,5.09,7.10,8.53)]
            with self.parts.record('Deck','SternPushpit',self.m):
                self.pushpit(row[0],s)
            self.show('BowPulpit',self.pulpit,row[-1],s)
            self.show('BoardingGate',self.gate,row[3],row[4])
            for span in (row[:4],row[4:]):
                for a,p,b in zip(span,span[1:],span[2:]):
                    self.show('LifelineStanchion',self.stanchion,p,(b-a).normalized())
                for h in (.3822,.727):
                    self.wire([p+h*Z for p in span])
            for x in (-10.016,-9.331,-3.56,8.85):
                p=self.railfoot(x,s)-s*.127*Y
                u=self.railfoot(x+.1,s)-self.railfoot(x-.1,s)
                u.z=0
                self.show('MooringCleat',self.cleat,p,u.normalized())
            origin=V((-10.28,2.14*s,self.boat.z(-10.28)+.08))
            self.f.socket('Backstay_'+('S' if s>0 else 'P'),(-10.28,s*2.14,self.boat.z(-10.28)+.08))
            self.show('BackstayTensioner',self.boat.rig.tensioner,origin,(V((.936,0,31.32))-origin).normalized())

    def vent(self,p):
        # A domed ventilator with a real pierced skirt. Each web bridges the neck
        # to the flange and curls in beneath the cap, leaving teardrop openings.
        k=self.k
        k.turn(p,Z,[(-.005,0),(-.005,.113),(.005,.114),(.009,.111),(.009,.084),(.009,0)],GRP,32)
        k.turn(p,Z,[(.008,.091),(.041,.069),(.046,0)],'NonSkid',32)
        k.turn(p,Z,[(.046,0),(.046,.091),(.052,.088),(.062,.076),(.071,.058),
                    (.077,.035),(.079,0)],GRP,48)
        for a in arc(16)[:-1]:
            rows=[]
            for z,r,b in [(.008,.112,.161),(.013,.111,.094),(.022,.107,.059),(.034,.1,.054),
                          (.042,.095,.095),(.047,.091,.184)]:
                rows.append([p+V((d*cos(a+t),d*sin(a+t),z)) for t,d in
                             [(-b,r),(-.85*b,r+.001),(.85*b,r+.001),(b,r),(b,r-.011),(-b,r-.011),(-b,r)]])
            self.m.grid(rows,GRP)
        for a in arc(4)[:-1]:
            self.screw(p+.108*V((cos(a),sin(a),.09)),Z,.003)

    def latch(self,p):
        k=self.k
        k.turn(p,Z,[(-.005,0),(-.005,.046),(.002,.046),(.004,.044),(.004,.033),(.001,.032),(.001,0)],STEEL,28)
        k.turn(p,Z,[(.001,.032),(.002,.031),(.002,0)],BLACK,24)
        k.line([p+.005*Z+.023*V((cos(t),sin(t),0)) for t in arc(24)[:-1]],.0042,STEEL,8,True)
        k.bush(p+.022*X+.005*Z,Y,.007,.003,.026)
        k.turn(p,Z,[(.002,.01),(.005,.01),(.005,0)],STEEL,14)
        self.f.box(self.m,p+.005*Z,(.012,.002,.001),BLACK)

    def hinge(self,p):
        self.soft(p,(.077,.103,.006),STEEL,.01,.002)
        for i in range(-2,3):
            self.k.bush(p+.019*i*Y+.006*Z,Y,.007,.003,.017,STEEL,12)
        self.k.line([p-.05*Y+.006*Z,p+.05*Y+.006*Z],.003,STEEL,8)
        for s in SIDES:
            for t in SIDES:
                self.screw(p+.025*s*X+.031*t*Y+.003*Z,Z,.004)

    def locker(self,x,y,length,width):
        p=V((x,y,self.boat.z(x)))
        first=len(self.m.bm.verts)
        for w,h,r,slot in [(0,.005,.054,BLACK),(.011,.007,.049,TEAK),(.093,.008,.022,BLACK),
                           (.106,.009,.017,TEAK),(.193,.010,.014,BLACK),(.203,.011,.011,TEAK)]:
            self.soft(p+(h-.009)*Z,(length-w,width-w,.018),slot,r,.002)
        for s in SIDES:
            for j in range(1,int((width/2-.1)/.085)+1):
                self.f.box(self.m,p+s*.085*j*Y+.011*Z,(length-.199,.004,.0018),BLACK)
            self.show('FlushDeckLatch',self.latch,p+(.186-length/2)*X+(width/2-.167)*s*Y+.011*Z)
            self.show('DeckHatchHinge',self.hinge,p+(length/2-.05)*X+s*width*.239*Y+.009*Z)
        if width>1:
            self.latch(p+(.135-length/2)*X+.011*Z)
        # Sheer is appreciable at the bow, fit the lid and its hardware as a unit.
        self.m.bm.verts.ensure_lookup_table()
        for vert in self.m.bm.verts[first:]:
            vert.co.z+=self.boat.z(vert.co.x)-p.z

    def furniture(self):
        for s in SIDES:
            self.show('AftDeckLocker',self.locker,-9.38,s*.81,1.44,1.462)
            self.show('QuarterLocker',self.locker,-9.35,s*2.002,1.399,.703)
            for x,y in ((1.992,1.385),(3.65,.51)):
                self.show('DeckVent',self.vent,V((x,s*y,self.boat.z(x))))
        self.show('ForedeckLocker',self.locker,7.056,0,1.14,1.351)
        for x in (6.102,7.316,7.844):
            self.vent(V((x,0,self.boat.z(x)+(.011 if x==7.316 else 0))))
        for s in SIDES:
            self.f.kit_part('DeckPlate',8.06,s*.573,self.boat.z(8.06))

    def hatch(self,x,y,l,w):
        # The clamping studs line up with the handles on the inside of the glazing.
        k=self.k
        def point(dx,dy,h):
            return V((x+dx,y+dy,self.boat.z(x+dx)+h))
        import glazing
        path=[point(dx,dy,.012) for dx,dy in self.f.rounded(-l/2,-w/2,l/2,w/2,.041,8)]
        glazing.frame(self.m,path,Z,glazing.HATCH)
        for s in SIDES:
            p=point(-l/2,w*.261*s,.024)
            self.hinge(p)
            for d in SIDES:
                self.soft(p+.022*d*X-.009*Z,(.039,.1,.018),BLACK,.009,.003)
            q=point(l/2-.026,w*.261*s,0)
            k.turn(q,Z,[(-.037,.013),(.009,.013),(.01,.024),(.018,.024),(.022,.019),(.022,0)],BLACK,20)
            k.bush(q+.02*Z,Z,.019,.012,.005)
            self.screw(q+.022*Z,Z,.008)

    def nibbing(self,start):
        # Follow the cuts at the ends of the sprung strakes on both sides
        # of the king plank. Derive the joints from the same sheer stations.
        stations=[start]+[x for x in self.boat.xs if x>start]
        w=self.boat.w(start)
        for s in SIDES:
            ends=[(start,.054)]
            for i in range(1,22):
                for a,b in zip(stations,stations[1:]):
                    target=w-.085*i+.073
                    if self.boat.w(a)>=target>self.boat.w(b):
                        x=a+(b-a)*(self.boat.w(a)-target)/(self.boat.w(a)-self.boat.w(b))
                        ends.extend([(x,.073),(x+.017,.073),(x+.034,.054)])
                        break
            ends.append((10,.054))
            self.k.line([(x,s*y,self.boat.z(x)+.0004) for x,y in ends],.0023,BLACK,6)
