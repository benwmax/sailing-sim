"""Assemble the cruising cat from the game's own hull, interior and deck kit.
blender -b <stage>/lagoon42.blend -P build_leopard45.py -- <models> <walk>
Blender Y is port. The game uses starboard. Lengths are metres except socket files.
"""
import json
import sys
from math import pi, sin, cos, tau, atan2, hypot
from pathlib import Path

import bpy
from mathutils import Vector
import numpy as np

here = Path(__file__).resolve().parent
tools = here.parents[1]
sys.path[:0] = list(map(str,[here,tools/'boatkit',tools/'blender',here.parent/'lagoon42']))
import geometry as g
import bk_geom as G
from boat_packs import pack_slots

# Check the shared offsets before writing any replacement assets.
g.generate(check=True)
src = Path(bpy.data.filepath).parent
out, walk = map(Path,sys.argv[sys.argv.index('--')+1:])
out.mkdir(exist_ok=True,parents=True)
meta = json.loads((src/'Lagoon42_sockets.json').read_text())
# Keep the existing serialized package stem. No runtime dependency on a second boat.
fixed = """Hull Bridgedeck Deck Coamings Hatches Crossbeam Bowsprit Trampolines
Cockpit Keels Saildrives Prop_P Prop_S Rails DeckGear DeckLines Anchor Davits SwimLadder_Stowed
SaloonSole Galley HullStairs HullCabins""".split()
moving = ['Mast','Boom','Rudder_P']
under = {'Keels','Saildrives','Prop_P','Prop_S','Rudder_P'}
def transform(part,x,y,z):
    if part=='Mast': return g.spar(x)-.32*abs(y),y*g.SY,g.vertical(z)
    if part=='Boom': return g.boom(x),y,g.vertical(z)
    if part=='Cockpit': y=-y
    return g.station(x),y*g.SY,z*g.KZ if part in under else g.vertical(z)

def remap(part):
    ob=bpy.data.objects['L42_'+part]
    old=ob.matrix_world.copy()
    ob.location=transform(part,*old.translation)
    bpy.context.view_layer.update()
    inv=ob.matrix_world.inverted()
    for v in ob.data.vertices:
        v.co=inv@Vector(transform(part,*(old@v.co)))
    if part=='Cockpit': ob.data.flip_normals()
    ob.data.update()

for ob in list(bpy.data.objects):
    if ob.name[4:] not in fixed+moving: bpy.data.objects.remove(ob,do_unlink=True)
for name in fixed+moving: remap(name)
# Export the hull at the body origin even though the reference waterline moved.
hull=bpy.data.objects['L42_Hull']
for v in hull.data.vertices: v.co+=hull.location
hull.location=(0,0,0)
for group in ('sockets','origins'):
    for key,p in meta[group].items():
        part=meta['owner'][key] if group=='sockets' else key
        part=part.rsplit('_',1)[-1]
        if part=='Rudder' or key.startswith('RudderPivot'): part='Rudder_P'
        if key in ('MastStep','MastBase'): part='Mast'
        meta[group][key]=[round(v*100,5) for v in transform(part,*(c/100 for c in p))]
meta['origins']['SM_Lagoon42_Hull']=[0,0,0]
sockets=meta['sockets']
# Set the lowers aft of the genoa's swept volume on both tacks.
for tag in ('P','S'):
    sockets['ChainplateLower_'+tag][0]=-193.
sockets['LazySheetVia']=[111,0,352]
sockets['MainsheetBlock']=[-498,0,344]
sockets['Traveler_C']=[-498,0,334]
sockets['Traveler_S']=[-498,193,334]
for tag,sgn in [('P',-1),('S',1)]:
    sockets['JibLead_'+tag]=[-114,sgn*184,345]
    sockets['JibWinch_'+tag]=[-194,sgn*163,336]

parts=[]
white='Deck'
black='BlackPlastic'
steel='Stainless'
glass='CabinWindow'
wood='Teak'
cloth='SailCoverTan'

