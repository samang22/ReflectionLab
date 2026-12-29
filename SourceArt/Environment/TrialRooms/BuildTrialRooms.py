"""R01–03 chamber kit. Run from the project root in the project's bpy 4.3 environment.
The UE placement script reads the same centre lines and half widths. All units are cm.
"""
from pathlib import Path
from math import atan2, ceil, cos, hypot, pi, sin
import random
import runpy

# Key, deck actor, local (X,Y), half-depth along the walkable Y axis at each X.
LAYOUT = {
    1: [
        ('Ignition', 'WarmupFloor', -9789.823, 0,
         [(-1125,520),(-425,1180),(440,1180),(1125,700)]),
        ('Compression', 'PressureFloor', -7314.823, 0,
         [(-1350,700),(-835,1330),(-510,1330),(0,910),(510,1330),(835,1330),(1350,735)]),
        ('Fracture', 'ApproachFloor', -4232.4115, 0,
         [(-1732.4115,735),(-1190,1280),(-630,1280),(77.5885,610),
          (675,1584),(1200,1584),(1732.4115,660)])],
    2: [
        ('Facet', 'ApproachFloor', -7886.721, -770,
         [(-1855.279,435),(-795.279,1495),(795.279,1495),(1855.279,435)]),
        ('Prism', 'CrossfireRoomFloor', -3615.721, -770,
         [(-1455.721,485),(-445.721,1495),(445.721,1495),(1455.721,485)])],
    3: [
        ('Duel', 'ApproachFloor', -5560, 0,
         [(-1300,370),(-1210,625),(-1010,841),(-740,962),(-460,1000),
          (460,1000),(740,962),(1010,841),(1210,625),(1300,370)]),
        ('Relay', 'RallyPressureFloor', -2960, 0,
         [(-1300,370),(-980,810),(-620,1000),(-350,1000),(0,830),
          (350,1000),(620,1000),(980,810),(1300,370)])]
}
TEXT = {'Ignition':'IGNITION','Compression':'PRESSURE','Fracture':'BREACH',
        'Facet':'REFLECTION','Prism':'CROSSFIRE','Duel':'OVERLOAD','Relay':'RELAY'}
INK = (.066,.081,.102,0)
ACCENT = {1:(.31,.155,.046,0),2:(.032,.195,.23,0),3:(.163,.085,.242,0)}
LIGHT = {1:(1,.26,.025,.7),2:(.018,.74,.97,.66),3:(.59,.17,.98,.72)}

def half(profile, x):
    for (a,b),(c,d) in zip(profile,profile[1:]):
        if a <= x <= c:
            return b+(x-a)*(d-b)/(c-a)
    return 0.

def stripe(x,y,x1,y1,width,color,z=.52):
    dx,dy=x1-x,y1-y
    box((x+x1)*.5,(y+y1)*.5,z,hypot(dx,dy),width,.13,color,0,atan2(dy,dx))

def ring(x,y,r,ink,ry=None,segments=72):
    # Broken sectors distinguish the permanent calibration marks from damaging rings.
    for i in range(segments):
        if i%12 in (0,1): continue
        a,b=i*2*pi/segments,(i+1)*2*pi/segments
        v=ry or r
        points=[(x+(r+dr)*cos(t),y+(v+dr)*sin(t),.46) for t,dr in ((a,0),(a,4),(b,4),(b,0))]
        surface(points,[(0,1,2,3)],INK)
        if i%3==0:
            box(x+(r+16)*cos(a),y+(v+16)*sin(a),.54,21 if i%6==0 else 10,4,.14,ink,0,a)

def markings(n,key,profile):
    ink=ACCENT[n]
    for s in (-1,1):
        # Short, broken registration marks running along each angled face.
        for (x,y),(u,v) in zip(profile,profile[1:]):
            a=atan2((v-y)*s,u-x)
            c,d=cos(a),sin(a)
            length=hypot(u-x,v-y)
            inset=118 if n==2 else 88
            for t,sign in [(92,1),(length-92,-1)]:
                k,l=x+c*t+s*d*inset,y*s+d*t-s*c*inset
                w=sign*min(90,(length-190)/2)
                if w*sign>0:
                    stripe(k,l,k+c*w,l+d*w,5,INK)
                    stripe(k,l,k+s*d*28,l-s*c*28,5,INK)
            if length>450:
                for i in range(-4,5):
                    t=length/2+24*i
                    box(x+c*t+s*d*inset,y*s+d*t-s*c*inset,.55,9,31 if i%2==0 else 16,.15,ink,0,a+.42*s)
    if n==1:
        if key=='Ignition':
            for r in (265,495,735):ring(125,0,r,ink)
        elif key=='Compression':
            for x in (-665,665):
                for s in (-1,1):
                    for i in range(5):
                        box(x,s*(340+91*i),.55,235-i*28,8,.14,ink if i==0 else INK)
            for y in (-167,167):stripe(-965,y,965,y,4,INK)
        else:
            for x in (-680,976):ring(x,0,435,ink)
            for s in (-1,1):
                for i in range(7):
                    box(-68,s*(301+33*i),.62,110,12,.15,ink,0,-s*.39)
                stripe(-1420,s*145,-380,s*145,4,INK)
    if n==2:
        # A tick strip parallel to the glass; no simulated shot trajectories.
        for x in (-1,1):
            for s in (-1,1):
                a,b=profile[0:2] if x<0 else profile[-2:]
                angle=atan2((b[1]-a[1])*s,b[0]-a[0])
                for i in range(-12,13):
                    d=i*41
                    box((a[0]+b[0])/2-x*114+d*cos(angle),s*((a[1]+b[1])/2-114)+d*sin(angle),
                        .6,5,37 if i%4==0 else 14,.14,ink,0,angle)
                for i in (0,1):
                    k=x*(480+i*52)
                    stripe(k,0,k-x*120,s*120,7,ink if i==0 else INK,.66)
    if n==3:
        if key=='Duel':
            ring(0,0,995,ink,695,96)
            for x in (-550,550):ring(x,0,207,ink,segments=48)
        else:
            for x,y in [(-645,-184),(0,0),(645,184)]:ring(x,y,298,ink)
        for x in range(-10,11):
            for s in (-1,1):
                box(77*x,s*530,.64,5,53 if x%5==0 else 17,.16,ink if x%5==0 else INK)

