"""HR 69 rig assemblies. The vertical pins lie on the game's boom yaw axis.
Deck fittings stay with the hull. The mast has three bending finishes for
painted spars, metal fittings and dark isolators.
"""
from math import cos, sin, pi
from mathutils import Vector
import ropework as rope
from rig_hardware import Fittings, X, Y, Z, STEEL, ALLOY, CAST, BLACK, RUBBER, CARBON


class Rig:
    def __init__(self, yacht):
        self.yacht = yacht
        self.f = yacht.f
        self.x = self.f.RIG['main_luff_x']
        self.z = self.f.RIG['boom_z']
        self.swivel = Vector((self.x, 0, self.z-.113))
        self.vang_foot = Vector((self.x, 0, 2.42))
        self.vang_head = Vector((-1.48, 0, self.z-.35))

    def saddle(self, p, half_height, half_span):
        """Wrap the stainless backing plate round the elliptical extrusion.
        The cheeks and pin stay put, the tongue is built into the boom instead.
        """
        f, h = self.f, self.yacht.h
        k = Fittings(f,h)
        angles = [i*.97/16 for i in range(-16,17)]
        def point(a, offset, z):
            # Recess the spine to clear the rotating knuckle.
            offset = offset*min(1,.21+2.5*abs(a)) if offset>0 else offset
            return Vector((1.25-(.195+offset)*cos(a),(.1404+offset)*sin(a),p.z+z))
        for skin,material in ((.011,RUBBER),(.019,STEEL)):
            rows = []
            for d,cut in ((-.034,.003),(skin-.003,0),(skin,.003)):
                row = []
                for side in (-1,1):
                    for a in angles[:: -side]:
                        radius = max(0,(abs(a)-.74)/.23)
                        row.append(point(a,d,side*(half_height-cut-.025*radius**3)))
                rows.append(row+[row[0]])
            h.grid(rows,material,flip=True)
            bottom,top=rows[-1][:33],list(reversed(rows[-1][33:-1]))
            h.grid([bottom,top],material,flip=True)
        for sign in (-1,1):
            a = .78*sign
            for dz in (-.76,-.29,.29,.76):
                k.bolt(point(a,.019,dz*half_height),(-cos(a),sign*.98,0),.010,True)
            u = p + Z*sign*half_span
            k.lens(u,X,Z,.102,.048,.088,.026,STEEL,.016)
            k.bush(u-Z*sign*.016,Z,.037,.015,.006,BLACK)
            k.line([point(t,.021,sign*(half_span+.013)) for t in (-.47,-.27,0,.27,.47)],.004,STEEL,8)
        k.turn(p,Z,[(-half_span-.045,0),(-half_span-.045,.013),(-half_span-.043,.016),
                    (half_span+.013,.016),(half_span+.013,0)],STEEL)
        for sign in (-1,1):
            k.bolt(p+Z*sign*(half_span+.013),Z*sign,.023)

    def goose(self, m):
        """Cast end plug with reinforcing webs, thrust washers and retained pitch pin."""
        f, p, k = self.f, self.swivel, Fittings(self.f,m)
        self.saddle(p,.207,.083)
        f.socket('GooseneckPin',p)
        f.socket('GooseneckHub',p,'Boom')
        k.bush(p,Z,.029,.0165,.128,CARBON,32)
        for s in (-1,1):
            k.bush(p+s*.056*Z,Z,.030,.0165,.009,STEEL)
        q = p-.113*X
        k.lens(q,X,Y,.102,.047,.053,.054,BLACK,.019)
        for s in (-1,1):
            k.lens(q+s*Y*.044,-X,Y,.168,.061,.113,.028,CAST,.021,18)
            k.bush(q+s*Y*.059,Y,.042,.019,.012,ALLOY,32)
            k.bush(q+s*Y*.0285,Y,.036,.019,.003,STEEL)
            # Raised ribs on both faces of the forged fork.
            for t in (-1,1):
                f.bar(m,[q+Y*s*.056+Z*t*.030,q-.076*X+Y*s*.057+Z*t*.059,
                         q-.158*X+Y*s*.061+Z*t*.085],[(.009,.016),(.019,.025),(.032,.030)],CAST)
        k.clevis(q,Y,.019,.132)
        seam = p-.389*X
        f.bar(m,[p-X*u for u in (.231,.248,.321,.346,.358,.381)],
              [(.128,.203),(.148,.222),(.196,.326),(.212,.351),(.214,.357),(.213,.355)],CAST,32)
        f.bar(m,[seam+.009*X,seam-.012*X],[(.209,.351),(.208,.351)],RUBBER,32)
        for s in (-1,1):
            for u in (.413,.516):
                for dz in (-.067,.067):
                    k.bolt(p-X*u+Y*s*.101+Z*dz,Y*s,.010,True)
            # Tapered fairlead on the inboard end of the luff slot.
            f.bar(self.yacht.h,[(1.044,s*.033,4.123),(1.08,s*.067,4.244),(1.091,s*.079,4.408)],
                  [(.033,.026),(.045,.031),(.028,.021)],STEEL)
        # Twin hydraulic lines dip below the casting, then turn back to a
        # rotating union on the yaw axis. Their fittings remain on the boom.
        k.turn(p,-Z,[(.113,.017),(.151,.018),(.159,.026),(.253,.026),(.268,.018),(.268,0)],BLACK)
        for side in (-1,1):
            start=p-.387*X+Y*.031*side-.173*Z
            finish=p-Z*(.208+side*.018)
            k.bush(start-Z*.009,Z,.019,.008,.020,STEEL)
            k.turn(start,-Z,[(.016,.016),(.033,.016),(.034,.011),(.05,.011)],STEEL,6)
            k.turn(finish,-X,[(.019,.014),(.051,.014),(.053,.011),(.077,.011)],STEEL,6)
            line=[start-.046*Z,start+.012*X-.066*Z,start+.052*X-.105*Z,
                  start+.107*X-.131*Z,start+.174*X-.132*Z,finish-.128*X-.036*Z,
                  finish-.091*X-.004*Z,finish-.062*X]
            k.hose(line,.009)
        # Tack eye welded into the top of the end casting, with a strop
        # threaded through the crown of the shackle.
        eye = q-.111*X+.135*Z
        k.lens(eye,-Z,Y,.058,.027,.044,.031,CAST,.008)
        f.kit_part('ShackleD',*eye,m=m,mount_scale=3.0)
        # The two sides of a single closed strop pass through the tack
        # cringle and around the crown. Keep the shackle pin unobstructed.
        cringle=p-.062*X+.249*Z
        k.lens(cringle,Z,Y,.084,.041,.036,.011,CAST,.018)
        k.bush(cringle,Y,.029,.015,.017,STEEL,32)
        for s in (-1,1):
            k.bush(cringle+.009*s*Y,Y,.019,.014,.004,BLACK,28)
        strop=[cringle+.018*Y,cringle-.018*Y,cringle-.013*X-.027*Y,
               eye+.084*X-.028*Y+.096*Z,eye+.023*X-.012*Y+.062*Z,
               eye+.011*X-.006*Y+.052*Z,eye-.002*X+.050*Z,
               eye-.013*X+.006*Y+.058*Z,eye-.016*X+.011*Y+.070*Z,
               eye-.007*X+.017*Y+.083*Z,eye+.021*X+.022*Y+.092*Z,
               cringle-.014*X+.027*Y]
        rope.braid(m,strop+[strop[0]],.016,rope.STROP)

    def vang(self,m):
        f, k = self.f, Fittings(self.f,m)
        a, b = self.vang_foot, self.vang_head
        d = (b-a).normalized()
        self.saddle(a,.152,.071)
        f.socket('VangPin',a)
        f.socket('VangHub',a,'Boom')
        # Both eyes sit on transverse pins. A second swivel at the heel lets
        # the ram sweep about exactly the same vertical axis as the boom.
        k.bush(a,Z,.029,.016,.104,CARBON,26)
        pin = a+d*.113
        k.lens(pin,-d,Y,.106,.044,.034,.045,STEEL,.016)
        for s in (-1,1):
            k.lens(pin+s*Y*.035,d,Y,.129,.041,.031,.019,ALLOY,.016)
            k.bush(pin+s*Y*.045,Y,.029,.015,.006)
        k.clevis(pin,Y,.015,.097)
        k.turn(a,d,[(.193,0),(.193,.041),(.205,.052),(.232,.052),(.259,.034),
                    (.275,.034),(.28,.031),(1.19,.031),(1.19,0)],STEEL,32)
        k.bush(a+.26*d,d,.042,.030,.019,BLACK)
        # Rod wiper, gland, barrel and stepped upper cap.
        for off,rad,length,mat in [(1.036,.044,.023,RUBBER),(1.067,.059,.046,STEEL),
                (1.109,.071,.055,BLACK),(1.156,.072,.042,STEEL),(1.95,.067,1.56,ALLOY),
                (2.728,.070,.03,BLACK),(2.761,.074,.047,STEEL),(2.801,.066,.048,BLACK)]:
            k.bush(a+off*d,d,rad,.030,length,mat,32)
        k.turn(b,-d,[(.054,0),(.054,.035),(.085,.037),(.10,.052),(.13,.057),
                     (.154,.057),(.19,.051),(.19,0)],STEEL,28)
        k.lens(b,-d,Y,.098,.056,.032,.064,STEEL,.022)
        self.boom_saddle(m,b,.021)
        # Rigid return pipe beside the cylinder and a flexible loop at the heel.
        normal = d.cross(Y).normalized()
        for u in (1.205,2.693):
            centre = a+u*d
            k.bush(centre,d,.071,.066,.021,STEEL,32)
            k.turn(centre,normal,[(.062,.014),(.072,.015),(.072,.019),(.091,.019),(.091,.011),
                                  (.105,.011),(.105,0)],STEEL,6)
        for u in (1.45,2.38):
            k.bush(a+u*d,d,.070,.066,.023,BLACK,32)
            k.bush(a+u*d+.084*normal,d,.021,.009,.019,BLACK,16)
        k.line([a+t*d+r*normal for t,r in [(1.205,.093),(1.228,.098),(1.27,.085),(2.635,.085),
                                              (2.668,.098),(2.693,.093)]],.009,STEEL,10)
        k.hose([a+t*d+r*normal for t,r in [(1.205,.096),(1.166,.109),(1.072,.110),(.49,.119),
                (.317,.122),(.202,.165),(.125,.18),(.082,.161),(.037,.111),(.026,.026)]],.012)
        for t in (.36,.391,1.114,1.142):
            k.bush(a+t*d+normal*(.121 if t<1 else .110),d,.016,.01,.023,STEEL,16)

    def boom_saddle(self,m,p,r):
        f, k = self.f,Fittings(self.f,m)
        f.bar(m,[p+u*X+.079*Z for u in (-.174,-.154,.154,.174)],
              [(.142,.07),(.192,.096),(.192,.096),(.142,.07)],CAST,20)
        for s in (-1,1):
            k.lens(p+s*.049*Y,Z,Y,.084,.049,.121,.026,STEEL,r+.001)
            k.bush(p+s*.062*Y,Y,.036,r,.008,BLACK)
            for dx in (-.115,0,.115):
                k.bolt(p+X*dx+Y*s*.096+.08*Z,Y*s,.01,True)
        k.clevis(p,Y,r,.134)

    def aft_end(self,m,end):
        """Slotted boom end. The cheeks are separate from the recessed outhaul sheave."""
        f,k=self.f,Fittings(self.f,m)
        p=Vector((end+.091,0,self.z-.047))
        for s in (-1,1):
            k.lens(p+s*Y*.045,X-.39*Z,Y,.236,.105,.131,.05,CAST,.020,22)
            k.bush(p+s*Y*.073,Y,.057,.019,.017,ALLOY,32)
            k.bush(p+s*Y*.082,Y,.034,.019,.005,BLACK)
            for u in (.36,.473):
                for dz in (-.068,.068):
                    k.bolt((end+u,s*.101,self.z-.113+dz),Y*s,.01,True)
        k.clevis(p,-Y,.018,.174)
        k.sheave(p,Y,.086,.035,.012)
        f.bar(m,[(end+u,0,self.z-.113) for u in (.254,.291,.321,.329)],
              [(.185,.304),(.213,.351),(.214,.355),(.207,.348)],CAST,26)
        f.bar(m,[(end+u,0,self.z-.113) for u in (.325,.341)],[(.207,.349)]*2,BLACK,24)
        # Aft-facing return from the clew car around the outer half of the sheave.
        path=[p+Vector((-.085*sin(t),0,.085*cos(t))) for t in [pi*i/24 for i in range(25)]]
        rope.braid(m,[p+.27*X+.085*Z]+path+[p+.22*X-.085*Z],.020,'white_spiral_red')
        car=Vector((end+.442,0,self.z+.081))
        self.yacht.soft(m,car,(.224,.103,.052),CARBON,.024,.009)
        for s in (-1,1):
            k.lens(car+Z*.059+Y*s*.028,-Z,Y,.055,.027,.048,.012,STEEL,.011)
            for u in (-.078,.078):
                k.bolt(car+s*.051*Y+u*X,Y*s,.009)
        k.clevis(car+Z*.059,Y,.010,.075)
        f.kit_part('ShackleD',end+.442,0,self.z+.14,m=m,mount_scale=2.85)
        for s in (-1,1):
            rope.braid(m,[(end+.44,.022*s,self.z+.193),(end+.29,.025*s,self.z+.219),
                      (end+.11,s*.017,self.z+.133),(end+.06,0,self.z+.08)],.026,rope.STROP)

    def boom_section(self,m,a,b):
        # The short cutaway sections on the gallery turntable use the same
        # extrusion as the long spar and give the retaining bolts a substrate.
        f,z=self.f,self.z
        f.bar(m,[(a,0,z-.113),(b,0,z-.113)],[(.204,.345)]*2,ALLOY,36)
        for s in (-1,1):
            for h,w in ((.019,.012),(-.245,.010)):
                f.bar(m,[(u,.093*s,z+h) for u in (a+.021,b-.027)],[(w,.014)]*2,ALLOY)
            f.bar(m,[(u,.030*s,z+.065) for u in (a-.020,b+.003)],[(.018,.026)]*2,STEEL)
        f.bar(m,[(u,0,z+.061) for u in (a-.020,b+.002)],[(.053,.012)]*2,BLACK)

    def boom(self):
        f,x,z=self.f,self.x,self.z
        m=f.Mesh('SM_HR69_Boom')
        end=x-f.RIG['main_foot_chord']-.06
        self.boom_section(m,end+.32,x-.375)
        parts = self.yacht.parts
        with parts.record('Deck','Gooseneck',m,self.yacht.h) as preview:
            self.goose(m)
            self.boom_section(preview,x-.573,x-.375)
        parts.deck('HydraulicVang',self.vang,m,meshes=[m,self.yacht.h])
        with parts.record('Deck','OuthaulAndClewCar',m) as preview:
            self.aft_end(m,end)
            self.boom_section(preview,end+.32,end+.582)
        pin=Vector((-7.04,0,z-.35))
        self.boom_saddle(m,pin,.018)
        f.socket('Boom_Mainsheet',pin,'Boom')
        f.socket('SheetSwivel',self.swivel_eye(Fittings(f,m),pin,-Z,.018),'Boom')
        f.socket('Boom_Clew',(end+.06,0,z+.08),'Boom')
        f.socket('Boom_Vang',self.vang_head,'Boom')
        return m.finish(origin=(x,0,z))

    @staticmethod
    def swivel_eye(k,pin,axis,r):
        # Keep the bored eye on the fixed cross pin. The block turns about
        # the ball below it, so an eased sheet never pries the eye off the pin.
        k.lens(pin,axis,Y,.054,.030,.017,.041,STEEL,r+.0005)
        ball=pin+.064*axis
        k.turn(ball,axis,[(.024*sin(a*pi/16),.024*cos(a*pi/16)) for a in range(-8,9)],STEEL,24)
        return ball

    def traveller(self):
        """Only the rail and stops are fixed. The car and two sets of blocks move."""
        f,h = self.f,self.yacht.h
        x,z = -7.04,2.31
        k = Fittings(f,h)
        f.kit_part('TravellerHeavy',x,0,z,pi/2,length=2.46,rail_only=True)
        for s in (-1,1):
            p=Vector((x,1.181*s,z))
            self.yacht.soft(h,p+.044*Z,(.136,.097,.084),CARBON,.022,.009)
            self.yacht.soft(h,p-.052*s*Y+.044*Z,(.117,.019,.067),RUBBER,.009)
            for u in (-.041,.041):
                k.bolt(p+X*u+.086*Z,Z,.009,True)
        car=f.Mesh('SM_HR69_Traveler')
        gear=Fittings(f,car)
        # Origin is Traveler_C, 65 mm above the track bed.
        for dz,w,l,r,t,mat in [(-.032,.115,.218,.022,.048,BLACK),(.003,.132,.233,.016,.029,ALLOY),
                               (.022,.116,.206,.026,.017,CARBON)]:
            self.yacht.soft(car,(0,0,dz),(w,l,t),mat,r,.005)
        for s in (-1,1):
            self.yacht.soft(car,(0,s*.116,-.017),(.119,.019,.069),BLACK,.009)
            for u in (-.038,.038):
                gear.bolt((u,s*.077,.031),Z,.009,True)
            gear.lens((0,.039*s,.068),-Z,Y,.043,.030,.05,.017,STEEL,.013)
        gear.clevis((0,0,.068),Y,.012,.1)
        f.socket('CarSwivel',self.swivel_eye(gear,.068*Z,Z,.012),'Traveler')
        return car.finish()

    def sheet_block(self,lower=False):
        """Upper double block or lower return block. +Z runs from the attachment to the other block.
        Fall sockets are the four tangent points, shared with the live running rigging.
        """
        f=self.f
        part = 'ReturnBlock' if lower else 'SheetBlock'
        m=f.Mesh('SM_HR69_'+part)
        k=Fittings(f,m)
        k.turn((0,0,0),Z,[(.006,.023),(.006,.027),(.010,.029),(.024,.026),
                           (.035,.016),(.071,.016),(.074,.031),(.082,.033),(.089,.027),(.089,0)],STEEL)
        k.bush((0,0,.055),Z,.023,.015,.017,BLACK)
        hub=Vector((0,0,.174))
        for y in ([0] if lower else [-.021,.021]):
            c=hub+y*Y
            k.sheave(c,Y,.063,.032,.011,n=32)
            arc=[c+.060*(X*cos(t*pi/30)+Z*sin(t*pi/30)) for t in range(31)]
            rope.braid(m,arc,.016,rope.MAIN)
        # Ordered by position in the purchase, from the becket to the tail.
        if lower:
            falls=[(-.060,-.043),(.060,0),(-.060,0),(.060,.043)]
            for s in (-1,1):
                c=hub+s*.043*Y
                k.sheave(c,Y,.063,.024,.011,n=26)
                # One eye splice and a lead down to the concealed drive.
                if s<0:
                    with self.yacht.parts.record('Deck','MainsheetEyeSplice',m):
                        splice = rope.eye_splice(m,c,X,Z,.060,.016,rope.MAIN)
                else:
                    rope.braid(m,rope.fair([c+.060*X,c+.060*X-.07*Z,c+.042*X-.115*Z,
                                           c+.018*X-.146*Z,c-.168*Z]),.016,rope.MAIN)
            for side in (-1,1):
                k.lens(hub+Y*side*.021,-Z,Y,.087,.051,.022,.006,BLACK,.013)
        else:
            falls=[(-.060,.021),(.060,.021),(-.060,-.021),(.060,-.021)]
            k.lens(hub,-Z,Y,.087,.051,.026,.006,BLACK,.013)
        for j,(x,y) in enumerate(falls):
            point = splice if lower and j==0 else hub+x*X+y*Y
            f.socket(('Return' if lower else 'Fall')+str(j),point,part)
        w=.066 if lower else .048
        for s in (-1,1):
            c=hub+s*w*Y
            k.lens(c,-Z,Y,.093,.054,.022,.014,CARBON,.013,18)
            k.lens(c+s*.008*Y,-Z,Y,.078,.036,.013,.005,ALLOY,.014)
            k.bush(c+s*.012*Y,Y,.027,.013,.009,BLACK)
            for u in (-.026,.026):
                k.bolt(c+s*.007*Y+u*X+.027*Z,s*Y,.005,True)
        k.clevis(hub,Y,.0125,2*w+.036)
        self.yacht.soft(m,(0,0,.092),(.049,2*w+.015,.024),BLACK,.010)
        k.clevis((0,0,.092),Y,.007,2*w+.019)
        return m.finish()

    def genoa_lead(self,s):
        return Vector((-.68,s*2.25,self.yacht.z(-.68)+.120))

    def genoa_car(self,s):
        f,h=self.f,self.yacht.h
        k=Fittings(f,h)
        p=self.genoa_lead(s)-.120*Z
        # Seat both ends of the rail on the rising deck.
        slope = (self.yacht.z(.86)-self.yacht.z(-2.28))/3.14
        f.kit_part('GenoaTrackHeavy',-.71,p.y,self.yacht.z(-.71),length=3.14,
                   rail_only=True,mount_axis=(-slope,0,1))
        for u in (-2.222,.802):
            stop=Vector((u,p.y,self.yacht.z(u)+.021))
            self.yacht.soft(h,stop,(.082,.077,.041),RUBBER,.012)
            k.bolt(stop+.020*Z,Z,.010,True)
        # The sheet leads under the car's roller, along the track to the winch.
        axle=p+.180*Z
        self.yacht.soft(h,p+.031*Z,(.272,.092,.046),CARBON,.018)
        self.yacht.soft(h,p+.058*Z,(.240,.104,.020),ALLOY,.014)
        for side in (-1,1):
            k.lens(axle+Y*.040*side,-Z,Y,.121,.054,.103,.017,CARBON,.016,18)
            k.lens(axle+Y*.050*side,-Z,Y,.117,.042,.062,.006,STEEL,.017)
            k.bush(axle+Y*.054*side,Y,.033,.014,.009,BLACK)
            for dx in (-.108,.108):
                k.bolt(p+X*dx+Y*.026*side+Z*.067,Z,.007,True)
        k.sheave(axle,Y,.066,.044,.013,n=42)
        k.clevis(axle,Y,.014,.12)
        for dx in (-.088,.088):
            k.clevis(p+dx*X+Z*.081,Y,.007,.105)
        f.socket('JibLead_'+('S' if s>0 else 'P'),self.genoa_lead(s))

    def chainplates(self,s,tag):
        """Pin centres stay fixed. Rotate each rigging screw onto its own shroud."""
        f,h=self.f,self.yacht.h
        k=Fittings(f,h)
        y=s*2.56
        for item,x,target in [('Upper',.21,(.38,s*2.46,9.65)),('Lower',.03,(1.25,0,9.44))]:
            name='Chainplate'+item+'_'+tag
            centre=Vector((x,y,self.yacht.z(x)))
            at=Vector((x,y,self.yacht.z(.21)+.145))
            axis=(Vector(target)-at).normalized()
            self.yacht.soft(h,centre+.007*Z,(.162,.187,.018),RUBBER,.024)
            self.yacht.soft(h,centre+.018*Z,(.154,.179,.018),STEEL,.023,.005)
            for dx in (-.054,.054):
                for dy in (-.064,.064):
                    k.bolt(centre+X*dx+Y*dy+.027*Z,Z,.011)
            for sign in (-1,1):
                k.lens(at+X*.035*sign,-Z,X,.124,.039,.052,.018,STEEL,.013)
                k.bush(at+X*.046*sign,X,.024,.012,.008,BLACK)
                k.line([centre+X*.043*sign+Y*v+.028*Z for v in (-.054,.054)],.004,STEEL,8)
            k.clevis(at,X,.0115,.104)
            # Use the library's threaded open body, with the toggle seated on
            # the pin. Terminate the wire at the swage, leaving the body open.
            scale=2.34
            f.kit_part('Turnbuckle',*(at-axis*.004*scale),yaw=pi/2,
                       mount_axis=axis,mount_scale=scale)
            for d in (.040,.274,.347):
                k.turn(at+d*axis,axis,[(-.007,.009),(-.007,.016),(.005,.016),
                                       (.008,.013),(.008,.009)],STEEL,6)
            k.bush(at+axis*.376,axis,.014,.008,.021,BLACK)
            f.socket(name,at)
            f.socket('Swage'+item+'_'+tag,at+axis*(.212*scale))

    def spreader(self,m,z,tip,level,s):
        f,k=self.f,Fittings(self.f,m)
        base=Vector((1.25,s*.103,z))
        end=Vector(tip)
        d=(end-base).normalized()
        side=Vector((d.y,-d.x,0)).normalized()
        # Flattened, tapered foil seated in a root ferrule and shouldered tip.
        f.bar(m,[base+.107*d,base+.277*d,end-d*.112,end-.070*d],
              [(.196,.094),(.191,.091),(.106,.051),(.105,.05)],ALLOY,16)
        f.bar(m,[base+t*d for t in (-.038,.048,.094,.136,.149)],
              [(.26,.196),(.26,.176),(.224,.132),(.21,.119),(.203,.11)],STEEL,16)
        f.bar(m,[base+t*d for t in (.137,.147,.161,.165)],
              [(.217,.122),(.219,.124),(.218,.121),(.201,.104)],BLACK,16)
        f.bar(m,[end+t*d for t in (-.116,-.106,-.025,.022,.041)],
              [(.11,.062),(.13,.075),(.125,.092),(.096,.092),(.058,.059)],BLACK,16)
        # Terminal guard and insulating boot under the two-piece clamp.
        f.bar(m,[end+t*d for t in (-.111,-.102,-.086,-.079)],
              [(.121,.065),(.136,.081),(.135,.085),(.128,.080)],STEEL,16)
        for c,span,r in [(base+d*.081,.235,.025),(end-.03*d,.127,.015)]:
            for sign in (-1,1):
                k.turn(c+side*sign*(span/2),side*sign,[(-.012,r),(.004,r),(.006,.86*r),
                       (.006,.56*r),(.012,.51*r),(.012,0)],STEEL,12)
                k.turn(c+side*sign*(span/2),side*sign,[(.011,.37*r),(.0125,.37*r),(.0125,0)],BLACK,6)
        # A clamping saddle carries the continuous shroud. Align the diagonal
        # terminal to the exact next root instead of making a vertical stub.
        above=((.52,s*2.26,16.67),(.64,s*2,23.51),(1.445,0,30.17))[level-1]
        below=((.21,s*2.56,2.0175),(.38,s*2.46,9.65),(.52,s*2.26,16.67))[level-1]
        for target in (above,below):
            direction=(Vector(target)-end).normalized()
            k.turn(end,direction,[(.024,.023),(.048,.024),(.052,.019),
                                  (.061,.018),(.069,.011),(.102,.009),(.105,.005)],STEEL,16)
            k.bush(end+direction*.057,direction,.019,.012,.007,BLACK,14)
        for sign in (-1,1):
            cap=end+.043*sign*side
            k.turn(cap,side*sign,[(-.014,.020),(-.008,.025),(.005,.025),(.008,.022),
                                  (.008,.014),(.009,.014),(.009,0)],STEEL,16)
            k.turn(cap,side*sign,[(.008,.008),(.010,.008),(.010,0)],BLACK,6)
        if level<3:
            up=(Vector((1.25,0,(16.46,23.30)[level-1]))-end).normalized()
            k.turn(end,up,[(.024,.012),(.071,.014),(.083,.011),(.129,.011),(.142,.006)],STEEL,12)
        # The diagonal enters the mast just below the spreader socket.
        down=Vector((.03,s*2.56,2.0175) if level==1 else below)
        tang=Vector((1.25,0,z-.09))
        axis=(down-tang).normalized()
        entry=tang+axis*(.141/abs(axis.y))
        k.turn(entry,axis,[(-.089,.022),(-.028,.037),(.017,.037),(.035,.021),(.041,.012),
                           (.123,.012),(.133,.006)],STEEL,12)
        k.bush(entry+.039*axis,axis,.023,.011,.015,BLACK,16)
        f.bar(m,[entry-.061*s*Y,entry+.014*s*Y],[(.128,.252),(.069,.121)],BLACK,12)
        for sign in (-1,1):
            k.bolt(entry+.012*s*Y+sign*.048*Z,s*Y,.009,True)

    def masthead(self,m):
        f,k=self.f,Fittings(self.f,m)
        # Long aft crane with twin cheek plates. Hounds have their own
        # forward-facing tang and a ferrule around the forestay.
        p=Vector((.936,0,31.32))
        q=Vector((1.445,0,30.17))
        for s in (-1,1):
            k.lens(p+s*.035*Y,X,Y,.316,.052,.093,.014,STEEL,.014)
            k.lens(q+s*.022*Y,-X,Y,.082,.046,.062,.014,STEEL,.011)
            v=(Vector((-10.28,s*2.14,1.988))-p).normalized()
            k.turn(p,v,[(.022,.013),(.086,.014),(.103,.011),(.196,.011),(.21,.006)],STEEL,12)
        for at,r,w in ((p,.017,.105),(q,.014,.078)):
            k.line([at-Y*w/2,at+Y*w/2],r,STEEL,12)
        d=(Vector((9.61,0,2.38))-q).normalized()
        k.turn(q,d,[(.028,.016),(.064,.023),(.09,.017),(.201,.015),(.216,.006)],STEEL,16)
        for s in (-1,1):
            k.bush(p+.044*s*Y,Y,.031,.016,.010,BLACK)
            k.bush(q+.032*s*Y,Y,.024,.012,.007,BLACK)
            for x in (.104,.17):
                k.bolt(p+x*X+.042*s*Y,s*Y,.011,True)
        f.lathe(m,1.25,0,[(.127,31.291),(.13,31.314),(.076,31.348),(.043,31.365),
                         (.022,31.392),(0,31.392)],STEEL,24)
        k.line([(1.25,0,31.36),(1.25,0,31.77)],.013,STEEL)
        f.lathe(m,1.25,0,[(.039,31.5),(.042,31.515),(.035,31.558),(.04,31.566),(0,31.566)],STEEL,20)

    def tensioner(self,origin,d):
        """Pin-mounted hydraulic backstay adjuster with a gland and a hose union."""
        f,h=self.f,self.yacht.h
        k=Fittings(f,h)
        seat=origin-.08*Z
        self.yacht.soft(h,seat+.012*Z,(.214,.148,.024),STEEL,.024)
        for s in (-1,1):
            k.lens(origin+.037*s*Y,-Z,Y,.064,.032,.070,.015,STEEL,.013)
            for u in (-.079,.079):
                k.bolt(seat+s*.046*Y+u*X+.024*Z,Z,.009)
        k.clevis(origin,Y,.012,.096)
        k.lens(origin,d,Y,.082,.029,.02,.041,STEEL,.013)
        for pos,r,L,mat in ((.103,.031,.062,STEEL),(.147,.046,.038,BLACK),(.185,.043,.038,STEEL),
                            (.511,.041,.63,ALLOY),(.831,.044,.031,STEEL),(.855,.043,.028,BLACK),
                            (.872,.028,.018,RUBBER),(1.064,.016,.382,STEEL),(1.263,.023,.038,BLACK),
                            (1.302,.018,.06,STEEL)):
            k.bush(origin+pos*d,d,r,.006,L,mat,24)
        k.turn(origin,d,[(1.328,.017),(1.341,.013),(1.39,.012),(1.404,.006)],STEEL,20)
        side=d.cross(Y).normalized()
        c=origin+.189*d
        k.bolt(c+side*.044,side,.016)
        k.line([c+side*.056,c+side*.091,c+side*.104-.025*d,seat+.125*X+.028*Z],.009,RUBBER,12)
        k.bush(seat+.125*X+.023*Z,Z,.019,.007,.046,STEEL,16)

    def furler(self):
        """Deck-mounted hydraulic headsail drive aligned to the forestay."""
        f,h=self.f,self.yacht.h
        k=Fittings(f,h)
        p=Vector((9.61,0,2.38))
        d=(Vector((1.445,0,30.17))-p).normalized()
        base=p-.238*d
        foot=Vector((base.x,0,self.yacht.z(base.x)))
        self.yacht.soft(h,foot+.016*Z,(.293,.290,.032),STEEL,.042)
        # Bridge the deck, keeping the anchor cable clear beside the drive.
        for s in (-1,1):
            self.yacht.soft(h,foot+.086*s*Y+.055*Z,(.157,.042,.073),STEEL,.018,.008)
            for i in (-1,1):
                k.bolt(foot+.108*s*Y+.108*i*X+.032*Z,Z,.012)
        k.turn(p,d,[(-.233,0),(-.233,.095),(-.218,.117),(-.192,.12),(-.182,.145),
                    (-.118,.145),(-.089,.139),(-.066,.082),(-.062,0)],CARBON,44)
        for t,r,w,mat in [(-.211,.128,.012,STEEL),(-.181,.152,.018,ALLOY),(-.103,.151,.017,ALLOY),
                           (-.076,.112,.025,BLACK),(-.055,.075,.028,STEEL),(-.025,.054,.043,BLACK),
                           (.012,.048,.038,STEEL),(.067,.027,.079,ALLOY)]:
            k.bush(p+t*d,d,r,.008,w,mat,32)
        along=Y.cross(d)
        for i in range(12):
            u=cos(i*pi/6)*Y+sin(i*pi/6)*along
            k.bolt(p-.093*d+.136*u,d,.008,True)
        # Gearbox, service cover, twin compression fittings and hose loops.
        c=p-.146*d-.134*Y
        k.turn(c,-Y,[(-.021,.067),(.061,.067),(.074,.059),(.076,0)],BLACK,28)
        k.bush(c+.078*(-Y),Y,.060,.009,.009,STEEL,24)
        for a in range(6):
            k.bolt(c-.084*Y+.043*(X*cos(a*pi/3)+Z*sin(a*pi/3)),-Y,.006,True)
        for offset in (-.022,.022):
            q=c-.031*Y+Z*offset
            k.turn(q,-X,[(.052,.014),(.08,.014),(.082,.009),(.097,.009)],STEEL,6)
            outlet=q-X*(.186+offset)
            outlet.z=foot.z+.054
            k.hose([q-.091*X,q-.115*X,outlet+Z*(.064+offset),outlet+.009*Z],.008)
            k.bush(outlet,Z,.020,.008,.028,STEEL,16)
        f.kit_part('ShackleD',*(p-.079*along-.046*d),mount_scale=3.4,mount_axis=d)
        k.lens(p-.079*along-.046*d,along,Y,.055,.020,.024,.026,STEEL,.009)
        f.socket('ForestayTack',p)

    def mast_heel(self):
        """Deck collar and halyard returns. Put stationary deck gear in the Nanite
        hull, keeping the non-Nanite bending mast free of close-up fastener geometry.
        """
        f,h=self.f,self.yacht.h
        k=Fittings(f,h)
        p=Vector((1.25,0,self.yacht.z(1.25)))
        self.yacht.soft(h,p+.012*Z,(.674,.676,.044),RUBBER,.139)
        self.yacht.soft(h,p+.035*Z,(.654,.667,.029),ALLOY,.136)
        k.turn(p,Z,[(.042,.199),(.042,.231),(.052,.235),(.071,.231),(.078,.210),
                    (.101,.207),(.113,.199),(.113,.172)],RUBBER,48)
        k.bush(p+.083*Z,Z,.218,.205,.019,STEEL,48)
        for i in range(12):
            t=i*pi/6
            k.bolt(p+.268*cos(t)*X+.243*sin(t)*Y+.05*Z,Z,.012)
        for s in (-1,1):
            for i in range(3):
                side=s*Y
                foot=p+(i-1)*.137*X+.286*side
                axle=foot+.147*Z
                for t in (-1,1):
                    k.lens(axle+Y*t*.024,-Z,Y,.101,.034,.053,.011,STEEL,.010)
                k.sheave(axle,Y,.049,.030,.012,n=26)
                k.clevis(axle,side,.009,.064)
                # Turn the halyard under the grooved roller to a low lead
                # through the deck, clear of the pin and cheek plates.
                exit_pt=Vector((1.25+(i-1)*.078,s*.145,2.762+i*.068))
                lead=[foot-.052*X+.052*Z]
                lead += [foot+X*(-.027-.025*cos(t*pi/16))+Z*(.077+.025*sin(t*pi/16)) for t in range(9)]
                lead.append(axle-.045*Z)
                lead += [axle+.045*(X*cos(t*pi/20)-Z*sin(t*pi/20)) for t in range(9,-1,-1)]
                lead.extend([axle+.045*X+.083*Z,exit_pt])
                rope.braid(h,lead,.016,(rope.BLUE,rope.RED,'blue_white_mix')[i],10)
                # Through-deck thimble directly beneath the tangent point.
                k.bush(lead[0],Z,.02,.009,.013,STEEL,16)
                self.yacht.soft(h,exit_pt,(.049,.027,.102),BLACK,.013)
                k.bolt(exit_pt+side*.013+.033*Z,side,.006,True)
            # Two scalloped landing pads let a cylindrical winch base seat
            # against the elliptical spar. The drum axis points outboard.
            base=Vector((1.24,.161*s,3.145))
            k.turn(base,side,[(-.068,.106),(-.021,.128),(-.004,.127),(.002,.117),(.002,0)],ALLOY,32)
            # A vertical lead from a mast exit to the drum. Rotation from
            # deck normal to the mast cheek puts local Y along -s*Z.
            release = .27 if s>0 else pi+.27
            start = 0 if s>0 else pi
            f.kit_part('Winch70',*base,yaw=release+.54,mount_axis=side,scale=.675)
            d = .014
            wrap = rope.winch70(base,side,X,.675,d,start,release,3)
            throat = base+.076*s*X-.025*side+.348*Z
            self.yacht.soft(h,throat,(.046,.053,.10),BLACK,.013)
            head = rope.fair([throat,throat+.060*side-.095*Z,wrap[0]+.065*Z,wrap[0]])
            top = Vector((1.245,s*.304,2.979))
            k.line([top-.18*side-.055*Z,top-.18*side-.015*Z,top+.083*side-.015*Z,
                    top+.092*side+.008*Z],.008,STEEL)
            coil = rope.hank(top,-s*X,side,-Z,d,.191,.700,4)
            lead = rope.fair([wrap[-2],wrap[-1],wrap[-1]-.067*Z,top+.055*s*X+.027*Z,top,coil[1]])
            colour = 'blue_white_mix' if s<0 else rope.RED
            end = coil[-1]-.120*s*X+.022*side-.462*Z
            tail = rope.fair([coil[-1],coil[-1]-.057*s*X-.020*Z,
                              end+.309*Z,end+.13*Z-.012*s*X,end])
            rope.braid(h,head[:-1]+wrap[:-2]+lead+coil[2:-1]+tail,d,colour,10,seal=True)
            axis = (tail[-1]-tail[-2]).normalized()
            rope.whipping(h,end-.010*axis,axis,.5*d,rope.BLUE,6)
            # The second halyard is stowed behind the working one.
            with self.yacht.parts.record('Deck','HalyardCoil',h):
                spare = rope.hank(top-.061*side+.032*X,X,side,-Z,d,.206,.769,3)
                # The halyard comes out of the spar above the keeper.
                exit_pt = spare[0]-.104*side+.140*Z
                self.yacht.soft(h,exit_pt,(.045,.041,.062),BLACK,.012)
                approach = rope.fair([exit_pt,spare[0]-.047*X-.040*side+.069*Z,
                                      spare[0]-.029*X-.010*side+.018*Z,spare[0]])

                end = spare[-1]+.133*X-.432*Z
                tail = rope.fair([spare[-1],spare[-1]+.082*X-.051*Z,end+.151*Z,end])
                rope.braid(h,approach[:-1]+spare[:-1]+tail,d,rope.BLUE,10,seal=True)
                rope.whipping(h,end+.012*Z,Z,d*.5,rope.RED,6)