def mat(slot):
    return bpy.data.materials.get(slot) or bpy.data.materials.new(slot)

def slab(x,y,z,l,w,h,slot=white,r=.03,b=.006,rot=(0,0,0)):
    shape=G.rrect(l,w,min(r,l*.47,w*.47),10)
    ob=G.prism(slot,shape,-h/2,h/2,mat(slot))
    if b: G.finish(ob,min(b,h*.43,w*.4,l*.4),weighted=False)
    ob.location=(x,y,z)
    ob.rotation_euler=rot
    parts.append(ob)
    return ob

def tube(points,r=.015,slot=steel,loop=False,n=12):
    parts.append(G.tube(slot,points,r,mat(slot),n,closed=loop))

def rod(a,b,r=.016,slot=steel,n=18):
    parts.append(G.cyl(slot,a,b,r,mat(slot),n))

def face(x,y,z,w,h,slot,d=.036,r=.03):
    return slab(x,y,z,h,w,d,slot,r,.005,(0,-pi/2,0))

def join(name):
    ob=G.join('L42_'+name,parts)
    parts.clear()
    me=ob.data
    uv=me.uv_layers.new(name='UVMap')
    for poly in me.polygons:
        axis=max(range(3),key=lambda i:abs(poly.normal[i]))
        for i in poly.loop_indices:
            x,y,z=me.vertices[me.loops[i].vertex_index].co
            uv.data[i].uv=((y,z),(x,z),(x,y))[axis]
    fixed.append(name)

# A continuous hardtop with a cut-out for the raised starboard helm, and a
# projecting forward visor supported on two raked stainless posts.
for z,h,slot,margin in [(3.135,.065,white,.06),(3.186,.043,black,.012),(3.247,.087,white,0)]:
    roof=slab(-.89,0,z,8.72-margin,5.94-margin,h,slot,.46,.014)
    cut=G.prism('helm relief',G.rrect(2.12,2.15,.21),2.9,3.5,mat(slot))
    cut.location=(-2.70,-2.99,0)
    bpy.context.view_layer.update()
    G.boolean(roof,cut)
