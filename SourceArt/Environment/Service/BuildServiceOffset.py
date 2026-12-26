"""Build with bpy 4.3 in a separate Python process, from the project root.
Import FBX with vertex colors set to Replace. All meshes use M_LabAssembly.
"""
import bpy,os,math,sys
from math import cos,sin,pi

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.scale_length=.01
bpy.context.preferences.filepaths.save_version=0
out=os.path.abspath('SourceArt/Environment/Service')
os.makedirs(out,exist_ok=True)
mat=bpy.data.materials.new('Industrial')
mat.use_nodes=True
nodes=mat.node_tree.nodes
node=nodes.new("ShaderNodeVertexColor")
node.layer_name='Finish'
mat.node_tree.links.new(node.outputs[0],nodes.get('Principled BSDF').inputs[0])
V=[];F=[];C=[]
dark=(.026,.036,.046,0)
black=(.008,.012,.018,0)
metal=(.14,.165,.18,0)
white=(.7,.68,.63,0)
edge=(.36,.38,.39,0)
lit=(1,.86,.65,.95)
amber=(1,.12,.003,.85)
def surface(verts,faces,c):
    n=len(V)
    V.extend(verts);F.extend([tuple(n+i for i in f) for f in faces]);C.extend([c]*len(verts))
def rings(L,c):
    n=len(L[0])
    f=[tuple(reversed(range(n)))]
    for k in range(len(L)-1):
        for i in range(n):
            j=(i+1)%n
            f.append(tuple(k*n+v for v in (i,j,j+n,i+n)))
    f.append(tuple(range(n*(len(L)-1),n*len(L))))
    surface(sum(L,[]),f,c)
def box(x,y,z,w,h,d,c,r=0,a=0):
    r=min(r,min(w,h,d)*.44)
    L=[]
    for dz,b in ([(-d/2,r),(-d/2+r,0),(d/2-r,0),(d/2,r)] if r else [(-d/2,0),(d/2,0)]):
        t=w/2-b;q=h/2-b;j=r*.65
        pts=[(-t+j,-q),(t-j,-q),(t,-q+j),(t,q-j),(t-j,q),(-t+j,q),(-t,q-j),(-t,-q+j)] if r else [(-t,-q),(t,-q),(t,q),(-t,q)]
        L.append([(x+i*cos(a)-k*sin(a),y+i*sin(a)+k*cos(a),z+dz) for i,k in pts])
    rings(L,c)
def pipe(x,y,z,r,l,c,side=False,n=16):
    rings([[(x+r*cos(i*2*pi/n),y+t,z-r*sin(i*2*pi/n)) if side else (x+r*cos(i*2*pi/n),y+r*sin(i*2*pi/n),z+t) for i in range(n)] for t in (-l/2,l/2)],c)
