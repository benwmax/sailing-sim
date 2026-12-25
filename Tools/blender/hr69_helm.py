"""Veyrholm 69 centre cockpit, in boat metres (+X forward, +Y starboard).
The wheel is modelled about the shaft for steering. Everything else including
the local axes of the inclined panels stays in the yacht frame for the Gallery.
"""
from math import cos, sin, pi
from mathutils import Vector
from hr69_joinery import Joinery
from rig_hardware import Fittings, X, Y, Z, STEEL, BLACK, RUBBER, ALLOY

GRP, TEAK, WOOD, LIGHT = 'Deck', 'SoleTeak', 'Varnish', 'Lamp'
CLOTH, WELT, GLASS = 'Canvas', 'Welt', 'Acrylic'
# Inclination of console glass. Y is always right when facing the bow.
UP = X*cos(.41)+Z*sin(.41)
OUT = UP.cross(Y)
CHART = (5,5,1019,595)
WIND = (1030,8,1531,382)
ENGINE = (1541,8,2041,382)


def wheel(f):
    m=f.Mesh('SM_HR69_Wheel')
    k=Fittings(f,m)
    origin=Vector((0,0,0))
    # Five pairs of tension rods. The two sockets of each pair are fore and
    # aft on the barrel and converge to a narrow, forked saddle on the rim.
    k.turn(origin,X,[(-.051,.024),(-.051,.039),(-.047,.045),(-.038,.046),
                     (.046,.046),(.051,.044),(.063,.035),(.063,0)],STEEL,56)
    for sign in (-1,1):
        k.bush(sign*.038*X,X,.0475,.044,.004,ALLOY,44)
    for j in range(5):
        a=2*pi*j/5
        r=Y*sin(a)+Z*cos(a)
        for s in (-1,1):
            foot=.042*r+.026*s*X
            tip=.443*r+.006*s*X
            axis=(tip-foot).normalized()
            length=(tip-foot).length
            k.turn(foot,axis,[(0,.012),(.005,.0125),(.011,.010),(.014,.008),
                              (.03,.006),(.037,.0055),(length-.029,.005),
                              (length-.022,.006),(length-.015,.0085),(length,.009)],STEEL,14)
            k.bush(foot+.017*axis,axis,.009,.005,.009,ALLOY,8)
            k.bush(tip-.018*axis,axis,.008,.005,.005,STEEL,12)
        k.bush(.435*r,r,.016,.005,.012,STEEL,20)
    # Recessed locking boss and the central brake with individual scallops.
    k.turn(origin,-X,[(.048,0),(.048,.042),(.053,.043),(.056,.039),(.056,0)],BLACK,48)
    k.turn(origin,-X,[(.054,.028),(.055,.037),(.059,.037),(.061,.033),(.061,.027)],STEEL,48)
    k.turn(origin,-X,[(.055,0),(.055,.026),(.066,.027),(.07,.024),(.072,.021),(.072,0)],ALLOY,48)
    for j in range(24):
        a=pi*j/12
        k.line([.026*(Y*cos(a)+Z*sin(a))-d*X for d in (.057,.067)],.00165,STEEL,6)
    k.bush(-.072*X,X,.019,.014,.003,STEEL,32)
    k.bolt(-.072*X,-X,.010,True)
    # Slightly oval suede grip with a sunken seam along the inner radius.
    def at(a,b,depth=0):
        return (Y*sin(a)+Z*cos(a))*(.45+(.016+depth)*cos(b))+X*(.018+depth)*sin(b)
    angles=[i*pi/10 for i in range(21)]
    rows=[[at(i*pi/80,b,-.0015 if j==10 else 0) for j,b in enumerate(angles)] for i in range(161)]
    m.grid(rows,'Rope')
    for i in range(288):
        a=i*pi/144
        k.line([at(a,pi+.30,.0002),at(a+.008,pi,-.0006),at(a+.016,pi-.30,.0002)],.00096,'Wood',5)
    for j in range(-7,8):
        a=j*.0057
        k.line([at(a,i*pi/10,.00065) for i in range(20)],.00138,
               BLACK if abs(j) in (5,7) else 'Rope',6,True)
    return m.finish()