for s in (-1,1):
    rod((3.19,s*1.78,1.59),(3.06,s*1.92,3.14),.038)
    rod((-5.04,s*1.58,2.88),(-5.04,s*1.58,3.14),.05)
    # Saloon sides, chamfered corners and short return windows. Narrow
    # mullions give the panes real depth from the inside as well as outside.
    chain=[(-1.68,2.67),(-.66,2.66),(.52,2.57),(1.48,2.43),(1.94,1.99),(1.94,1.14),(1.94,.45)]
    for idx,((x,y),(xx,yy)) in enumerate(zip(chain,chain[1:])):
        l=hypot(xx-x,yy-y)
        ang=atan2(s*(yy-y),xx-x)
        for z,h,slot,d in [(1.4,.73,white,.09),(1.797,.08,black,.106),(2.95,.36,white,.09),(2.757,.08,black,.108)]:
            slab((x+xx)/2,s*(y+yy)/2,z,l+.035,d,h,slot,.018,.007,(0,0,ang))
        slab(x,s*y,2.27,.097,.104,1.03,black,.018)
        # Single outward-facing tint panel. Interior sightlines remain open.
        v=[(x,s*y,1.81),(xx,s*yy,1.81),(xx,s*yy,2.75),(x,s*y,2.75)]
        mesh=bpy.data.meshes.new('glazing')
        mesh.from_pydata(v,[],[(3,2,1,0) if s>0 else (0,1,2,3)])
        mesh.materials.append(mat(glass))
        ob=bpy.data.objects.new('glazing',mesh)
        bpy.context.collection.objects.link(ob)
        parts.append(ob)
    # Aft sliding door leaves remain stowed either side of a clear central aisle.
    face(-1.68,s*2.34,2.08,.68,2.11,white,.095)
    face(-1.69,s*1.37,2.08,1.31,2.06,black,.06)
    face(-1.73,s*1.37,2.12,1.22,1.87,glass,.023)
    rod((-1.79,s*.79,1.88),(-1.79,s*.79,2.33),.016)
    for z in (1.88,2.33): rod((-1.79,s*.79,z),(-1.72,s*.79,z),.014)
    face(1.94,s*.45,2.07,.085,2.10,black,.09)
    for x in (-4.34,-2.18,-.85,.72,2.75):
        rod((x,s*1.12,3.082),(x,s*1.12,3.11),.074,steel,32)
        rod((x,s*1.12,3.079),(x,s*1.12,3.088),.06,'WhitePlastic',32)
    # Covered forward cockpit and split sun pads. Clear central passage.
    slab(2.72,s*1.68,1.78,1.46,.53,.42,white,.115,.04)
    for x in (2.38,3.06):
        slab(x,s*1.68,2.035,.66,.55,.12,cloth,.085,.038)
        slab(x,s*1.93,2.23,.66,.105,.42,cloth,.049,.028,(s*-.14,0,0))
    slab(3.34,s*1.03,1.80,.33,.79,.35,white,.095,.04)
    slab(3.34,s*1.03,2.02,.36,.78,.112,cloth,.06,.034)
    tube([(3.36,s*.72,1.91),(3.36,s*.72,2.2),(3.36,s*.8,2.25),(3.36,s*1.85,2.25)],.019)
    # Low skylight rails and the roof-mounted genoa cars.
    for x in (-1.72,-1.33,-.94,-.55,-.16,.23):
        slab(x,s*1.84,3.313,.4,.057,.045,steel,.009)
    slab(-1.14,s*1.84,3.365,.23,.09,.072,black)
    rod((-1.14,s*1.84,3.39),(-1.14,s*1.84,3.452),.051)
    for x in (-.83,1.46):
        slab(x,s*.92,3.309,1.29,1.23,.047,black,.095)
        slab(x,s*.92,3.337,1.21,1.15,.025,glass,.072)
    tube([(-1.52,s*2.69,3.29),(-1.44,s*2.69,3.41),(2.38,s*2.69,3.41),(2.53,s*2.69,3.29)],.018)
    for x in (-.4,.7,1.8): rod((x,s*2.69,3.29),(x,s*2.69,3.41),.013)
# Threshold, teak steps and handholds between levels.
face(1.94,0,3.036,1.03,.184,white,.1)
for i in range(3):
    z=1.05+(i+1)*.19
    slab(1.38+.255*i,0,(z+1.05)/2,.266,.89,z-1.05,white)
    slab(1.38+.255*i,0,z+.009,.258,.875,.022,wood)
slab(2.69,0,1.62,1.56,2.73,.04,white,.04)
for k in range(-10,11): slab(2.7,k*.118,1.647,1.49,.114,.016,wood,.006,.002)
for s in (-1,1):
    tube([(1.22,s*.438,1.09),(1.22,s*.438,1.93),(1.92,s*.438,2.46),(1.92,s*.438,2.60)],.021)
join('House')

# Port dinette, galley joinery and navigation station, leaving a fore-aft route.
for i in range(3):
    x=-.53+.65*i
    slab(x,-1.54,1.247,.648,.67,.39,wood,.045)
    slab(x,-1.54,1.517,.64,.66,.15,cloth,.07,.032)
    slab(x,-1.84,1.817,.64,.149,.61,cloth,.05,.026,(-.09,0,0))
    face(x-.324,-1.54,1.27,.5,.23,'Wood',.012)
for y in (-1.54,-.92):
    slab(1.40,y,1.24,.57,.63,.38,wood)
    slab(1.40,y,1.52,.59,.60,.17,cloth,.062,.03)
    slab(1.67,y,1.77,.109,.60,.54,cloth,.04,.025)