def save(name):
    name='SM_Lab'+name
    if (__name__ == 'service_library' and name in ('SM_LabServiceOffset150','SM_LabServiceManifold','SM_LabServiceStep150')) or ('--step-only' in sys.argv and name != 'SM_LabServiceStep150'):
        V.clear()
        F.clear()
        C.clear()
        return
    data=bpy.data.meshes.new(name)
    norm=[(x,-y,z) for x,y,z in V]
    data.from_pydata(norm,[],[tuple(reversed(f)) for f in F])
    data.materials.append(mat)
    uv=data.uv_layers.new()
    data.uv_layers.new(name='FinishUV')
    col=data.color_attributes.new(name='Finish',type='BYTE_COLOR',domain='CORNER')
    uv=data.uv_layers[0]
    data.validate(verbose=True)
    for l in data.loops:
        idx=l.vertex_index
        x,y,z=V[idx]
        r,g,b,e=C[idx]
        steel=.72 if not e else 0
        if e:e*=.46
        else:
            f=max(.04,min(1,(z+570)/420))
            r,g,b=(q*f for q in (r,g,b))
        col.data[l.index].color=(r,g,b,.5+e*.5-steel*.5)
        uv.data[l.index].uv=((x+.37*z)/315,(y+.68*z)/315)
        data.uv_layers[1].data[l.index].uv=(.5,.5)
    obj=bpy.data.objects.new(name,data)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.ops.export_scene.fbx(filepath=out+'/'+name+'.fbx',use_selection=True,add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',colors_type='SRGB')
    V.clear();F.clear();C.clear()
# Centered in the gap. +X = Pressure, +Y = towards the chambers.
def offset(x):
    t=max(0,min(1,(x+210)/340))
    return 75*(cos(pi*t))
def sweep(y,z,r,c,n=24):
    sections=[]
    for x in [-334,-240]+list(range(-210,131,10))+[190,334]:
        a=math.atan((offset(x+.01)-offset(x-.01))/.02)
        sections.append([(x-sin(a)*r*cos(i*2*pi/n),y+offset(x)+cos(a)*r*cos(i*2*pi/n),z+r*sin(i*2*pi/n)) for i in range(n)])
    rings(sections,c)
def coll(x,y,z,r,w,c):
    rings([[(x+t,y+r*cos(i*pi/12),z+r*sin(i*pi/12)) for i in range(24)] for t in [-w/2,w/2]],c)
steelblue=(.068,.082,.096,0)
# Dedicated floating channels behind the deck. The inner fascia follows the square step.
for y,z,r in [(315,-180,48),(184,-200,55),(-320,-125,26),(-265,-125,17),(-220,-125,17),(-30,-440,30),(50,-440,30)]:
    sweep(y,z,r,dark)
    for x in (-328,328,150):
        coll(x,y+offset(x),z,r+6,26 if abs(x)>300 else 14,steelblue)
        coll(x-15,y+offset(x),z,r+3,4,black)
for i in range(6):
    sweep(407-i*13,-140,5,metal,10)
for i in (-1,1):
    # A raised strap and sleeves bridge the varying end margins of the stretched straight kits.
    box(328*i,374.5-75*i,-140,28,84,18,steelblue,2)
    for j in (-1,1):
        pipe(328*i,374.5-75*i+j*34,-130,3,3,metal,n=8)
        box(320*i,485*j-75*i,-325,24,46,655,dark,2)
    box(159*i,485-75*i,-321,321,42,640,dark,2)
    box(159*i,-485-75*i,-321,321,42,640,dark,2)
    for j in (1,2,3):
        box(i*(j-.5)*103,452-75*i,-290,22,25,570,metal,2)
        box(i*(j-.5)*103,425-75*i,-150,28,40,25,dark,3)
        box(i*(j-.5)*103,404-75*i,-150,5,5,13,amber)
    box(i*162,-i*75,-655,330,1038,39,black)
    box(i*163,-i*75,-329,38,940,48,dark,3)
    box(i*163,-i*75,-305,45,942,6,metal,2)
    for y in (-124,124):
        sweepY=y*i
        box(i*161,sweepY-i*75,-252,48,84,29,dark,3)
        box(i*161,sweepY-i*75,-235,19,35,5,amber,1)
for y in (-124,124):
    sweep(y,-291,8,metal,8)
for y in (-485,485):
    box(0,y,-322,43,159,644,dark,2)

box(0,0,-345,38,965,50,dark,3)
box(0,0,-317,48,957,8,metal,2)
for k,c in enumerate(C):
    if not c[3]: C[k]=tuple(v*.27 for v in c)
save('ServiceOffset150')
# Removable maintenance housing on the straight, with flange collars, inset grille and inspection lights.
for y,z,r in [(315,-180,48),(184,-200,55)]:
    for side in (-1,1):
        coll(side*59,y-75,z,r+10,19,steelblue)
        coll(side*71,y-75,z,r+5,6,black)
box(0,175,-181,112,288,158,black,8)
box(0,175,-165,106,278,155,steelblue,7)
box(0,175,-88,88,251,9,dark,3)
for y in (110,238):
    box(0,y,-81,79,116,9,metal,3)
    box(0,y,-76,58,89,5,black,2)
    for j in range(8):
        box(0,y-36+j*10,-72,51,4,7,steelblue,1)
    for dx in (-33,33):
        for dy in (-50,50):pipe(dx,y+dy,-76,3,3,dark,n=8)
for side in (-1,1):
    box(46*side,175,-96,9,278,25,steelblue,2)
    box(46*side,175,-81,5,42,6,amber,1)
for k,c in enumerate(C):
    if not c[3]: C[k]=tuple(v*.30 for v in c)
save('ServiceManifold')

# Wall step. The pivot sits on the floor seam halfway between wall centerlines.
# +X is playable floor. The load-bearing column stays on the service side.
shell=(.476,.4624,.4284,0)
trim=(.115,.138,.154,0)
ceramic=(.38,.39,.39,0)
box(-24,0,-48,46,129,108,dark,4)
box(-24,0,-66,55,134,20,trim,3)
box(-24,0,116,45,113,244,black,3)
box(-24,0,118,48,102,230,shell,4)
for side in (-1,1):
    # Wrap both wall ends. The metal seams remain below the porcelain lip.
    box(-24,48*side,117,49,8,237,trim,1)
    box(-24,48*side,20,51,9,22,dark,2)
    box(-12,75*side,242,74,46,10,trim,2)
    box(-12,75*side,248,72,45,9,shell,2)
    box(-12,75*side,252,37,4,2,edge,0.5)
# Raised lid, inset instrument panel and a narrow neutral work light.
box(-19,0,241,60,120,16,trim,3)
box(-19,0,250,59,119,13,shell,4)
box(-19,0,256,33,88,4,trim,1)
box(-19,0,258,26,81,3,dark,1)
box(-19,11,260,10,42,2,ceramic,.6)
box(-19,11,261,6,38,1.4,(.89,.94,1,.65),.4)
for i in range(4):
    box(-19,-17-5*i,260,18,2,2,edge,.4)
for x in (-42,4):
    for y in (-48,48):
        pipe(x,y,256.5,1.6,1,metal,n=8)
save('ServiceStep150')
