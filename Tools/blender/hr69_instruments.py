"""Draw the unbranded instrument faces in T_VeyrholmHelm.png. Run with Python + Pillow.

The chart is fictional. No tiles, photographs or third-party plotter UI.
Positions here are atlas pixels, shared with hr69_helm.py and hr69_helm.hlsl.
"""
from math import cos, sin, radians
from pathlib import Path
from random import Random
from PIL import Image, ImageDraw, ImageFont

FONTS = Path(__file__).resolve().parents[2] / 'Content/UI/Fonts'
NIGHT, WHITE, AMBER, CYAN = '#0d1927', '#eef6fb', '#ffc06a', '#81e4ff'
S = 2
atlas = Image.new('RGB', (2048*S, 1024*S), NIGHT)
draw = ImageDraw.Draw(atlas)


def text(x, y, message, size, ink=WHITE, bold=False):
    font = 'SairaCondensed-Bold' if bold else 'SairaSemiCondensed-SemiBold'
    face = ImageFont.truetype(str(FONTS / (font + '.ttf')), size*S)
    draw.text((x*S, y*S), message, font=face, anchor='mm', fill=ink)


def path(points, ink, thickness=1, fill=False):
    pts = [(round(x*S), round(y*S)) for x,y in points]
    if fill:
        draw.polygon(pts, ink)
    else:
        draw.line(pts, ink, thickness*S, joint='curve')


def bar(x,y,w,h,ink):
    draw.rectangle((x*S,y*S,(x+w)*S,(y+h)*S), ink)


def circle(x,y,r,ink,w=2,fill=None):
    draw.ellipse(((x-r)*S,(y-r)*S,(x+r)*S,(y+r)*S),fill,ink,w*S)


def chart():
    rng = Random(137)
    # A narrow channel with three depth contours, a shoal, buoyage and a route.
    bar(0,0,1024,600,'#c5dbe2')
    land = '#efb95d'
    for sign in (-1,1):
        edge = 512+sign*512
        outline = [(512+sign*(236+67*sin(y*.021+sign)+130*cos(y*.006)+rng.uniform(-16,16)),y)
                   for y in range(0,601,8)]
        for offset, colour in ((-94,'#72b3db'),(-54,'#4f9aca'),(-23,'#62c7bd'),(-6,'#897953'),(0,land)):
            path([(edge,0)]+[(x+sign*offset,y) for x,y in outline]+[(edge,600)],colour,fill=True)
        path([(x+sign*47,y) for x,y in outline[::8]], '#f3a65c', 6)
    for x,y,r in ((312,96,36),(153,267,52),(772,248,32),(826,94,28),(734,386,25),(357,166,15)):
        ring=[(cos(i*.157),sin(i*.157)*rng.uniform(.51,1)) for i in range(41)]
        for d,c in ((1.65,'#72b3db'),(1.2,'#62c7bd'),(1,'#827359'),(.91,land)):
            path([(x+r*d*u,y+r*d*v) for u,v in ring],c,fill=True)
    for x in range(23,1024,90):
        for y in range(72,600,74):
            if atlas.getpixel((x*S,y*S))==(197,219,226):
                text(x,y,str(rng.randrange(12,49)),18,'#345876')
    for i in range(1,8):
        bar(i*128,0,1,600,'#82a5bc')
        bar(0,i*128,1024,1,'#82a5bc')
    for x,y in ((390,240),(572,166),(608,110),(357,353),(583,460)):
        circle(x,y,6,'#70235a',2,WHITE)
        path([(x,y-6),(x-5,y-20),(x+5,y-20),(x,y-6)], '#d82b49' if x<460 else '#08786a',fill=True)
    text(129,106,'NORTH  SOUND',22,'#724e3a')
    text(895,315,'HOLT',24,'#724e3a')
    route=[(511,600),(512,359),(469,209),(560,74),(535,0)]
    path(route,'#962074',6)
    for x,y in route[2:-1]:
        circle(x,y,10,'#ad2983',4,WHITE)
    for r in (80,155):
        circle(512,359,r,'#42718a')
    path([(512,321),(531,385),(512,377),(493,385),(512,321)],NIGHT,fill=True)
    path([(512,334),(524,378),(512,370),(500,378)],'#ff5346',fill=True)
    bar(0,0,1024,45,NIGHT)
    for x,word in ((63,'CHART'),(198,'ROUTE'),(329,'WIND'),(829,'0.5 NM'),(944,'N  UP')):
        text(x,22,word,25,CYAN if x==63 else WHITE)
    for x,label,colour in ((0,'HDG   °',CYAN),(746,'SOG   kn',AMBER)):
        bar(x,413,278,187,NIGHT)
        bar(x,413,278,5,colour)
        text(x+139,447,label,43,colour,True)
    bar(421,539,182,42,NIGHT)
    text(512,560,'WPT   02',30)