slab(.14,-.992,1.82,1.53,.77,.065,wood,.11,.015)
slab(.14,-.992,1.79,1.48,.73,.038,steel,.11)
for x in (-.31,.59):
    rod((x,-.992,1.05),(x,-.992,1.79),.055,steel)
    rod((x,-.992,1.05),(x,-.992,1.08),.123,black)
    for y in (-1.2,-.79):
        rod((x,y,1.85),(x,y,1.86),.062,steel,30)
        rod((x,y,1.86),(x,y,1.862),.055,black,30)
for x in (.3,.64,.98):
    slab(x,1.208,1.48,.329,.027,.52,'Wood',.011)
    rod((x-.092,1.18,1.65),(x+.092,1.18,1.65),.01)
slab(1.5,1.22,1.43,.54,1.39,.76,'Wood')
slab(1.5,1.22,1.84,.57,1.43,.061,white,.055)
face(1.47,1.26,2.03,.60,.36,black,.082)
face(1.421,1.26,2.03,.51,.293,glass,.016)
for i in range(7): face(1.414,.923+.11*i,1.91,.032,.022,steel,.012)
# Fore and aft grab rails, cabinet lights, step nosings and the helm pod.
for s in (-1,1):
    tube([(-1.39,s*.61,3.11),(-1.32,s*.61,2.987),(1.15,s*.61,2.987),(1.23,s*.61,3.11)],.018)
    for x in (-.86,-.23,.4):
        slab(x,s*1.72,2.81,.596,.034,.035,'WhitePlastic',.011)
# At the helm the old moulding is mirrored, and extended with a wider bench,
# engine levers, eyebrow, compass, displays and a separate sunshade.
slab(-2.70,-2.34,2.36,.58,1.10,.125,cloth,.082,.04)
slab(-2.96,-2.34,2.59,.12,1.10,.47,cloth,.05,.028,(0,-.09,0))
for y in (-1.91,-2.78):
    rod((-2.77,y,2.41),(-2.77,y,2.75))
    rod((-2.77,y,2.75),(-2.45,y,2.75))
face(-1.885,-2.31,2.858,1.04,.411,white,.19,.064)
face(-1.99,-2.31,2.861,.94,.341,black,.04,.03)
face(-2.016,-2.442,2.861,.564,.276,glass,.021,.021)
for y in (-1.963,-2.121):
    rod((-2.037,y,2.865),(-1.993,y,2.865),.071,steel,36)
    rod((-2.04,y,2.865),(-2.037,y,2.865),.061,black,36)
    rod((-2.042,y,2.865),(-2.042,y+.021,2.91),.0035,'WhitePlastic')
for y in (-2.849,-2.924):
    rod((-2.04,y,2.43),(-1.966,y,2.72),.014)
    rod((-2.009,y,2.72),(-1.929,y,2.72),.035,black)
for x in (-3.43,-1.61):
    for y in (-2.94,-1.84): rod((x,y,3.26),(x+.14,y,4.095),.023)
slab(-2.42,-2.39,4.099,2.34,1.47,.086,white,.21,.023)
slab(-2.42,-2.39,4.148,2.17,1.35,.019,glass,.18)
for i in range(8): slab(-3.36+i*.27,-2.39,4.161,.008,1.21,.004,steel,.002,.001)
# Dual winches, control banks, traveller and mast shoe.
for s in (-1,1):
    for i in range(5):
        y=s*(1.19+.073*i)
        slab(-1.413,y,3.347,.318,.063,.097,black,.02)
        slab(-1.414,y,3.404,.29,.032,.022,steel,.014)
        tube([(.44,s*.16,3.35),(.29,y,3.345),(-1.69,y,3.345)],.008,'Rope')
    rod((-1.94,s*1.63,3.285),(-1.94,s*1.63,3.32),.124,steel)
    rod((-1.94,s*1.63,3.32),(-1.94,s*1.63,3.456),.09,black)
    rod((-1.94,s*1.63,3.456),(-1.94,s*1.63,3.486),.108,steel)
    for x in (-4.54,-3.37):
        slab(x,s*.78,3.315,1.107,1.36,.045,black,.045)
        slab(x,s*.78,3.342,1.049,1.31,.018,glass,.023)
        for i in range(9): slab(x-.48+.12*i,s*.78,3.354,.005,1.28,.004,steel,.002,.001)
        for i in range(7): slab(x,s*.78-.59+i*.196,3.355,1.022,.005,.004,steel,.002,.001)
