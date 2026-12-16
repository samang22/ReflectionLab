"""Author the R02 hovering optical test rig in Unreal's Geometry Script. Units are cm; +X forward."""
from math import cos, sin, pi, radians, sqrt
import unreal as u

ROOT = '/Game/ReflectionLab/Art/Enemies/Reflector02/'
LIB = u.EditorAssetLibrary
TOOLS = u.AssetToolsHelpers.get_asset_tools()
MEL = u.MaterialEditingLibrary
WHITE = (.78, .77, .72, 0)
EDGE = (.48, .52, .54, 0)
INK = (.018, .023, .032, 0)
STEEL = (.15, .18, .22, 0)
DARK = (.045, .054, .066, 0)
CHROME = (.48, .53, .60, 0)
AQUA = (.03, .83, 1, .9)
GOLD = (1, .39, .018, .64)
YELLOW = (1, .62, .01, .08)
TAU = 2*pi


def material(name='M_R02Shell'):
    mat = TOOLS.create_asset(name, ROOT[:-1], u.Material, u.MaterialFactoryNew())
    def node(kind, x, y, **kwargs):
        n = MEL.create_material_expression(mat, getattr(u, 'MaterialExpression'+kind), x, y)
        for key, value in kwargs.items():
            n.set_editor_property(key, value)
        return n
    def feed(a, output, b, pin):
        assert MEL.connect_material_expressions(a, output, b, pin), pin
    def out(n, prop):
        assert MEL.connect_material_property(n, '', getattr(u.MaterialProperty, 'MP_'+prop))
    if name == 'M_R02Field':
        mat.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
        # Leave a visible gap around the hull without scaling the attached hit sphere.
        normal=node('VertexNormalWS',-640,520)
        shell=node('Multiply',-320,520,const_b=25.0)
        feed(normal,'',shell,'A')
        out(shell,'WORLD_POSITION_OFFSET')
        tint=node('VectorParameter',-640,-300,parameter_name='ProjectileColor',default_value=u.LinearColor(.06,.7,1,1))
        light=node('Multiply',-280,-300,const_b=2.6)
        feed(tint,'',light,'A')
        out(light,'EMISSIVE_COLOR')
        edge=node('Fresnel',-990,60,exponent=1.65,base_reflect_fraction=.045)
        strength=node('Multiply',-720,60,const_b=10.0)
        feed(edge,'',strength,'A')
        opacity=node('ScalarParameter',-720,300,parameter_name='FadeOpacity',default_value=.12)
        fade=node('Multiply',-320,90)
        feed(strength,'',fade,'A')
        feed(opacity,'',fade,'B')
        out(fade,'OPACITY')
        MEL.recompile_material(mat)
        assert LIB.save_loaded_asset(mat,False)
        return mat
    color = node('VertexColor', -1100, 0)
    tint = node('VectorParameter', -1100, -240, parameter_name='Tint', default_value=u.LinearColor(1,1,1,1))
    paint = node('Multiply', -780, -170)
    feed(color,'',paint,'A')
    feed(tint,'',paint,'B')
    out(paint,'BASE_COLOR')
    gain = node('ScalarParameter', -790, 350, parameter_name='Glow', default_value=3.2)
    glow = node('Multiply', -540, 270)
    feed(color,'A',glow,'A')
    feed(gain,'',glow,'B')
    emission = node('Multiply', -300, 210)
    feed(paint,'',emission,'A')
    feed(glow,'',emission,'B')
    out(emission,'EMISSIVE_COLOR')
    out(node('ScalarParameter', -500, -360, parameter_name='Roughness',default_value=.32),'ROUGHNESS')
    out(node('ScalarParameter', -500, -500, parameter_name='Metal',default_value=.42),'METALLIC')
    MEL.recompile_material(mat)
    assert LIB.save_loaded_asset(mat, False)
    return mat


def xy(r, a, z):
    return (r*cos(a), r*sin(a), z)


def transform(p, origin, yaw, axis):
    x,y,z = p
    if axis == 'x': x,y,z = z,y,-x
    if axis == 'y': x,y,z = x,z,-y
    return (origin[0]+x*cos(yaw)-y*sin(yaw), origin[1]+x*sin(yaw)+y*cos(yaw), origin[2]+z)


