"""Run from the project root with bpy 4.3. Dimensions are in Unreal cm, +X toward the boss."""
from math import cos, sin, pi
from pathlib import Path
import random
import runpy

# At each Y station, specify the half-width. Keep the horizontal shoulders of the
# cross explicit. The editor reads these same profiles to place the blocking walls.
PAIR = [(-1400, 650), (-900, 1200), (-500, 1200), (-250, 950),
        (250, 950), (500, 1200), (900, 1200), (1400, 650)]
CROSS = [(-1500, 500), (-1300, 700), (-1000, 700), (-700, 1000), (-700, 1300),
         (-500, 1500), (500, 1500), (700, 1300), (700, 1000),
         (1000, 700), (1300, 700), (1500, 500)]

def clip(points, axis, at, sign):
    result = []
    for a, b in zip(points[-1:] + points[:-1], points):
        p, q = (a[axis]-at)*sign, (b[axis]-at)*sign
        if p*q < 0:
            result.append(tuple(x+(y-x)*p/(p-q) for x,y in zip(a,b)))
        if q >= 0:
            result.append(b)
    return result

def build_deck(name, profile, dials):
    rng = random.Random(4)
    hulls = []
    W, H = max(w for y,w in profile)*2, 2*profile[-1][0]
    def face(poly, z, color):
        if len(poly) >= 3:
            surface([(x,y,z) for x,y in poly], [tuple(range(len(poly)))], color)
    # Clip real tiles to the hull rather than leaving a rectangular deck under the cutouts.
    for (y0,w0),(y1,w1) in zip(profile,profile[1:]):
        if y0 == y1:
            continue
        slab = [(-w0,y0),(w0,y0),(w1,y1),(-w1,y1)]
        rings([[(x,y,z) for x,y in slab] for z in (-24,-4)], dark)
        hulls.append([(x,y,z) for z in (-24,0) for x,y in slab])
        for i in range(-5,5):
            for j in range(-5,5):
                x,y = 300*i,300*j
                if y+300 <= y0 or y >= y1:
                    continue
                tile = slab
                for axis,offset in enumerate((x,y)):
                    tile = clip(clip(tile,axis,offset+1,1),axis,offset+299,-1)
                if len(tile)<3:
                    continue
                tone = rng.uniform(.171,.184)
                rings([[(u,v,z) for u,v in tile] for z in (-4,0)],(tone,tone*1.08,tone*1.15,0))
                for dx in [8,292]:
                    for dy in [8,292]:
                        u,v = x+dx,y+dy
                        if y0<=v<y1 and abs(u)+5 < w0+(w1-w0)*(v-y0)/(y1-y0):
                            pipe(u,v,.15,3.3,.32,dark,n=8)
    # Flush, broken calibration tracks. No emissive shading or gameplay collision.
    ink = (.074,.091,.11,0)
    for cy,radius in dials:
        for j in range(96):
            a=j*pi/48
            b=a+pi/48
            if j%12 not in (0,11):
                face([(r*cos(t),cy+r*sin(t)) for t,r in
                      [(a,radius),(a,radius+3.8),(b,radius+3.8),(b,radius)]],.54,ink)
            if j%2==0:
                l=28 if j%12==0 else (14 if j%6==0 else 7)
                box((radius-16)*cos(a),cy+(radius-16)*sin(a),.55,l,4 if l>20 else 2,.14,ink,0,a)
        for sign in [-1,1]:
            box(0,cy+sign*(radius+12),.56,86,4,.16,ink)
    finish_deck(name, W, H, hulls, ink, [('03',-535,0,166,88),('T W I N   C O R E S',-535,-66,176,14)])