slab(-4.98,0,3.316,.067,3.94,.048,steel)
slab(-4.98,0,3.38,.11,.34,.088,black)
slab(g.MAST,0,3.313,.48,.41,.06,steel,.06)
join('Outfit')
# A continuous, swept hull light band. Project every point onto the local
# topsides so the reveals sit flush even where the bow section narrows.
import hull_lagoon42 as shell
shell.solve_depth()
for s in (-1,1):
    def skin(x,z,offset=.009):
        return (g.station(x),s*((shell.HULL_Y+shell.topsides_y(x,z))*g.SY+offset),z)
    verts,faces=[],[]
    for j in range(145):
        t=j/144
        x=-4.08+8.73*t
        low=.754+.11*t**3
        high=1.193+.08*t**3
        u=min(1,min(t,1-t)*30)
        dz=.15*(1-(1-(1-u)**2)**.5)
        for i in range(5):
            f=i/4
            verts.append(skin(x+.225*f,low+dz+f*(high-low-2*dz)))
            a=len(verts)-1
            if j and i:
                quad=(a-6,a-5,a,a-1)
                faces.append(quad[::-1] if s>0 else quad)
    me=bpy.data.meshes.new('Hull ribbon')
    me.from_pydata(verts,[],faces)
    me.materials.append(mat(glass))
    ob=bpy.data.objects.new('Hull ribbon',me)
    bpy.context.collection.objects.link(ob)
    parts.append(ob)
    for x in (-3.36,-2.11,.85,2.01,3.31):
        tube([skin(x+dx,1.003+.058*((x+4)/8)**3+dz,.021) for dx,dz in G.rrect(.453,.226,.038)],.009,steel,True)
        tube([skin(x+dx,1.003+.058*((x+4)/8)**3+dz,.021) for dx,dz in G.rrect(.407,.19,.034)],.012,black,True)
    # Recessed cabin lighting and reading lamps. Raised bezels and slatted
    # locker fronts stay outside the standing paths.
    cy=s*2.779
    for x in (-3.16,-1.02,.76,3.2):
        rod((x,cy,1.475),(x,cy,1.537),.085,steel)
        rod((x,cy,1.466),(x,cy,1.481),.07,'WhitePlastic')
    # Close each berth against a fitted locker, leaving service space beyond.
    for bx,direction in ((4.23,-1),(-3.92,1)):
        face(bx,cy,.893,1.22,1.37,white,.063,.053)
        face(bx+direction*.044,cy,.78,1.04,1.016,wood,.042,.042)
        for side in (-1,1):
            yc=cy+side*.244
            face(bx+direction*.075,yc,.88,.467,.705,'Wood',.033,.024)
            for k in range(6):
                face(bx+direction*.097,yc,1.02+.027*k,.328,.009,black,.008,.003)
            rod((bx+direction*.107,cy+side*.06,.74),(bx+direction*.107,cy+side*.06,.877),.009)
        for z in (.39,1.294):
            rod((bx+direction*.12,cy-.493,z),(bx+direction*.12,cy+.493,z),.013)
    for bx in (-2.171,1.692):
        for side in (-1,1):
            rod((bx-.026,cy+side*.31,-.29),(bx-.026,cy+side*.31,1.39),.014,steel)
        face(bx-.026,cy+s*.466,.88,.125,.17,'WhitePlastic',.022,.01)
        for dz in (-.036,.036): face(bx-.044,cy+s*.466,.88+dz,.087,.049,black,.021,.006)
    for bx in (-3.18,3.48):
        slab(bx,cy,.246,.43,1.14,.052,'SailCover',.03,.017)
        for edge in (-1,1): slab(bx+edge*.168,cy,.275,.015,1.1,.006,'WhitePlastic',.003,.001)
    for x in (.947,1.378):
        rod((x,s*3.016,.46),(x,s*3.016,.73),.011)
        for z in (.46,.73): rod((x,s*3.016,z),(x,s*3.06,z),.012)
    for x in (2.38,3.06):
        tube([(x+dx,s*1.68+dy,2.077) for dx,dy in G.rrect(.659,.55,.091)],.004,'Rope',True,8)
    for z in (1.226,1.404,1.598):
        face(3.145,s*1.02,z,.54,.032,steel,.017,.008)
    rod((3.1,s*1.7,2.245),(3.1,s*1.7,2.267),.071,steel,32)
    rod((3.1,s*1.7,2.265),(3.1,s*1.7,2.27),.058,black,32)