def wind():
    x,y=1204,201
    circle(x,y,165,'#364f69',4)
    for deg in range(-180,180,5):
        a=radians(deg)
        def point(r):
            return x+r*sin(a),y-r*cos(a)
        colour=('#fb514c' if deg<0 else '#53e1ad') if 10<abs(deg)<77 else WHITE
        path([point(162),point(144 if deg%30==0 else 155)],colour,5 if deg%30==0 else 2)
        if deg%30==0:
            text(*point(124),str(abs(deg)),24,colour)
    path([(x,y-72),(x+17,y-26),(x+14,y+58),(x-14,y+58),(x-17,y-26),(x,y-72)],WHITE,3)
    text(1451,85,'AWS  kn',30,CYAN)
    text(1451,222,'AWA  °',30,AMBER)


def instruments():
    for i,(label,unit,tint) in enumerate([('SOG','kn',WHITE),('AWS','kn',AMBER),('HDG','°',CYAN),
                                         ('AWA','°',AMBER),('WIND','APP',WHITE)]):
        x=103+204*i
        bar(x-94,625,188,372,'#08121e')
        text(x,671,label,46,tint,True)
        text(x,833,unit,34,tint)
        for j in range(31):
            path([(x-75+j*5,880),(x-75+j*5,898 if j%5==0 else 890)],tint,2)
        text(x,955,['GPS','WIND','TRUE','WIND','ANGLE'][i],22)
    circle(919,754,54,WHITE)
    for i in range(-90,91,10):
        a=radians(i)
        path([(919+r*sin(a),754-r*cos(a)) for r in (44,55)],'#fa5040' if a<0 else '#42c994',5)
    # A parked engine display and neutral transmission telltale.
    text(1792,52,'PROPULSION',42,CYAN)
    for i in range(61):
        a=radians(i*4-120)
        path([(1792+r*sin(a),269-r*cos(a)) for r in (159 if i%5==0 else 166,180)],
             '#fa5040' if i>47 else WHITE,6 if i%5==0 else 3)
    path([(1792,269),(1660,345)],AMBER,7)
    text(1792,218,'0',87,WHITE,True)
    text(1792,281,'RPM',22)
    bar(1876,310,122,57,'#12594c')
    text(1937,338,'N',45)
    for i,word in enumerate(['MAIN','JIB','REEF','VANG','OUT','IN','UP','DN','PORT','STBD','BOW','AFT',
                             'TRIM','EASE','SET','MOB','AUTO','STBY','STOP','START','+','−','PWR','AUX']):
        x,y=1088+(i%8)*128,464+(i//8)*128
        circle(x,y,61,'#ffdfd7',5,'#ab2935')
        text(x,y,word,44 if len(word)<=3 else 37, WHITE, True)
    for i,label in enumerate(('SAIL  TRIM', 'FURLING', 'STEERING', 'THRUSTERS')):
        text(1152+i*256,812,label,29)
    # Tabular glyph strip used by all digital readouts, including the Gallery.
    for i,char in enumerate('0123456789.'):
        text(1074+88*i,921,char,156 if char!='.' else 133,WHITE,True)


if __name__ == '__main__':
    chart()
    wind()
    instruments()
    atlas.resize((2048,1024),Image.Resampling.LANCZOS).save(Path(__file__).with_name('T_VeyrholmHelm.png'))