def deck(n,key,profile):
    rng=random.Random(key)
    hulls=[]
    w,h=profile[-1][0],max(y for x,y in profile)
    for (a,b),(c,d) in zip(profile,profile[1:]):
        slab=[(a,-b),(c,-d),(c,d),(a,b)]
        rings([[(x,y,z) for x,y in slab] for z in (-24,-4)],dark)
        hulls.append([(x,y,z) for z in (-24,0) for x,y in slab])
        for i in range(-ceil(w/300),ceil(w/300)):
            for j in range(-ceil(h/300),ceil(h/300)):
                tile=slab
                for axis,offset in enumerate([300*i,300*j]):
                    tile=clip(clip(tile,axis,offset+1,1),axis,offset+299,-1)
                if len(tile)<3: continue
                tone=rng.uniform(.167,.181)
                rings([[(x,y,z) for x,y in tile] for z in (-4,0)],(tone,tone*1.08,tone*1.15,0))
                for dx in (8,292):
                    for dy in (8,292):
                        x,y=i*300+dx,j*300+dy
                        if a<=x<c and abs(y)+6<half(profile,x):
                            pipe(x,y,.15,3,.31,dark,n=8)
    markings(n,key,profile)
    cx,cy={'Fracture':(-678,0),'Duel':(0,0),'Relay':(0,0)}.get(key,(0,0))
    # Layout IDs follow the room packages. Stencils follow DA_LinearRun.
    number = {1:'01', 2:'04', 3:'02'}[n]
    labels=[(number,cx,cy+24,178,96),(' '.join(TEXT[key]),cx,cy-62,180,15)]
    finish_deck('SM_LabDeck'+key,w*2,h*2,hulls,INK,labels)

def plant(n,key,profile):
    # A recessed machine bed joins the old rectangular pipe rack to the new deck.
    w,h=profile[-1][0],max(y for x,y in profile)
    glow=LIGHT[n]
    for s in (-1,1):
        box(0,s*(h-592),-195,2*w-2,1270,20,black)
        box(0,s*h,-47,2*w-1,54,85,dark,4)
        for k in range(1,ceil(2*w/136)):
            x=-w+k*136
            height=h-half(profile,x)
            if height>5:
                box(x,s*(h-height/2-45),-123,22,height+134,88,dark,3)
        for x in [-w+33,w-33]:
            height=h-half(profile,x)
            box(x,s*(h-height/2),-18,54,height+40,125,dark,4)
            box(x,s*(h-height/2),48,22,height,8,metal,2)
        for (x,y),(u,v) in zip(profile,profile[1:]):
            a=atan2(s*(v-y),u-x)
            l=hypot(u-x,v-y)
            def local(t,r,z,length,depth,height,col,bevel=0):
                box((x+u)/2+t*cos(a)-s*r*sin(a),s*(y+v)/2+t*sin(a)+s*r*cos(a),
                    z,length,depth,height,col,bevel,a)
            local(0,16,-53,l+18,97,125,dark,4)
            if l<330:continue
            local(0,45,43,l-23,64,95,metal,3)
            for t in (-1,1):
                local(t*(l/2-60),45,140,60,69,160,dark,4)
                local(t*(l/2-60),45,222,44,45,9,metal,2)
            if n==2 and abs(a)>.2:
                # Optical collimator rail along the diagonal reflecting surface.
                for k in range(-4,5):
                    local(k*138,38,122,124,84,207,dark,5)
                    local(k*138,41,229,106,48,8,metal,2)
                    local(k*138,41,235,68,10,5,glow,1)
                continue
            if l<480:continue
            local(0,80,121,301,124,252,dark,6)
            local(0,83,245,290,122,18,metal,4)
            local(0,76,255,242,99,12,black,3)
            if n==1:
                for k in range(-5,6):
                    local(k*20,75,264,11,82,9,metal,2)
                local(0,24,260,174,8,8,glow,1)
            elif n==3:
                for k in range(-3,4):
                    local(k*32,76,268,24,78,19,metal,2)
                    local(k*32,74,279,8,20+12*(3-abs(k)),5,glow,1)
            else:
                for k in range(-1,2):
                    local(k*75,76,267,60,78,12,metal,3)
                    local(k*75,76,274,35,9,4,glow)
    save('Plant'+key)

if __name__=='__main__':
    out=Path(__file__).resolve().parent
    kit=runpy.run_path(str(out.parent/'Service/BuildServiceOffset.py'),run_name='service_library')
    keys=('V','F','C','box','pipe','rings','surface','dark','metal','black','save')
    globals().update({k:kit[k] for k in keys})
    save.__globals__['out']=str(out)
    helpers=runpy.run_path(str(out.parent/'TwinCores/BuildTwinCores.py'),init_globals=dict(kit,out=out,kit=kit),run_name='deck_library')
    clip,finish_deck=helpers['clip'],helpers['finish_deck']
    for n,rooms in LAYOUT.items():
        for key,actor,cx,cy,profile in rooms:
            deck(n,key,profile)
            plant(n,key,profile)