# Navigation display, rotary switches and meter graduations at the helm.
for i in range(10):
    face(-2.032,-2.67+.052*i,2.77,.031,.014,'WhitePlastic',.006,.002)
for y in (-1.963,-2.121):
    for i in range(15):
        a=-.84*pi+1.68*pi*i/14
        rod((-2.042,y+.048*sin(a),2.865+.048*cos(a)),(-2.044,y+.055*sin(a),2.865+.055*cos(a)),.0021,'WhitePlastic',8)
for y in (-2.682,-2.215):
    rod((-2.048,y,2.941),(-2.017,y,2.941),.021,steel)
    rod((-2.052,y,2.941),(-2.048,y,2.941),.016,black)
for k in range(3):
    tube([(-2.032,-2.605+.022*i,2.83+.026*k+.012*sin(i*.6+k)) for i in range(16)],.0024,'WhitePlastic',False,6)
# Genoa chainplates and fittings for the forward stay.
for s in (-1,1):
    for socket in ('ChainplateUpper','ChainplateLower'):
        x,y,z=[v*.01 for v in sockets[socket+('_S' if s<0 else '_P')]]
        slab(x,-y,z,.237,.086,.023,steel)
        tube([(x-.05,-y,z),(x-.033,-y,z+.04),(x+.033,-y,z+.04),(x+.05,-y,z)],.009)
rod((6.492,0,1.441),(6.492,0,1.842),.034)
for z in (1.59,1.752): rod((6.492,0,z),(6.492,0,z+.027),.114,steel)
rod((6.492,0,1.616),(6.492,0,1.752),.094,black)
join('Trim')