class Cockpit(Joinery):
    def __init__(self,yacht):
        super().__init__(yacht, yacht.f.Mesh('SM_HR69_Cockpit'))
        self.uv=self.m.bm.loops.layers.uv.new('UVMap')
        self.show=lambda name,build,*args: yacht.parts.deck(name,build,*args,meshes=[self.m])

    def plate(self,q,u,v,w,h,d,slot,r=.008,edge=.002):
        """Filleted panel from its back face. u, v point right and up on its surface."""
        n=v.cross(u)
        r=min(r,.48*w,.48*h)
        e=min(edge,.44*d,.7*r)
        rows=[]
        for z,t in [(0,e),(e,0),(d-e,0),(d,e)]:
            outline=self.f.rounded(-w/2+t,-h/2+t,w/2-t,h/2-t,r-t)
            row=[q+x*u+y*v+z*n for x,y in outline]
            rows.append(row+[row[0]])
        self.m.grid(rows,slot,flip=True)
        self.f.oface(self.m,rows[0][:-1],slot,-n)
        self.f.oface(self.m,rows[-1][:-1],slot,n)

    def artwork(self,p,u,v,w,h,rect,key=False,legend=False):
        # Assign UVs on the exact inclined surface, before triangulation. Retain a
        # little edge bleed so the atlas remains clean at lower mip levels.
        if key:
            points=[(.5*w*cos(i*pi/12),.5*h*sin(i*pi/12)) for i in range(24)]
        else:
            points=[(-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2)]
        face=self.f.oface(self.m,[p+a*u+b*v for a,b in points],'Legend' if key or legend else 'Plotter',v.cross(u))
        l,t,r,b=rect
        for loop in face.loops:
            x,y,z=loop.vert.co
            delta=Vector((x,-y,z))-p
            loop[self.uv].uv=((l+(r-l)*(.5+delta.dot(u)/w))/2048,1-(t+(b-t)*(.5-delta.dot(v)/h))/1024)

    def screw(self,p,n,r=.0034):
        self.k.turn(p,n,[(-r,0),(-r,r),(.26*r,r),(.54*r,.8*r),(.54*r,0)],STEEL,10)
        self.k.turn(p,n,[(.51*r,.43*r),(.58*r,.43*r),(.58*r,0)],BLACK,6)

    def key(self,p,i,rad=.016):
        self.k.turn(p,OUT,[(-.002,0),(-.002,rad),(.004,rad),(.006,.9*rad),(.006,0)],STEEL,24)
        self.k.turn(p,OUT,[(.006,.84*rad),(.008,.78*rad),(.008,0)],BLACK,20)
        x,y=1088+i%8*128,464+i//8*128
        self.artwork(p+.00865*OUT,Y,UP,1.52*rad,1.52*rad,(x-62,y-62,x+62,y+62),True)

    def label(self,p,i):
        x=1024+256*i
        self.artwork(p+.001*OUT,Y,UP,.119,.02,(x+8,793,x+248,831),legend=True)

    def controls(self,q):
        # The inboard and outboard port banks have different row lengths.
        for y,keys in [(-.31,[(0,1,2,3),(12,13,6,7)]),(.307,[(0,1,4,5),(12,13,6,7),(8,9,14,15)])]:
            centre=q+y*Y
            if y>0:
                self.plate(centre+.037*UP,Y,UP,.187,.206,.002,GLASS,.009)
                self.label(centre+.115*UP+.002*OUT,0)
            else:
                self.plate(centre-.08*UP,Y,UP,.187,.134,.002,GLASS,.009)
                self.label(centre-.029*UP+.002*OUT,1)
            for j,row in enumerate(keys):
                for i,key in enumerate(row):
                    self.key(q+Y*(y+.043*(i-1.5))+UP*(.073-.05*j if y>0 else -.068-.047*j),key,.0175)

    def plotter(self,q,v=UP):
        n=v.cross(Y)
        # Rubber boot, rolled charcoal edge, bonded glass, encoder and key strip.
        self.plate(q,Y,v,.399,.259,.013,RUBBER,.021,.005)
        self.plate(q+.011*n,Y,v,.391,.254,.018,BLACK,.016,.006)
        self.plate(q+.028*n-.022*Y,Y,v,.331,.216,.003,GLASS,.007)
        self.artwork(q+.032*n-.022*Y,Y,v,.315,.19,CHART)
        a=q+.166*Y+.029*n
        self.k.turn(a+v*.053,n,[(0,.023),(.004,.024),(.007,.021),(.01,.019)],STEEL,28)
        self.k.turn(a+v*.053,n,[(.008,.019),(.018,.021),(.023,.018),(.023,0)],RUBBER,32)
        for j in range(18):
            t=j*pi/9
            self.k.line([a+v*.053+.020*(Y*cos(t)+v*sin(t))+d*n for d in (.011,.018)],.00116,BLACK,5)
        self.k.bush(a+.053*v+.023*n,n,.011,.009,.0015,ALLOY,24)
        for j in range(4):
            for s in (-1,1):
                b=a+(.012-j*.03)*v+s*.011*Y
                self.plate(b,Y,v,.020,.023,.006,RUBBER,.004)
                self.plate(b+.006*n,Y,v,.009,.0018,.0007,LIGHT)
                if (s,j) in [(1,0),(-1,2)]: self.plate(b+.006*n,Y,v,.0018,.009,.0008,LIGHT)
        self.plate(a-.103*v,Y,v,.036,.005,.002,LIGHT)
        for y in (-.179,.132):
            for h in (-.115,.115): self.screw(q+Y*y+v*h+.029*n,n)

    def small_display(self,p,w,h,art,v=UP):
        n=v.cross(Y)
        self.plate(p,Y,v,w,h,.014,RUBBER,.013)
        self.plate(p+n*.013,Y,v,w-.004,h-.004,.008,BLACK,.009)
        self.artwork(p+.022*n,Y,v,w-.018,h-.018,art)

    def throttle(self,p):
        # A single-lever electronic control, with a wraparound grip pivoting
        # above a fluted barrel. Neutral and station-select pads face the helmsman.
        self.plate(p,Y,UP,.162,.166,.014,BLACK,.026)
        self.plate(p+.013*OUT,Y,UP,.149,.153,.021,ALLOY,.022,.008)
        self.plate(p+.032*OUT,Y,UP,.136,.142,.012,RUBBER,.021)
        a=p+.062*OUT+.021*UP
        self.k.turn(a,Y,[(-.072,0),(-.072,.044),(-.067,.052),(-.054,.058),
                         (.054,.058),(.067,.052),(.072,.044),(.072,0)],BLACK,36)
        for s in (-1,1):
            self.k.bush(a+.05*s*Y,Y,.059,.053,.009,ALLOY,32)
            self.k.turn(a,s*Y,[(.071,0),(.071,.034),(.077,.035),(.082,.029),(.082,0)],STEEL,28)
            self.k.turn(a,s*Y,[(.081,.024),(.084,.022),(.084,0)],RUBBER,28)
            self.k.line([a+Y*s*y+Z*z+X*x for x,y,z in [(0,.078,0),(0,.078,.033),
                         (-.012,.077,.085),(-.014,.073,.099),(-.015,.061,.11),(-.015,.043,.112)]],.0105,BLACK,12)
        b=a-.015*X+.112*Z
        self.k.turn(b,Y,[(-.061,0),(-.061,.015),(-.052,.02),(-.032,.022),
                         (.032,.022),(.052,.02),(.061,.015),(.061,0)],RUBBER,28)
        for y in (-.049,.049): self.k.bush(b+y*Y,Y,.0208,.018,.003,STEEL,24)
        for i in range(3):
            b=p+(i-1)*.032*Y-.054*UP+.044*OUT
            self.plate(b,Y,UP,.028,.019,.006,BLACK)
            self.plate(b+.006*OUT,Y,UP,.013,.002,.001,LIGHT)

    def thruster(self,p):
        self.plate(p,Y,UP,.153,.157,.014,BLACK,.022)
        for sign in (-1,1):
            q=p+.035*sign*Y+.012*OUT+.018*UP
            self.k.turn(q,OUT,[(0,.032),(.005,.032),(.009,.029),(.01,0)],STEEL,24)
            self.k.turn(q,OUT,[(.008,.028),(.014,.028),(.021,.022),(.027,.018),(.032,.009),
                               (.046,.009),(.052,.014),(.064,.014),(.069,.011),(.069,0)],RUBBER,20)
            self.k.turn(q,OUT,[(.068,.009),(.07,.008),(.07,0)],ALLOY,18)
            self.key(q-.067*UP,10 if sign<0 else 11,.013)

    def guard(self,q):
        # Continuous polished rail with swept 45 mm corners and four short feet.
        path=self.f.rounded(-.444,-.207,.444,.207,.054,9)
        self.k.line([q+y*Y+t*UP+.025*OUT for y,t in path[10:]+path[:10]],.011,STEEL,12)
        for s in (-1,1):
            p=q+s*.39*Y-.207*UP+.025*OUT
            self.k.line([p,p+.024*s*Y-.048*OUT,p+.021*s*Y-.075*OUT,p-.015*s*Y-.085*OUT],.011,STEEL,12)
            for t in (-.10,.11):
                a=q+s*.444*Y+t*UP
                self.k.line([a+.025*OUT,a-.032*OUT,a-s*.051*Y-.051*OUT],.0075,STEEL)
                self.k.bush(a-.024*s*Y-.041*OUT,Y,.016,.005,.008,STEEL,14)
            self.k.line([q+s*.226*Y+.207*UP+.025*OUT,q+s*.226*Y+.207*UP-.032*OUT,
                         q+s*.226*Y+.161*UP-.051*OUT],.007,STEEL)

    def cup_holder(self,p):
        self.soft(p+.022*Z,(.225,.226,.043),STEEL,.022)
        self.soft(p+.044*Z,(.213,.214,.011),GLASS,.018)
        for i in (-1,1):
            for j in (-1,1):
                a=p+.051*(i*X+j*Y)+.05*Z
                self.k.turn(a,Z,[(0,.048),(.006,.048),(.009,.046),(.009,.041),
                                 (.006,.039),(-.001,.039)],STEEL,28)
                self.k.turn(a,Z,[(.001,.04),(.001,0)],BLACK,26)

    def shaft(self,p):
        self.k.turn(p,-X,[(-.022,0),(-.022,.073),(.007,.076),(.011,.072),(.011,0)],RUBBER,36)
        self.k.turn(p,-X,[(.009,.069),(.014,.069),(.018,.062),(.018,.05),(.036,.041),
                           (.04,.037),(.088,.032),(.088,0)],STEEL,40)
        for i in range(6):
            a=pi*i/3
            self.screw(p-.018*X+.058*(Y*cos(a)+Z*sin(a)),-X,.0046)
        self.k.bush(p-.052*X,X,.038,.031,.011,BLACK,32)

    def pedestal(self,s):
        y=.88*s
        # Molded base follows the end of the settee. Leave the aisle open
        # between the two inboard cup trays and room for toes aft of the plinth.
        self.soft((-5.292,y,1.822),(.464,.803,.387),GRP,.085,.024)
        self.soft((-5.292,y,2.014),(.466,.80,.036),GRP,.069,.015)
        self.show('CupHolderTray',self.cup_holder,Vector((-5.297,y-s*.271,2.032)))
        self.soft((-5.375,y,2.049),(.304,.283,.047),GRP,.047,.015)
        self.soft((-5.373,y,2.309),(.272,.242,.519),GRP,.042,.012)
        self.soft((-5.355,y,2.539),(.293,.297,.096),GRP,.045,.024)
        self.show('SteeringShaft',self.shaft,Vector((-5.509,y,2.46)))
        # Recessed courtesy lamp, and the red emergency stop on the port column.
        a=Vector((-5.523,y,1.848))
        self.front(a,-X,.139,.054,.005,STEEL)
        self.front(a-.005*X,-X,.117,.037,.003,BLACK)
        self.front(a-.008*X,-X,.093,.015,.0015,LIGHT)
        if s<0:
            p=Vector((-5.411,y+.121,2.319))
            self.front(p,Y,.098,.106,.004,STEEL)
            self.k.turn(p,Y,[(.004,.037),(.011,.037),(.014,.032),(.014,0)],WOOD)
            self.k.turn(p,Y,[(.01,.012),(.029,.012),(.031,.024),(.044,.027),(.047,0)],BLACK)
            self.artwork(p+.048*Y,X,Z,.046,.046,(1282,660,1406,784),True)
        q=Vector((-5.323,y,2.687))
        # The lower moulding is level and the top follows the sloped fascia.
        rows=[]
        for w,l,h,r,slope in [(.727,.271,-.181,.068,0),(.793,.31,-.165,.055,.05),
                              (.826,.336,-.139,.042,.14),(.845,.356,-.033,.036,.40),
                              (.845,.356,-.022,.036,.425),(.833,.348,-.014,.034,.425)]:
            row=[q+b*Y+t*X+(h+t*slope)*Z for b,t in self.f.rounded(-w/2,-l/2,w/2,l/2,r,6)]
            rows.append(row+[row[0]])
        self.m.grid(rows,GRP,flip=True)
        self.f.oface(self.m,rows[0][:-1],GRP,-Z)
        self.f.oface(self.m,rows[-1][:-1],GRP,OUT)
        self.plate(q-.016*OUT,Y,UP,.839,.369,.009,RUBBER,.037)
        self.plate(q-.008*OUT,Y,UP,.843,.373,.011,GLASS,.036)
        self.show('HelmGuardRail',self.guard,q)
        for dx in (-.38,.38):
            for h in (-.159,.159): self.screw(q+dx*Y+h*UP+.003*OUT,OUT,.0039)
        q+=.003*OUT
        self.show('ChartPlotter',self.plotter,q)
        if s<0:
            self.show('SailControls',self.controls,q)
            self.show('WindInstrument',self.small_display,q-.306*Y+.069*UP,.181,.134,WIND)
        else:
            self.show('EngineThrottle',self.throttle,q+.306*Y+.057*UP)
            self.show('ThrusterJoysticks',self.thruster,q-.306*Y+.045*UP)
            self.show('EngineDisplay',self.small_display,q+.31*Y-.094*UP,.136,.103,ENGINE)
            self.label(q-.306*Y+.147*UP,3)
            self.label(q-.306*Y-.056*UP,2)
            for j,i in enumerate((17,16,15)):
                self.key(q+Y*(-.354+j*.049)-.096*UP,i,.018)

    def pull(self,p,n):
        """Folding ring pull seated in a rebated circular escutcheon."""
        u=Z.cross(n)
        self.k.turn(p,n,[(-.002,0),(-.002,.033),(.004,.034),(.006,.032),(.006,.026),(.003,.025),(.003,0)],STEEL,24)
        self.k.turn(p,n,[(.003,.024),(.004,.023),(.004,0)],BLACK,22)
        self.k.line([p+.007*n+.018*(u*sin(i*pi/10)+Z*cos(i*pi/10)) for i in range(20)],.0032,STEEL,8,True)
        self.k.bush(p+.007*n+.017*Z,u,.006,.002,.021,STEEL,12)

    def seat(self,s,aft):
        n=-s*Y
        x,l=(-6.235,.606) if aft else (-4.115,1.986)
        # The helm seat leaves the fore-and-aft footwell open on the inside.
        width=.602 if aft else .573
        y=s*(1.37-width/2)
        self.soft((x,y,1.82),(l,width,.38),GRP,.056,.023)
        self.soft((x,y,2.012),(l+.002,width+.003,.021),TEAK,.045,.009)
        self.soft((x,y,2.025),(l-.008,width-.012,.009),WELT,.04,.003)
        p=Vector((x,y,1.817))+.5*width*n
        self.front(p,n,l-.103,.278,.003,RUBBER,.028)
        self.front(p+.002*n,n,l-.113,.268,.011,TEAK,.024)
        self.show('LockerRingPull' if s<0 else None,self.pull,p+.013*n+.066*Z,n)
        for sign in (-1,1):
            h=p+.014*n+sign*(.5*l-.129)*X-.119*Z
            self.front(h,n,.066,.03,.003,STEEL,.005)
            self.k.turn(h-.009*Z+.004*n,X,[(-.038,0),(-.038,.005),(.038,.005),(.038,0)],STEEL,12)
            for dx in (-.022,.022): self.screw(h+.003*n+dx*X+.005*Z,n)
        count=1 if aft else 3
        for j in range(count):
            u=x+l*((j+.5)/count-.5)
            self.pad((u,y,2.056),X,Y,l/count-.005,width-.006,.06,slot=CLOTH,roll=.017,welt=WELT)
            if not aft:
                self.pad((u,s*1.325,2.242),s*X,Z,l/count-.004,.322,.081,
                         lean=.126,slot=CLOTH,roll=.021,welt=WELT)
        if aft:
            # Low bolster, clear of the traveller tackle over the aft coaming.
            self.pad((-6.495,y,2.193),-Y,Z,width-.024,.215,.086,lean=.15,slot=CLOTH,roll=.026,welt=WELT)
        else:
            for u in (-4.932,-4.31,-3.688,-3.272):
                a=Vector((u,s*1.382,2.32))
                for d in (-1,1): self.k.bush(a+d*.034*X,Z,.013,.004,.015,STEEL,12)
                self.k.line([a-.034*X,a-.034*X+.026*Z,a-.026*X+.034*Z,
                             a+.026*X+.034*Z,a+.034*X+.026*Z,a+.034*X],.0055,STEEL)

    def hinge(self,p,s):
        # Alternating knuckles of a drop leaf hinge with the pin exposed at both ends.
        for i in range(-2,3):
            a=p+.026*i*X
            self.k.bush(a,X,.0068,.002,.024,STEEL,12)
            if i%2:
                self.plate(a-.015*Z,X*s,Z,.024,.033,.002,STEEL,.003)
                self.screw(a-.021*Z+.002*s*Y,s*Y,.0027)
            else:
                self.soft(a-.017*s*Y,(.024,.038,.003),STEEL,.003)
                self.screw(a-.026*s*Y+.0015*Z,Z,.0027)
        self.k.turn(p,X,[(-.068,0),(-.068,.003),(.068,.003),(.068,0)],ALLOY,10)

    def table(self,s):
        # Folding yacht tables stowed for sailing. Each pair of leaves folds
        # down alongside a varnished box, preserving the passage to the steps.
        y=.392*s
        for x in (-4.883,-3.655):
            p=Vector((x,y,1.628))
            self.k.turn(p,Z,[(0,.065),(.009,.065),(.015,.061),(.018,.043),(.027,.04),
                             (.038,.033),(.505,.033),(.507,.04),(.515,.045),(.535,.045),(.535,0)],STEEL,32)
            for j in range(6):
                a=j*pi/3
                self.screw(p+.015*Z+.052*(X*sin(a)+Y*cos(a)),Z)
            self.k.bush(p+.058*Z,Z,.036,.031,.012,STEEL,20)
        self.soft((-4.269,y,2.25),(1.563,.167,.184),WOOD,.019,.009)
        self.soft((-4.269,y,2.349),(1.569,.185,.025),WOOD,.017)
        self.soft((-4.269,y,2.362),(1.461,.117,.003),WELT,.012)
        self.soft((-4.269,y,2.364),(1.45,.106,.006),TEAK,.011,.002)
        for d in (-1,1):
            yy=y+.103*d
            self.soft((-4.269,yy,2.248),(1.629,.029,.302),WOOD,.012,.009)
            self.soft((-4.269,yy,2.398),(1.615,.031,.018),WOOD,.014,.006)
            self.soft((-4.269,yy,2.098),(1.615,.032,.019),WOOD,.012,.006)
            for x in (-4.82,-4.265,-3.71):
                self.show('DropLeafHinge',self.hinge,Vector((x,y+.087*d,2.364)),d)
            if d==-s:
                a=Vector((-4.269,yy,2.23))
                rail=[a+i*X+t*d*Y for i,t in [(-.63,.012),(-.63,.046),(-.622,.06),(-.609,.064),
                      (.609,.064),(.622,.06),(.63,.046),(.63,.012)]]
                self.k.line(rail,.009,STEEL,12)
                for dx in (-.63,.63): self.k.bush(a+dx*X+.017*d*Y,Y,.021,.005,.009,STEEL)
        for dx in (-.73,.73):
            self.soft((-4.269+dx,y,2.383),(.039,.175,.055),WOOD,.012)
        # A small spherical compass let into the aft end of the starboard table.
        if s>0: self.show('TableCompass',self.compass,Vector((-5.047,y,2.243)))

    def compass(self,p):
        self.front(p,-X,.152,.162,.007,BLACK)
        self.k.turn(p,-X,[(.003,.069),(.016,.073),(.025,.071),(.028,.065),(.028,.059)],STEEL,40)
        self.k.turn(p,-X,[(.025,.065),(.039,.061),(.059,.055),(.077,.042),(.089,.019),(.091,0)],GLASS,48)
        for i in range(36):
            a=pi*i/18
            ray=Y*sin(a)+Z*cos(a)
            self.k.line([p-.061*X+.055*ray,p-(.069+.006*(i%3==0))*X+(.050-.004*(i%3==0))*ray],
                        .0012,GRP,5)
        self.k.line([p-.092*X+.005*Z,p-.083*X+.037*Z,p-.06*X+.056*Z],.002,WOOD,8)

    def drain(self,p):
        self.k.turn(p,Z,[(-.002,.044),(.003,.044),(.005,.041),(.005,.036),(.002,.035),(.002,0)],STEEL,32)
        self.k.turn(p,Z,[(.002,.036),(.003,.035),(.003,0)],BLACK,28)
        for j in range(-3,4):
            y=.009*j
            dx=(.036**2-y*y)**.5
            self.k.line([p+u*X+y*Y+.004*Z for u in (-dx,dx)],.002,STEEL,7)

    def flooring(self):
        self.box((-4.82,0,1.6),(3.48,2.77,.06),TEAK)
        for j in range(-16,17):
            end=-3.087 if abs(j)<10 else -5.33
            self.box(((-6.54+end)*.5,j*.079,1.6305),(end+6.54,.004,.002),RUBBER)
        for x in (-5.627,-5.558,-3.164,-6.482):
            self.box((x,0,1.631),(.004,2.65 if x<-5 else 1.56,.002),RUBBER)
        for s in (-1,1):
            self.show('CockpitDrain',self.drain,Vector((-5.45,.396*s,1.631)))
            self.show('CockpitDrain',self.drain,Vector((-6.425,.712*s,1.631)))
            # Inset teak on the coaming and a hinged service hatch alongside the bench.
            self.soft((-4.831,1.431*s,2.313),(3.42,.099,.012),TEAK,.028,.004)
            for x in (-6.421,-5.85,-4.35,-3.383):
                self.box((x,1.431*s,2.319),(.003,.095,.002),BLACK)
            self.soft((-2.944,1.018*s,2.317),(.253,.84,.018),TEAK,.026)
            for j in range(-4,5):
                self.box((-2.944,(1.018+j*.081)*s,2.326),(.217,.003,.002),BLACK)

    def washboards(self):
        # Low storm boards and jambs, clear of the handrails beside the stairwell.
        for s in (-1,1):
            self.soft((-3.111,s*.479,1.985),(.056,.053,.71),WOOD,.016)
            self.soft((-2.763,s*.485,2.33),(.736,.048,.048),WOOD,.017)
            p=Vector((-3.102,s*.226,1.809))
            self.front(p,-X,.451,.36,.033,WOOD,.008)
            self.front(p-.033*X,-X,.367,.236,.003,WELT)
            for j in range(5):
                self.front(p-.035*X+(j-2)*.045*Z,-X,.358,.038,.015,WOOD,.006)
            for dz in (-.119,.119):
                a=p-.033*X+.206*s*Y+dz*Z
                self.front(a,-X,.064,.031,.004,STEEL,.004)
                self.k.bush(a-.006*X+.018*s*Y,Z,.007,.002,.056,STEEL,12)
                self.screw(a-.004*X-.019*s*Y,-X)
        self.soft((-3.121,0,1.993),(.057,.905,.033),WOOD,.014)
        self.soft((-3.136,0,1.662),(.086,.991,.067),WOOD,.021)

    def repeaters(self):
        self.soft((-2.259,0,2.385),(.543,1.13,.062),WOOD,.04,.009)
        self.soft((-2.276,0,2.418),(.455,.95,.014),TEAK,.026,.005)
        self.soft((-2.285,0,2.489),(.122,.913,.222),GRP,.039)
        v=(Z+.19*X).normalized()
        for i in range(5):
            p=Vector((-2.365,.172*(i-2),2.531))
            self.small_display(p,.166,.249,(9+i*204,628,197+i*204,990),v)
        for s in (-1,1):
            self.soft((-2.418,s*.987,2.328),(.747,.841,.04),WOOD,.046,.012)
            self.soft((-2.781,s*.987,2.37),(.035,.842,.092),WOOD,.012)
        p=Vector((-2.536,.895,2.514))
        self.soft((p.x+.01,p.y,2.36),(.103,.353,.029),BLACK,.03)
        for s in (-1,1):
            a=p+.208*s*Y
            self.k.line([a-.153*Z,a-.031*Z,a+.021*Z],.012,BLACK)
            self.k.bush(a,Y,.029,.004,.041,BLACK)
        self.plotter(p,v)
        self.soft((-2.155,-.952,2.423),(.114,.229,.203),GRP,.038)
        self.show('CockpitSpeaker',self.speaker,Vector((-2.207,-.952,2.445)))

    def speaker(self,p):
        self.k.turn(p,-X,[(-.047,.077),(.002,.078),(.01,.071),(.01,.059),(.005,.059),(.005,0)],GRP,36)
        self.k.turn(p,-X,[(.005,.059),(.006,.059),(.006,0)],BLACK,32)
        for i in range(-7,8):
            y=(.059**2-(.0075*i)**2)**.5
            self.k.line([p-.009*X+.0075*i*Z+t*Y for t in (-y,y)],.0025,GRP,6)
        self.k.turn(p,-X,[(.01,.014),(.013,.015),(.016,.012),(.016,0)],ALLOY,20)

    def hardtop_trim(self):
        for s in (-1,1):
            self.soft((-3.604,s*1.315,3.405),(2.219,.083,.056),WOOD,.032,.014)
            self.soft((-3.604,s*1.308,3.377),(2.113,.025,.006),LIGHT,.012)
            self.k.line([(-5.05,s*1.54,2.393),(-4.65,s*1.415,3.426)],.067,WOOD,20)
            for x in (-4.62,-3.58,-2.7):
                self.k.turn((x,1.10*s,3.425),-Z,[(0,.038),(.003,.035),(.003,0)],LIGHT,28)
            for y in (.246,.521,.794,1.018,1.178):
                for a,b in ([(-4.967,-4.252),(-2.897,-2.245)] if y<.85 else [(-4.921,-2.408)]):
                    self.box(((a+b)/2,s*y,3.4915-.04*y*y),(b-a,.006,.006),WELT)
        # A single curved batten follows the crown right around the aft edge.
        self.k.line([(-4.94+.28*(y/1.59)**6,y,3.487-.04*y*y)
                     for y in (j*.071 for j in range(-19,20))],.017,WOOD,12)

    def build(self):
        self.show('CockpitSole',self.flooring)
        self.show('CompanionwayWashboards',self.washboards)
        self.show('InstrumentRepeaters',self.repeaters)
        for s in (1,-1):
            self.show('HelmPedestal' if s>0 else 'PortHelmPedestal',self.pedestal,s)
            # Show the locker doors in the Gallery's opening three-quarter view.
            self.show('HelmSeat' if s<0 else None,self.seat,s,True)
            self.show('CockpitBench' if s<0 else None,self.seat,s,False)
            self.show('CockpitTable',self.table,s)
        return self.m.finish()