def finish_deck(name, W, H, hulls, ink, labels):
    """Shared tiled chamber FBX, stencil, surface UVs and one UCX hull per straight strip."""
    import bpy
    import bmesh
    for text,x,y,w,h in labels:
        curve=bpy.data.curves.new('Stencil','FONT')
        curve.body=text
        curve.align_x=curve.align_y='CENTER'
        curve.font=bpy.data.fonts.load('C:/Windows/Fonts/arialbd.ttf')
        obj=bpy.data.objects.new('Stencil',curve)
        bpy.context.collection.objects.link(obj)
        bpy.context.view_layer.update()
        mesh=obj.to_mesh()
        mesh.calc_loop_triangles()
        surface([(x-v.co.x*w/obj.dimensions.x,y+v.co.y*h/obj.dimensions.y,.65) for v in mesh.vertices],
                [tuple(reversed(t.vertices)) for t in mesh.loop_triangles],ink)
        obj.to_mesh_clear()
        bpy.data.objects.remove(obj,do_unlink=True)
    data=bpy.data.meshes.new(name)
    data.from_pydata([(x,-y,z) for x,y,z in V],[],[tuple(reversed(f)) for f in F])
    data.materials.append(kit['mat'])
    data.uv_layers.new()
    data.uv_layers.new(name='FinishUV')
    col=data.color_attributes.new(name='Finish',type='BYTE_COLOR',domain='CORNER')
    for l in data.loops:
        x,y,z=V[l.vertex_index]
        color=C[l.vertex_index]
        col.data[l.index].color=(*color[:3],.1 if color==dark else .48)
    # Project thin fasteners and tile sides locally, keeping the main wear UV continuous.
    for poly in data.polygons:
        nx,ny,nz=map(abs,poly.normal)
        for index in poly.loop_indices:
            x,y,z=V[data.loops[index].vertex_index]
            top=nz>=max(nx,ny)
            side=((x if ny>nx else y)/315,z/64)
            data.uv_layers[0].data[index].uv=(x/315,y/315) if top else side
            data.uv_layers[1].data[index].uv=(x/W+.5,.5-y/H) if top else side
    # Tiny stencil counters need explicit tangents when imported into Unreal.
    bm=bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.calc_area()<.006],context='FACES')
    bm.to_mesh(data)
    bm.free()
    bpy.ops.object.select_all(action='DESELECT')
    def select(mesh):
        actor=bpy.data.objects.new(mesh.name,mesh)
        bpy.context.collection.objects.link(actor)
        actor.select_set(True)
    select(data)
    for i,hull in enumerate(hulls):
        mesh=bpy.data.meshes.new('UCX_%s_%02d'%(name,i))
        mesh.from_pydata([(x,-y,z) for x,y,z in hull],[],[(0,1,2,3),(7,6,5,4),
                          (0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)])
        select(mesh)
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,bake_anim=False,
                             mesh_smooth_type='FACE',colors_type='SRGB',use_tspace=True)
    V.clear()
    F.clear()
    C.clear()

def build_bays():
    # Local +Y points out of the room. All trim is behind or above the blocking wall.
    shell=(.48,.50,.52,0)
    box(0,73,116,382,136,263,dark,9)
    box(0,68,239,366,136,48,shell,7)
    box(0,56,265,252,96,12,metal,3)
    box(0,56,271,234,86,6,black,2)
    for s in (-1,1):
        box(s*152,60,255,58,143,38,shell,6)
        box(s*152,53,274,26,78,3,metal,1)
        for i in range(6):
            box(s*152,25+i*11,276,22,5,3,black)
        for y in (3,114):
            pipe(s*152,y,275,5,2,dark,n=10)
        pipe(s*110,156,99,24,283,metal,n=16)
        for z in (5,198,228):
            pipe(s*110,156,z,29,12,dark,n=16)
        for i in range(4):
            box(s*(49+i*15),54,275,7,52,2,dark)
    pipe(0,55,275,40,5,metal,n=36)
    pipe(0,55,278,34,4,dark,n=36)
    box(0,-3,255,242,20,18,black,3)
    save('TwinBay')
    for name,color,angle in [('Plus',(1,.16,.008,.94),0),('Cross',(.005,.61,.95,.94),pi/4)]:
        # Keep + and X readable on the two diagonal docking faces as well.
        for suffix,rotation in [('',0),('Diagonal',pi/4)]:
            for a in (angle+rotation,angle+rotation+pi/2):
                box(0,55,281,48,10,4,color,1,a)
            for s in (-1,1):
                for i in range(4):
                    box(s*(49+i*15),54,277,7,49,2,color)
                box(s*58,-3,265,108,10,3,color,1)
            save('TwinSignal'+name+suffix)
        # A small illuminated section of the dial remains visible when the bay is off screen.
        dim=(*color[:3],.16)
        for i in range(-4,5):
            a=i*pi/48
            box(715*sin(a),715*cos(a),1.12,33,5,.35,dim,0,-a)
        save('TwinDial'+name)

if __name__=='__main__':
    out=Path(__file__).resolve().parent
    kit=runpy.run_path(str(out.parent/'Service'/'BuildServiceOffset.py'),run_name='service_library')
    V,F,C,box,pipe,rings,surface,dark,metal,black,save=[kit[k] for k in
        ('V','F','C','box','pipe','rings','surface','dark','metal','black','save')]
    save.__globals__['out']=str(out)
    build_deck('SM_LabDeckTwinPair',PAIR,[(-645,530),(645,530)])
    build_deck('SM_LabDeckTwinCross',CROSS,[(0,725)])
    build_bays()