bpy.context.view_layer.update()
bpy.ops.wm.save_as_mainfile(filepath=str(src/'leopard45.blend'))
mapping = {
    "Trampoline":"Rubber", "Spar":"Aluminium", "CastBronze":"Brass", "Cushion":"SailCoverTan",
    "Galvanised":"Aluminium", "NonSkidGrey":"NonSkid", "Floor":"Teak", "Joinery":"Wood",
    "Liner":"Deck", "Counter":"CarbonMatte", "Upholstery":"SailCoverTan", "Linen":"Deck",
    "Screen":"CabinWindow", "Bulb":"WhitePlastic", "SailBag":"SailCover", "Webbing":"BlackPlastic",
}
def export(part, objects):
    name = "SM_Lagoon42_"+part
    origin = meta["origins"][name]
    pivot = Vector((origin[0], -origin[1], origin[2]))/100
    bpy.ops.object.select_all(action="DESELECT")
    for source in objects:
        ob = bpy.data.objects["L42_"+source]
        ob.hide_set(False)
        ob.select_set(True)
        for slot in ob.material_slots:
            old = slot.material.name
            target = mapping.get(old,old)
            # Only the two canoe shells count toward hydrostatic mesh measurements.
            if source != "Hull" and part == "Hull":
                target = {"Topsides":"Deck","Antifouling":"Keel"}.get(target,target)
            if part == "Mast" and target == "PaintedAluminium":
                target = "Aluminium"
            # Keep the four existing draw groups. Preserve the separate mast
            # extrusion slot used by the rig material code.
            if part == "Hull":
                target = {"WhitePlastic":"Deck","Brass":"Stainless","RedPlastic":"Graphics","VarnishedTeak":"Teak"}.get(target,target)
            elif part=="Rudder":
                target = "Stainless" if target=="Stainless" else "BlackPlastic"
            elif part=="Mast":
                target = {"WhitePlastic":"PaintedAluminium","CabinWindow":"BlackPlastic","Graphics":"BlackPlastic","RedPlastic":"BlackPlastic","Deck":"PaintedAluminium","Carbon":"CarbonMatte","Topsides":"PaintedAluminium"}.get(target,target)
            slot.material = bpy.data.materials.get(target) or bpy.data.materials.new(target)
    active = bpy.context.view_layer.objects.active = bpy.data.objects["L42_"+objects[0]]
    assert (active.location-pivot).length < .001, (name,active.location,pivot)
    if len(objects)>1:
        bpy.ops.object.join()
    active.name = name
    active.location = (0,0,0)
    mesh = active.data
    assert len(mesh.uv_layers)==1
    mesh.set_sharp_from_angle(angle=.65)
    slots = pack_slots(mesh, keep=("Aluminium",) if part=="Mast" else ())
    assert all(s.startswith("Pack") or s=="Aluminium" for s in slots), slots
    budget = {'Hull':4, 'Mast':2, 'Boom':1, 'Rudder':1}
    if len(slots) > budget[part]:
        raise RuntimeError(f'{name} exceeds the material budget with {slots}')
    print(name, len(mesh.loop_triangles),slots)
    bpy.ops.export_scene.fbx(filepath=str(out/(name+".fbx")), use_selection=True, axis_forward="X",
                             axis_up="Z", apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=True)


for part, objects in (("Hull",fixed),("Rudder",["Rudder_P"]),("Mast",["Mast"]),("Boom",["Boom"])):
    export(part,objects)
(out/"Lagoon42_sockets.json").write_text(json.dumps(meta,indent=1))

# Use the same walker's body clearance and thin-wall tests as Bluebonnet.
import walk_lagoon42 as bake
def load_walk(_):
    bpy.ops.wm.open_mainfile(filepath=str(src/'leopard45.blend'))
    for ob in bpy.data.objects:
        ob.hide_render=False
    return bpy

bake.load=load_walk
bake.inside_saloon=lambda x,y: (x>-1.69)&(x<1.94)&(np.abs(y)<2.65)
bake.WAYS=[(name,kind,up,low,g.station(tx),ty*g.SY,g.station(fx),fy*g.SY)
           for name,kind,up,low,tx,ty,fx,fy in bake.WAYS]
bake.WAYS.append(('ForwardDoor',1,'Deck','Saloon',2.48,0,.79,0))
bake.HELM.update(x=-2.94,y=.15)
bake.LAMPS=[(x,s*1.12,3.05) for x in (-4.34,-2.18,-.85,.72,2.75) for s in (-1,1)]
bake.LAMP_BELOW=[(x,s*2.779,1.398) for x in (-3.16,-1.02,.76,3.2) for s in (-1,1)]
# A failed bake must leave the previous walk map usable.
walk.parent.mkdir(parents=True,exist_ok=True)
temporary = walk.with_suffix('.walk.tmp')
if bake.main([str(src),str(temporary),'--summary',str(src/'walk.json')], stair_half_width=.23):
    raise RuntimeError('Could not bake cockpit and hull routes')
temporary.replace(walk)
