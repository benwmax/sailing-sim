"""Fixed deck fittings. Blender metres, X forward and Y port. One packed mesh per boat.

blender -b --factory-startup --python-exit-code 1 -P Tools/blender/build_deck_fittings.py -- Artifacts/refit12 [Catalina22 ...]
"""
import sys
from pathlib import Path
from math import pi, cos, sin, tau, atan2
import bpy
from mathutils import Matrix, Vector

TOOLS = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(TOOLS / p) for p in ("blender", "boatkit", "boats/maxi", "shipkit/catalina22")]
import bk_geom as G
from boat_packs import pack_slots

STEEL, BLACK, WOOD = "Stainless", "BlackPlastic", "Wood"
GLASS, GRIP, WHITE = "CabinWindow", "NonSkid", "Deck"
parts = []


def mat(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def add(ob, bevel=0):
    if bevel:
        G.finish(ob, bevel, weighted=False)
    parts.append(ob)
    return ob


def pad(c, size, slot=WHITE, corner=.018, bevel=.003, rot=(0, 0, 0)):
    w, d, h = size
    ob = add(G.prism(slot, G.rrect(w, d, corner), -h/2, h/2, mat(slot)), min(bevel, h*.43))
    ob.location, ob.rotation_euler = c, rot
    return ob


def panel(x, y, z, width, height, depth, slot, r=.012, bevel=.003):
    return pad((x, y, z), (height, width, depth), slot, r, bevel, (0, -pi/2, 0))


def pin(a, b, r, slot=STEEL, n=24):
    return add(G.cyl(slot, a, b, r, mat(slot), n), min(.001, r*.1) if r > .01 else 0)


def line(path, r, slot=STEEL, n=10, loop=False):
    return add(G.tube(slot, path, r, mat(slot), n, closed=loop))


def disc(x, y, z, r, height, slot=STEEL):
    return pin((x, y, z), (x, y, z+height), r, slot, 36)


def hatch(x, y, z, length, width, angle=0):
    """Seat locker with a seam, rounded lip, twin butt hinges and a recessed ring pull."""
    start = len(parts)
    side = 1 if y > 0 else -1
    pad((x, y, z), (length, width, .014), "Rubber", .035)
    pad((x, y, z+.012), (length-.012, width-.012, .024), WHITE, .033, .008)
    pad((x, y, z+.024), (length-.065, width-.064, .004), GRIP, .024)
    for sign in (-1, 1):
        hx, hy = x+sign*(length/2-.121), y+side*(width/2-.023)
        pad((hx, hy, z+.026), (.068, .042, .005), STEEL, .006)
        pin((hx-.037, hy, z+.03), (hx+.037, hy, z+.03), .005)
        for q in (-1, 1):
            disc(hx+q*.022, hy-side*.013, z+.028, .003, .002, BLACK)
    py = y-side*(width/2-.053)
    disc(x, py, z+.022, .031, .007)
    disc(x, py, z+.029, .024, .002, BLACK)
    line([(x+.018*cos(a*tau/24), py+.018*sin(a*tau/24), z+.033) for a in range(24)], .003, loop=True)
    m = Matrix.Translation((x,y,z))
    for ob in parts[start:]:
        ob.matrix_basis = m @ Matrix.Rotation(angle, 4, 'Y') @ m.inverted() @ ob.matrix_basis


def instrument(x, y, z, r, angle, bezel=BLACK):
    for d, radius, slot in ((.023,r,bezel),(.03,r*.9,STEEL),(.034,r*.83,GLASS)):
        pin((x-d,y,z), (x-d+.022,y,z), radius, slot, 48)
    for i in range(24):
        a = tau*i/24
        pin(*[(x-.036,y+t*r*sin(a),z+t*r*cos(a)) for t in (.58 if i%3==0 else .69,.76)], .0017,WHITE,6)
    pin((x-.04,y,z),(x-.04,y+.55*r*sin(angle),z+.55*r*cos(angle)),.003,"RedPlastic")
    pin((x-.043,y,z),(x-.033,y,z),.006)


def Catalina22():
    import deck_c22 as deck
    x = deck.CB["x"][0]
    lo, hi = deck.bridge_z(), deck.top_z(x,.27)
    def width(z):
        return .22+.05*(z-lo)/(hi-lo)
    # Teak faces leave a dark joint over each backing strip in the existing jambs.
    for i in range(3):
        a, b = lo+i*(hi-lo)/3+.005, lo+(i+1)*(hi-lo)/3-.004
        outline = [(a,-width(a)),(b,-width(b)),(b,width(b)),(a,width(a))]
        ob = add(G.prism("drop", outline, -.003, .024, mat(WOOD)),.005)
        ob.rotation_euler.y = -pi/2
        ob.location.x = x
        panel(x-.027,0,b-.012,2*width(b)-.016,.019,.011,WOOD)
    for s in (-1,1):
        panel(x-.029,s*.259,(lo+hi)/2,.053,hi-lo+.038,.054,WOOD).rotation_euler.x = -s*.072
        for z in (lo+.047,lo+.315,hi-.038):
            y = s*(width(z)+.014)
            pin((x-.059,y,z),(x-.054,y,z),.006)
        pad((-1.65,s*.642,.759), (1.64,.059,.045),WOOD,.027,.009)
        for cx,l in ((-1.398,1.125),(-2.493,.966)):
            dz = deck.seat_z(cx-l/2)-deck.seat_z(cx+l/2)
            hatch(cx,s*.465,deck.seat_z(cx)+.006,l,.308,atan2(dz,l))
        path = [(u,s*.302,deck.seat_z(u)-.004) for u in [-3+i*.11 for i in range(21)]]
        line(path,.014,WHITE,16)
        disc(-.93,s*.223,.099,.035,.007)
        disc(-.93,s*.223,.106,.026,.003,BLACK)
        for y in (-.012,0,.012):
            pin((-.954,s*.223+y,.11),(-.906,s*.223+y,.11),.0025)
    panel(x-.036,0,lo,.59,.054,.104,WOOD)
    panel(x-.036,0,hi+.029,.624,.074,.083,WOOD)
    panel(x-.082,0,hi-.019,.053,.119,.014,STEEL)
    pin((x-.103,0,hi-.055),(x-.087,0,hi-.055),.013)
    pad((x-.099,0,lo-.079),(.205,.581,.066),WHITE,.037,.018)
    for i in range(4):
        pad((x-.032-.046*i,0,lo-.044),(.038,.532,.009),WOOD,.01)
    for s in (-1,1):
        pad((x+.288,s*.323,hi+.052),(.651,.045,.048),WOOD,.018,.008)
    instrument(x,.414,.949,.089,.82)
    panel(x-.01,-.422,.948,.179,.166,.033,BLACK)
    panel(x-.029,-.422,.96,.151,.098,.012,GLASS)
    for i in range(4):
        panel(x-.03,-.47+i*.032,.889,.021,.012,.012,"Aluminium")


def Corsair880():
    # The wide coamings carry the beams. Leave the inner walkway clear.
    for s in (-1,1):
        y = s*.452
        pad((-2.32,y,.743), (2.74,.354,.361), WHITE,.052,.03)
        for x,l in ((-1.637,1.28),(-2.968,1.30)):
            hatch(x,y,.926,l,.32)
        pad((-2.4,s*.634,1.054),(2.32,.078,.092),WHITE,.036,.015)
        pad((-2.4,s*.634,1.1),(2.25,.053,.009),GRIP,.022)
        for x in (-1.39,-2.43,-3.39):
            pad((x,s*.205,.596),(.66,.068,.063),WHITE,.031,.018)
            pad((x,s*.205,.628),(.61,.043,.006),"Rubber")
        # Shallow recessed line bags below the primary winches.
        pad((-1.29,s*.605,.992),(.378,.045,.118),"SailCover",.022,.014)
        pin((-1.48,s*.581,1.045),(-1.1,s*.581,1.045),.008,BLACK)
        for j in range(3):
            x = -1.35+.046*j
            line([(x-.018,s*.583,1.037),(x-.018,s*.586,1.087),(x,s*.59,1.104),(x+.018,s*.59,1.084),(x+.018,s*.59,1.035)],.006,"Rope")
        pad((-.49,s*.338,1.542),(.92,.044,.046),"Aluminium")
    panel(-.96,0,1.178,.632,.65,.036,BLACK,.056)
    panel(-.981,0,1.178,.602,.619,.023,"Aluminium",.046)
    panel(-.995,0,1.18,.573,.59,.018,"Rubber",.039)
    panel(-1.006,0,1.18,.544,.56,.014,GLASS,.034)
    for s in (-1,1):
        panel(-1.015,s*.288,1.18,.021,.538,.021,STEEL)
        instrument(-.956,s*.425,1.308,.079,1.3*s)
    for z in (.89,1.167,1.473):
        panel(-1.021,0,z,.53,.02,.024,BLACK)
    panel(-1.031,0,1.409,.167,.038,.034,"Aluminium")
    pad((-1.058,0,.818),(.233,.538,.069),WHITE,.038,.017)
    pad((-1.068,0,.854),(.184,.477,.008),GRIP)
    pad((-.55,0,1.558),(.875,.621,.041),WHITE,.039,.014)
    pad((-.56,0,1.58),(.784,.54,.008),GRIP,.033)


def Maxi():
    import maxi_hull as H
    def deck(x,y=0):
        st = H.station_at(x)
        return st["sheer"]+H.REF["deck_camber"]*(1-(y/st["half_deck"])**2)
    for p in H.REF["deck"]["pedestals"]:
        x = p["x"]
        z = deck(x)-.55
        pad((x,0,z-.04),(.55,.465,.135),"CarbonMatte",.084,.019)
        pad((x,0,z+.035),(.412,.339,.036),"Aluminium",.071,.009)
        pad((x,0,z+.081),(.307,.27,.077),BLACK,.069,.021)
        for s in (-1,1):
            for k in (-1,1):
                disc(x+.165*k,s*.123,z+.049,.015,.012)
            pad((x,s*.079,z+.43),(.112,.02,.58),"Aluminium",.009,.006)
            pad((x,s*.09,z+.458),(.081,.015,.427),"CarbonMatte",.006)
            # Concentric bearing covers on the existing crank axis and opposite handles.
            for y,w,r,slot in ((.0,.133,.135,"Carbon"),(.132,.015,.111,"Aluminium"),(.146,.014,.088,BLACK),(.16,.009,.057,STEEL)):
                pin((x,s*y,z+.85),(x,s*(y+w),z+.85),r,slot,40)
            for i in range(8):
                a = tau*i/8
                u,v = x+.097*sin(a),z+.85+.097*cos(a)
                pin((u,s*.147,v),(u,s*.153,v),.007,"Carbon")
            u,v = x+s*.30*cos(.6),z+.85+s*.30*sin(.6)
            pin((u,s*.164,v),(u,s*.214,v),.036,STEEL)
            for j in range(6):
                pin((u,s*(.214+j*.019),v),(u,s*(.227+j*.019),v),.024,"Rubber")
            pin((u,s*.326,v),(u,s*.338,v),.024,"RedPlastic")
            for k in (-1,1):
                y = s*(.61+k*.26)
                floor = deck(x,2.35)-.55
                pad((x,y,floor+.027),(.876,.104,.071),"CarbonMatte",.042,.014)
                pad((x,y,floor+.063),(.794,.082,.006),"Rubber",.033)
                for q in (-1,1):
                    disc(x+q*.383,y,floor+.065,.009,.005)
    z = deck(-4.6,2.05)+.52
    # Coachroof hatch and twin banks of halyard exits.
    for w,l,h,slot in ((1.43,1.64,.028,"CarbonMatte"),(1.34,1.55,.051,"Aluminium"),(1.283,1.493,.066,GLASS)):
        pad((-3.90,0,z+h/2-.015),(l,w,h+.038),slot,.095,.014)
    panel(-4.632,0,z-.302,1.35,.794,.086,"CarbonMatte",.073)
    panel(-4.685,0,z-.314,1.203,.742,.026,GLASS,.057)
    for k in range(3):
        panel(-4.702,0,z-.148-.183*k,1.174,.022,.018,BLACK)
    for s in (-1,1):
        panel(-4.635,s*1.26,z-.225,.721,.307,.084,"CarbonMatte",.052)
        for j in range(4):
            y = s*(1.033+.149*j)
            h = z-.183
            pin((-4.722,y,h),(-4.66,y,h),.061,"Aluminium")
            pin((-4.727,y,h),(-4.701,y,h),.045,BLACK)
            path = [(-4.73,y,h),(-4.84,y,h-.055),(-4.96,y,h-.37),(-5.10,y,deck(-5.1,2.35)-.523)]
            path += [(-5.28-.024*j+.156*cos(t), y+.054*sin(t), deck(-5.28,2.35)-.537+.005*t/pi)
                     for t in (k*tau/32 for k in range(97))]
            line(path,.011,("Rope","RedPlastic","SailCover","Rope")[j])
        for x in (-6.96,-9.19):
            pad((x,s*2.316,deck(x,2.35)-.262),(.958,.094,.345),"CarbonMatte",.036,.015)
            for j in range(4):
                pin((x-.36+j*.236,s*2.255,deck(x,2.35)-.24),(x-.36+j*.236,s*2.34,deck(x,2.35)-.24),.061,"Aluminium")


def Hobie16():
    sys.path.insert(0,str(TOOLS/"shipkit/hobie16"))
    import platform_hobie16 as platform
    platform.H.solve_depth()
    layout = platform.layout()
    x0,x1 = layout["tramp_x"]
    yi,ye = layout["tramp_y"]
    trim = platform.P["trampoline"]

    def point(x,y,h):
        return (x,y,platform.tramp_top(layout,x,y)+h)

    def eye(x,y):
        z = point(x,y,0)[2]
        disc(x,y,z-.001,.017,.005,"Rubber")
        line([(x+.011*cos(tau*i/16),y+.011*sin(tau*i/16),z+.005) for i in range(16)],.0027,"Aluminium",6,True)

    for s in (-1,1):
        for y in (s*(yi+.013),s*(ye-.019)):
            line([point(x0+(x1-x0)*i/34,y,.003) for i in range(35)],.011,"SailCover")
            for off in (.014,.02):
                line([point(x0+(x1-x0)*i/34,y+s*off*(1 if abs(y)<.3 else -1),.003) for i in range(35)],.0014,"Rope",6)
        for x in (x0+.012,x1-.015):
            line([point(x,s*(yi+(ye-yi)*i/16),.004) for i in range(17)],.01,"SailCover")
        y = yi+.03
        while y < ye-.02:
            eye(x0+.02,s*y)
            y += trim["rear_lacing_pitch_m"]
        for end in ("f","r"):
            x,y = layout[end+"x"],s*layout["yc"]
            z = layout["z"+end]+platform.P[("front" if end=="f" else "rear")+"_crossbar"]["height_m"]/2+.008
            pad((x,y,z),(.148,.084,.014),"CarbonMatte",.021)
            for sign in (-1,1):
                disc(x+.048*sign,y,z+.006,.012,.005)
                disc(x+.048*sign,y,z+.011,.005,.002,BLACK)
            for j in range(3):
                xx = x+(-1 if end=="f" else 1)*(.104+.018*j)
                pad((xx,y,platform.frame_z(layout,xx)),(.011,.051,.068),"Rubber",.005,.004)
    k = 0
    lace = []
    while x0+.04+k*trim["lacing_pitch_m"]/2 < x1-.02:
        x = x0+.04+k*trim["lacing_pitch_m"]/2
        y = (yi+.02)*(-1 if k%2 else 1)
        eye(x,y)
        lace.append(point(x,y,.006))
        k += 1
    line(lace,.0035,"Rope")
    for x,y,z in (lace[0],lace[-1]):
        for j in range(3):
            line([(x+.006*cos(tau*i/12),y+j*.005,z+.006*sin(tau*i/12)) for i in range(12)],.0027,"Rope",6,True)


def J22():
    # Surveyed on SM_J22H_Hull. The hatch follows the slight fall toward the mast.
    for s in (-1,1):
        y = .307*s
        pad((-.255,y,.92),(.695,.036,.045),WOOD,.012,.006,(0,.062,0))
        pad((-.255,y,.943),(.672,.019,.009),STEEL,.007,.003,(0,.062,0))
        for x in (-.562,-.271,.042):
            disc(x,y,.947-.062*(x+.255),.005,.002,BLACK)
        pad((-.575,y,.921),(.052,.054,.062),BLACK,.012,.007)
        # Fixed track clamps leave the moving car and tiller free.
        y = s*.557
        pad((-2.06,y,.404),(.116,.086,.035),"Aluminium")
        pad((-2.06,y,.426),(.088,.048,.027),"Rubber")
        for x in (-2.102,-2.018):
            disc(x,y,.418,.009,.008)
        for z in (.475,.664,.866):
            pin((-.583,s*.259,z),(-.57,s*.259,z),.005)
    panel(-.584,0,.926,.577,.042,.041,WOOD,.011,.005)
    panel(-.609,0,.926,.084,.032,.011,STEEL)
    panel(-.615,0,.926,.058,.014,.005,"Rubber")
    pad((-.55,0,.405),(.107,.524,.04),WOOD,.018,.008)
    for x in (-.579,-.551,-.523):
        pad((x,0,.426),(.012,.453,.005),"Rubber",.005)
    for x in (-.464,-.157):
        for y in (-.065,.065):
            disc(x,y,.933-.064*(x+.26),.019,.015)
        z = .965-.065*(x+.26)
        line([(x,-.066,z-.026),(x,-.066,z-.009),(x,-.052,z),(x,.052,z),(x,.066,z-.009),(x,.066,z-.026)],.008)


def Bluebonnet():
    # Bronze runners, fittings and individually caulked hatch boards on the doghouse.
    brass = "Brass"
    for s in (-1,1):
        y = s*.36
        pad((-6.445,y,2.184),(1.831,.068,.062),WOOD,.025,.009)
        pad((-6.445,y,2.219),(1.797,.039,.012),brass,.015)
        for j in range(9):
            disc(-7.255+j*.202,y,2.225,.006,.003,BLACK)
        panel(-7.396,s*.315,1.834,.066,.684,.059,WOOD,.014)
        for z in (1.612,1.958):
            panel(-7.431,s*.362,z,.133,.047,.011,brass)
            pin((-7.444,s*.316,z-.036),(-7.444,s*.316,z+.036),.011,brass)
        for x in (-6.47,-5.99,-5.51,-5.03):
            pad((x,s*.724,2.157),(.095,.066,.036),brass,.015,.005)
        # Brass sill returns and a grab rail below the companion slide.
        line([(-7.399,s*.46,1.69),(-7.456,s*.46,1.735),(-7.456,s*.46,1.985),(-7.37,s*.46,2.037)],.014,brass)
    pad((-7.464,0,1.524),(.251,.706,.056),WOOD,.021,.008)
    for x in (-7.56,-7.49,-7.42):
        pad((x,0,1.554),(.012,.644,.006),brass,.005)
    for j in range(-3,4):
        pad((-6.195,j*.088,2.245),(.786,.085,.016),WOOD,.007,.003)
    line([(-6.476,-.14,2.25),(-6.476,-.14,2.285),(-6.476,-.118,2.303),
          (-6.476,.118,2.303),(-6.476,.14,2.285),(-6.476,.14,2.25)],.013,brass)
    # Skylight ridge hinges and the bronze lower edges of both glazed lids.
    for s in (-1,1):
        pin((-2.693,s*.604,1.791),(-.707,s*.604,1.791),.016,brass)
        for x in (-2.5,-1.71,-.9):
            pad((x,s*.072,1.986),(.129,.127,.017),brass,.009,.004,(-s*.32,0,0))
            pin((x-.085,s*.02,2.007),(x+.085,s*.02,2.007),.016,brass)
            pad((x,s*.606,1.757),(.086,.037,.117),brass,.011,.006)
            pin((x-.06,s*.625,1.762),(x+.06,s*.625,1.762),.011,brass)


def Commonwealth():
    # The spare spars and cradles are fixed in the waist. Fit chafe pads and frapping
    # turns around those supports without touching the running rig.
    for s in (-1,1):
        for yc,r,z,start in ((.85,.151,4.08,-.95),(2.245,.102,4.026,-.25),(3.32,.077,4.03,.85)):
            y = s*yc
            for x in (start,start+.32,2.74,8.03):
                pin((x-.095,y,z),(x+.095,y,z),r+.009,WOOD)
                for j in range(5):
                    u = x+.037*(j-2)
                    line([(u,y+(r+.018)*sin(i*tau/20),z+(r+.018)*cos(i*tau/20)) for i in range(20)],.017,"Rope",6,True)
        for x,y,z in ((3.83,.85,4.24),(7.78,.85,4.24),(3.94,2.25,4.16),(6.92,2.25,4.16),(3.94,3.32,4.15),(6.92,3.32,4.15)):
            pad((x,s*y,z),(.269,.354,.129),WOOD,.025,.012)
            for end in (-1,1):
                pin((x-.143,s*y+end*.115,z),(x+.143,s*y+end*.115,z),.031,"Brass")
    # Double the existing gripes with a light serving and seized eyes. Heights sampled
    # from the installed BoatGripes mesh. The gig is nested on the starboard cutter.
    for x,top,edge,base in ((3.829,6.29,1.59,4.29),(7.782,5.953,1.535,4.34)):
        for s in (-1,1):
            h = top-(.251 if x<5 else 0)
            path = [(x,0,top),(x,s*edge,h),(x,s*(edge+.014),h-.08),(x,s*1.42,5.04),(x,s*.97,base)]
            for u in (-.038,.038):
                line([(xx+u,y,z) for xx,y,z in path],.016,"Rope",8)
            for t in (.28,.68,.91):
                y,z = s*t*edge, top+(h-top)*t
                for k in range(4):
                    line([(x+.068*cos(i*tau/16),y+.019*k,z+.034*sin(i*tau/16)) for i in range(16)],.009,WOOD,6,True)


def Moth():
    sys.path.insert(0,str(TOOLS/"shipkit/moth"))
    import hull_moth as hull
    import wings_moth as wing
    hull.report()
    for s in (-1,1):
        frame = wing.frame(s)
        rail = frame["Rail"]
        line(rail,.016,"Carbon")
        for a,b in ((rail[0],rail[1]),(rail[-1],rail[-2])):
            start, end = Vector(a),Vector(b)
            axis = (end-start).normalized()
            pin(start,start+.108*axis,.024,"Aluminium")
            for j in range(3):
                point = start+(.024+.033*j)*axis
                pin(point,point+.014*axis,.026,"CarbonMatte")
            disc(a[0],a[1],a[2]+.022,.009,.006)
        for key in ("StrutFront","StrutRear"):
            a,b = map(Vector,frame[key])
            axis = (b-a).normalized()
            for p,q in ((a,axis),(b,-axis)):
                pin(p,p+.065*q,.018,"Aluminium")
                pin(p+.018*q,p+.036*q,.019,"Carbon")
        # Bound edges and non-slip ribbons on the same sagged surface as the mesh.
        rows,_ = wing.deck(s,64,36)
        for j in (0,35):
            line([(row[j][0],row[j][1],row[j][2]+.003) for row in rows],.008,"SailCover")
            line([(row[j][0],row[j][1],row[j][2]+.011) for row in rows],.0014,"Rope",6)
            for row in rows[2:-2:3]:
                x,y,z = row[j]
                disc(x,y,z+.009,.008,.003,"Aluminium")
                disc(x,y,z+.012,.004,.001,BLACK)
        for j in (9,26):
            line([(row[j][0],row[j][1],row[j][2]+.002) for row in rows[4:-8]],.005,"CarbonMatte")
        for row in rows[9:-10:11]:
            line([(x,y,z+.003) for x,y,z in row],.006,"CarbonMatte")
        for j in range(5):
            x = -1.234+j*.265
            y = wing.tip_y()
            a,b = [(u,s*y,wing.z_at(u,y)) for u in (x,x+.23)]
            pin(a,b,.019,"Rubber")
            pin(a,Vector(a).lerp(Vector(b),.065),.02,"SailCover")
builders = {f.__name__: f for f in (Catalina22,Corsair880,Maxi,Hobie16,J22,Bluebonnet,Commonwealth,Moth,)}

def export(name, folder):
    G.clear_scene()
    parts.clear()
    builders[name]()
    ob = G.join("SM_"+name+"_Fittings",parts)
    me = ob.data
    uv = me.uv_layers.new(name="UVMap")
    for face in me.polygons:
        axis = max(range(3),key=lambda i: abs(face.normal[i]))
        for i in face.loop_indices:
            x,y,z = me.vertices[me.loops[i].vertex_index].co
            uv.data[i].uv = ((y,z),(x,z),(x,y))[axis]
    slots = pack_slots(me)
    assert all(slot.startswith('Pack') for slot in slots), slots
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=str(folder/(ob.name+".fbx")), use_selection=True, axis_forward="X",
                             axis_up="Z", apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", use_mesh_modifiers=True, add_leaf_bones=False, bake_space_transform=True)
    print("Fittings", name, len(me.loop_triangles), slots)


args = sys.argv[sys.argv.index("--")+1:]
folder = Path(args[0]).resolve()
folder.mkdir(exist_ok=True, parents=True)
for name in args[1:] or builders:
    export(name, folder)
