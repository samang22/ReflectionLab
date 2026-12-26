"""Run from the project root with Blender bpy 4.3 in an isolated process."""
import runpy
from math import sin,cos,pi,ceil
from pathlib import Path

kit=runpy.run_path('Scripts/Editor/ConnectLabServices.py')
base=runpy.run_path(str(Path(__file__).with_name('BuildServiceOffset.py')),run_name='service_library')
box,pipe,rings,save=[base[k] for k in ('box','pipe','rings','save')]
dark,black,metal,amber,shell,trim,edge=[base[k] for k in ('dark','black','metal','amber','shell','trim','edge')]
lines=[(315,-180,48),(184,-200,55),(-320,-125,26),(-265,-125,17),(-220,-125,17),(-30,-440,30),(50,-440,30)]
lines += [(407-i*13,-140,5) for i in range(6)]

def finish(name):
    for i,c in enumerate(base['C']):
        if not c[3]:base['C'][i]=tuple(v*.27 for v in c)
    save(name)

def tube(path,z,r,color):
    count=10 if r<10 else 20
    rings([[(x-sin(a)*r*cos(i*2*pi/count),y+cos(a)*r*cos(i*2*pi/count),z+r*sin(i*2*pi/count))
            for i in range(count)] for x,y,a in path],color)

def link(width,delta):
    half=width/2
    # Shift adjacent paths in X in steep bends so the pipes retain clearance.
    def dy(x,bias=0):
        t=max(0,min(1,(x-bias)/(width-300)+.5))
        return delta*(.5-t*t*(3-2*t))
    segs=max(16,ceil(width/42))
    for y,z,r in lines:
        bias=y*min(.24,delta/2400)
        path=[(-half-8,y+delta/2,0)]
        for i in range(segs+1):
            x=(width-300)*(i/segs-.5)+bias
            path.append((x,y+dy(x,bias),0))
        path.append((half+8,y-delta/2,0))
        tube(path,z,r,dark if r>10 else metal)
        if r>10:
            for s in (-1,1):
                x=s*half
                tube([(x-39,y-s*delta/2,0),(x+39,y-s*delta/2,0)],z,r+6,trim)
    for s in (-1,1):
        box(s*(half-10),375-s*delta/2,-140,55,87,18,trim,2)
        for y in (-34,34):pipe(s*(half-10),375+y-s*delta/2,-130,3,4,metal,n=8)
    # Recessed open truss and channel. No surface is above the deck.
    n=ceil(width/165)
    for i in range(n):
        x=width*((i+.5)/n-.5)
        y=dy(x)
        box(x,y,-650,width/n-.5,1040+delta/n,38,black)
        box(x,y,-335,27,988,52,dark,2)
        box(x,y,-307,36,962,7,metal,1)
        for sign in (-1,1):
            box(x,y+sign*471,-308,26,24,556,metal,2)
            box(x,y+sign*124,-257,33,77,32,dark,2)
            box(x,y+sign*124,-239,14,32,6,amber,1)
    for y,z,r in [(485,-54,21),(-485,-54,21),(124,-294,9),(-124,-294,9)]:
        tube([(-half+width*i/segs,y+dy(-half+width*i/segs),0) for i in range(segs+1)],z,r,trim)
    finish(kit['fitting'](width,delta))

def elbow():
    # Local quadrant -X,-Y, radius measured from the physical wall corner.
    for y,z,r in lines+[(485,-54,21),(-485,-54,21),(124,-294,9),(-124,-294,9)]:
        R=550-y
        path=[(-R,8,-pi/2)]+[(-R*cos(i*pi/40),-R*sin(i*pi/40),i*pi/40-pi/2) for i in range(21)]+[(8,-R,0)]
        tube(path,z,r,metal if r<10 else dark)
        for x,b,a in ((-R,0,-pi/2),(0,-R,0)):
            tube([(x+t*cos(a),b+t*sin(a),a) for t in (-40,40)],z,r+4,trim)
    for j in range(6):
        a=(j+.5)*pi/12
        box(-550*cos(a),-550*sin(a),-322,968,30,44,metal,3,a)
        box(-960*cos(a),-960*sin(a),-307,42,36,524,dark,3,a)
        box(-420*cos(a),-420*sin(a),-234,32,14,9,amber,1,a)
    box(-520,-520,-652,1030,1030,40,black)
    finish('ServiceElbow')

def pier():
    # Slip over existing solid walls instead of creating a second coplanar wall.
    box(0,20,243,72,108,10,trim,2)
    box(0,20,250,68,104,13,shell,4)
    box(0,21,256,34,77,4,trim,1)
    box(0,21,258,26,70,3,dark,1)
    box(0,31,260,7,34,2,(.89,.94,1,.65),.5)
    for i in range(4):box(0,-7+5*i,260,16,2,2,edge,.4)
    for x in (-26,26):
        for y in (-21,61):pipe(x,y,256.5,1.7,1,metal,n=8)
    box(0,-28,120,64,12,239,shell,3)
    box(0,-35,95,37,4,174,trim,1)
    box(0,-31,-34,68,28,86,dark,3)
    save('ServicePier')

specs={kit['profile'](a,y,b,z) for name in kit['ROOMS']+kit['BRIDGES']
       for _,_,a,y,b,z in kit['joins'](name)}
import sys
if '--frame-only' not in sys.argv:
    for w,d in sorted(specs-{(640,150)}):link(w,d)
    elbow()
    pier()
# Recessed maintenance rack below corridor cutouts and boss wing recesses.
# 500 cm square, resizable in XY; keep well below the swept tubes.
box(0,0,-399,500,500,27,black)
for x in (-218,-115,115,218):
    box(x,0,-260,21,500,108,trim,2)
    box(x,0,-204,26,500,6,metal,1)
for x,r in [(-66,22),(0,30),(66,22),(-166,12),(166,12)]:
    pipe(x,0,-275,r,500,dark,True,16)
    for y in (-144,144):
        pipe(x,y,-275,r+4,13,metal,True,16)
for y in (-212,-67,67,212):
    box(0,y,-180,500,19,35,dark,2)
    box(0,y,-161,500,23,5,trim,1)
    for x in (-217,217):
        box(x,y,-157,22,20,6,metal,1)
        box(x,y,-153,8,9,3,amber,1)
for x in (-184,184):
    for i in range(25):
        box(x,i*20-240,-140,84,5,6,metal)
finish('ServiceUnderframe')