class Model:
    def __init__(self):
        self.verts, self.normals, self.uv, self.colors, self.faces = [],[],[],[],[]

    def face(self, points, color):
        # Draw with outward CCW winding, then convert to Unreal clockwise indices.
        a,b,c = points[:3]
        x,y,z = [v-w for v,w in zip(b,a)]
        i,j,k = [v-w for v,w in zip(c,a)]
        n = (y*k-z*j,z*i-x*k,x*j-y*i)
        length = sqrt(sum(v*v for v in n))
        if length < 1.e-7: return
        normal = u.Vector(*(v/length for v in n))
        start = len(self.verts)
        drop = max(range(3), key=lambda index: abs(n[index]))
        for p in points:
            self.verts.append(u.Vector(*p))
            self.normals.append(normal)
            self.colors.append(u.LinearColor(*color))
            self.uv.append(u.Vector2D(p[(drop+1)%3]/100,p[(drop+2)%3]/100))
        for index in range(1,len(points)-1):
            self.faces.append(u.IntVector(start,start+index+1,start+index))

    def loft(self, loops, color, caps=True):
        for lo,hi in zip(loops,loops[1:]):
            for i in range(len(lo)):
                self.face([lo[i-1],lo[i],hi[i],hi[i-1]],color)
        if caps:
            self.face(loops[0][::-1],color)
            self.face(loops[-1],color)

    def box(self, origin, size, color, bevel=1, yaw=0):
        x,y,z = [v/2 for v in size]
        b = min(bevel,x*.45,y*.45,z*.6)
        def outline(h,d):
            X,Y = x-d,y-d
            p = [(X,-Y+b),(X,Y-b),(X-b,Y),(-X+b,Y),(-X,Y-b),(-X,-Y+b),(-X+b,-Y),(X-b,-Y)]
            return [transform((i,j,h),origin,yaw,'z') for i,j in p]
        self.loft([outline(-z,b),outline(-z+b,0),outline(z-b,0),outline(z,b)],color)

    def disk(self, origin, r, h, color, n=24, axis='z', bevel=.7):
        b = min(r*.22, h*.3, bevel)
        self.loft([[transform(xy(rad,i*TAU/n,z),origin,0,axis) for i in range(n)]
                   for rad,z in [(r-b,-h/2),(r,-h/2+b),(r,h/2-b),(r-b,h/2)]],color)

    def band(self, inner, outer, z, height, color, start=0, end=TAU, n=56, bevel=1):
        b = min(bevel,(outer-inner)*.35,height*.35)
        low,high=z-height/2,z+height/2
        section=[(inner+b,low),(inner,low+b),(inner,high-b),(inner+b,high),
                 (outer-b,high),(outer,high-b),(outer,low+b),(outer-b,low)]
        self.loft([[xy(r,start+(end-start)*i/n,h) for r,h in section] for i in range(n+1)],color,end-start<TAU-.001)

    def save(self, name, mat):
        mesh = u.DynamicMesh()
        mesh.append_buffers_to_mesh(u.GeometryScriptSimpleMeshBuffers(vertices=self.verts, normals=self.normals,
            uv0=self.uv, vertex_colors=self.colors, triangles=self.faces))
        assert mesh.get_has_vertex_colors()
        opts=u.GeometryScriptCreateNewStaticMeshAssetOptions(enable_collision=False, enable_recompute_tangents=True)
        asset, outcome=u.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh,ROOT+name,opts)
        assert asset, outcome
        asset.set_material(0, mat)
        assert LIB.save_loaded_asset(asset,False)
        u.log('R02MODEL '+name+' '+str(len(self.faces)))


def hull():
    m=Model()
    m.disk((0,0,-8),78,46,DARK,64,bevel=4)
    m.band(70,82,-19,12,STEEL)
    m.band(79,83,-13,2,INK)
    m.band(74,84,-5,10,INK)
    m.band(38,82,10,18,STEEL)
    m.disk((0,0,15),46,32,INK,64,bevel=4)
    m.band(38,46,29,10,STEEL)
    m.band(35,42,34,4,CHROME)
    m.band(34,39,36,3,INK)
    for i in range(12):
        a=TAU*i/12
        m.band(50,87,17,29,WHITE,a-.248,a+.248,6,3.5)
        for sign in (-1,1):
            m.disk(xy(75,a+sign*.176,31.5),1.45,.5,STEEL,8)
        m.box(xy(86.8,a,17),(2,24,11),INK,.6,a)
        for z in (15,19):
            m.box(xy(88,a,z),(1,18,1.4),GOLD,.2,a)
        m.box(xy(48,a,20),(9,7,10),CHROME,1.1,a)
    # Crash-test quartered fiducial and stencilled test number.
    for i in range(4):
        a=i*pi/2
        for j in range(8):
            t=a+j*pi/16
            pts=[(0,0,0),xy(8,t,0),xy(8,t+pi/16,0)]
            m.face([transform(p,xy(68,pi+.524,31.8),0,'z') for p in pts],YELLOW if i%2 else INK)
    for side,glyph in [(-1,'abcdef'),(1,'abged')]:
        for key,x,y,w,h in [('a',-6,0,2,8),('b',-3,4,6,2),('c',3,4,6,2),('d',6,0,2,8),
                             ('e',3,-4,6,2),('f',-3,-4,6,2),('g',0,0,2,8)]:
            if key in glyph: m.box((-68-x,-side*6+y,31.8),(w,h,.32),INK,.06)
    for side in (-1,1):
        m.box((62,side*44,18),(42,29,36),WHITE,4)
        m.box((82,side*44,16),(7,23,26),INK,1.8)
        m.disk((68,side*59,18),10,4,DARK,20,'y')
        m.disk((68,side*61,18),6,2,YELLOW,20,'y')
        m.disk((68,side*62,18),3,2,STEEL,12,'y')
    return m


def iris():
    m=Model()
    m.disk((0,0,33),35,5,INK,64)
    # Eight swept amber aperture blades with a bright ground-glass rim.
    for k in range(8):
        a=k*TAU/8
        for i in range(7):
            def tip(j,r):
                return xy(8+25*r,a+.74*r+j*(TAU/8-.023),36+4*(1-r*r))
            t=i/7
            m.face([tip(0,t),tip(0,t+1/7),tip(1,t+1/7),tip(1,t)],
                   (1,.19+.27*t,.009,.1+.45*t))
    m.band(32.6,34.6,36,2,GOLD)
    m.disk((0,0,39.6),8.3,1.4,DARK,32)
    m.disk((0,0,40.4),4,.8,GOLD,24)
    return m


def rotor():
    m=Model()
    m.band(78,85,-9,9,STEEL)
    for i in range(16):
        a=TAU*i/16
        m.band(80,86,-9,7,EDGE,a-.135,a+.135,4)
        m.band(84,86,-9,4,AQUA,a+.14,a+.21,3)
    return m


def jets():
    m=Model()
    for i in range(6):
        a=TAU*i/6
        m.disk(xy(59,a,-34),15,14,STEEL)
        m.disk(xy(59,a,-41),13,6,INK)
        m.disk(xy(59,a,-46),11,6,AQUA)
        m.disk(xy(82,a,-22),3,4,AQUA,12)
    return m


def pistons():
    m=Model()
    for sign in (-1,1):
        y=44*sign
        m.disk((99,y,16),8,38,CHROME,20,'x')
        m.disk((91,y,16),9,3,DARK,20,'x')
        m.disk((110,y,16),10,4,STEEL,20,'x')
        m.box((116,y,16),(13,23,27),DARK,2)
        m.disk((114,y+sign*12,16),6,3,EDGE,12,'y')
        m.box((116,y,31),(7,15,3),AQUA,.6)
    return m


def frame():
    # Normalized to the same 100 cm cube as FrontalShield. The parent provides BP scale.
    m=Model()
    for side in (-1,1):
        m.box((0,side*47.4,0),(137,6.4,101),WHITE,1.8)
        m.box((0,side*44.1,0),(111,1.1,94),DARK,.3)
        m.box((0,side*43.4,0),(105,.46,94),AQUA,.1)
        for z in (-32,32):
            m.box((69,side*47.4,z),(4,1.8,2.6),STEEL,.45)
    m.box((0,0,-48),(115,91,5),EDGE,1)
    for z in (-44,49.6):
        m.box((0,0,z),(108,88,1.35),AQUA,.4)
    return m


def build():
    models={'Hull':hull,'Iris':iris,'Rotor':rotor,'Lift':jets,'Rams':pistons,'Frame':frame}
    names=['SM_R02'+k for k in models]
    assert not any(LIB.does_asset_exist(ROOT+n) for n in names+['M_R02Shell','M_R02Field']), 'Refusing to overwrite an authored asset'
    material('M_R02Field')
    mat=material()
    for label,fn in models.items(): fn().save('SM_R02'+label,mat)


if __name__ == '__main__':
    build()
