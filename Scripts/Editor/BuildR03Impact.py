"""Geometry Script authoring pass for the articulated R03 impact tester. cm, +X forward."""
from math import sin, cos, pi
import sys
import unreal as u

sys.path.insert(0, u.Paths.convert_relative_path_to_full(u.Paths.project_dir()+'Scripts/Editor'))
import BuildR02Hover as kit
from BuildR02Hover import Model, WHITE, STEEL, CHROME, INK, DARK, YELLOW, EDGE, TAU

ROOT='/Game/ReflectionLab/Art/Enemies/Impact03/'
VIOLET=(.55,.025,1,.95)
RUBBER=(.027,.031,.042,0)
AMBER=(1,.335,.01,.08)


def shell(m, origin, profiles, col, axis='z', power=.64,n=32):
    # Graduated superellipse cross sections for pressed sheet housings.
    def curve(a):
        return (1 if a>0 else -1)*abs(a)**power
    def pt(i,h,x,y):
        return kit.transform((x*curve(cos(TAU*i/n)),y*curve(sin(TAU*i/n)),h),origin,0,axis)
    m.loft([[pt(i,h,x,y) for i in range(n)] for h,x,y in profiles],col)


def target(m, center, radius, axis='z'):
    for i in range(32):
        a=TAU*i/32
        m.face([kit.transform(p,center,0,axis) for p in [(0,0,0),kit.xy(radius,a,0),kit.xy(radius,a+TAU/32,0)]],
               INK if i//8%2 else YELLOW)


def torso():
    m=Model()
    m.disk((-6,0,-33),19,27,INK,32)
    for z in range(-44,-24,5):m.disk((-6,0,z),20,2,STEEL,32)
    shell(m,(-5,0,0),[(-27,19,21),(-14,26,36),(10,28,38),(22,21,30)],DARK)
    m.disk((0,0,0),19,98,STEEL,32,'y')
    shell(m,(0,0,0),[(-18,25,30),(-14,29,36),(9,32,39),(19,30,37),(26,23,30),(28,19,27)],WHITE)
    # Back-mounted load cell and slotted cooling radiator.
    m.box((-21,0,25),(21,57,14),DARK,3)
    m.box((-21,0,32),(16,53,2),INK,.6)
    for side in [-1,1]:
        m.box((-22,side*30,23),(17,6,14),EDGE,1)
        for j in range(3):m.box((-26+4*j,side*30,30.2),(2,5,.5),AMBER,.1,-.3)
        for y,r in [(39,21),(42,19),(45,20)]:
            m.disk((0,side*y,0),r,3,INK if y!=42 else CHROME,32,'y')
        for j in range(5):m.box((-32,side*(8+4*j),2),(3,2,19),STEEL,.6)
        m.box((1,side*27,26),(17,3,2),DARK,.5)
        m.disk((10,side*24,28.2),1.2,1,STEEL,10)
    for y,glyph in [(-6,'abcdef'),(6,'abcdg')]:
        for key,x,v,w,h in [('a',-8,0,2.8,9),('b',-4,4,8,2.8),('c',4,4,8,2.8),
                             ('d',8,0,2.8,9),('e',4,-4,8,2.8),('f',-4,-4,8,2.8),('g',0,0,2.8,9)]:
            if key in glyph:m.box((3+x,-y-v,28.25),(w,h,.6),INK,.12)
    for j in range(5):m.box((3+j*2.6,-17,28.23),(1.5,6,.5),AMBER,.1,.4)
    return m


def head():
    m=Model()
    m.disk((-10,0,-5),11,20,INK,20,'x')
    shell(m,(0,0,0),[(-19,6,7),(-16,10,9),(-4,14,14),(6,14,15),(13,11,12),(16,8,9)],WHITE,power=.87)
    m.disk((0,0,16.3),7.8,1,DARK)
    target(m,(0,0,16.87),7.4)
    m.disk((14,0,2),7,1,INK,24,'x')
    target(m,(14.6,0,2),6.7,'x')
    for s in (-1,1):
        m.disk((0,15*s,0),6,3,DARK,16,'y')
        m.disk((0,17*s,0),4,1,AMBER,16,'y')
    return m


def joint(m,at,r):
    m.disk(at,r,1.72*r,DARK,24,'y')
    for s in (-1,1):
        x,y,z=at
        for offset,size,col in [(.85,.79,STEEL),(.96,.52,INK),(1.05,.38,CHROME)]:
            m.disk((x,y+s*r*offset,z),r*size,.16*r,col,16,'y')


def link(leg=False):
    m=Model()
    joint(m,(0,0,0),13 if leg else 16)
    m.disk((25,0,0),10,49,STEEL,20,'x')
    r=14 if leg else 18
    shell(m,(0,0,0),[(4,r-3,r-3),(8,r,r),(17,r,r),(36,12,13),(39,10,11)],WHITE,'x')
    m.disk((41,0,0),11,4,INK,24,'x')
    for s in (-1,1):
        m.box((15,s*r,0),(9,1,8),AMBER,.3)
        m.disk((16,s*(r+1),0),2,1,INK,8,'y')
    return m


def ram():
    m=Model()
    joint(m,(0,0,0),13)
    shell(m,(0,0,0),[(4,12,14),(9,19,19),(26,20,20),(30,18,18)],WHITE,'x')
    m.disk((30,0,0),18,5,STEEL,32,'x')
    m.disk((33,0,0),16,2,INK,32,'x')
    m.disk((33,0,0),8,7,CHROME,24,'x')
    for a in [pi/4+i*pi/2 for i in range(4)]:
        y,z=11*cos(a),11*sin(a)
        m.disk((34,y,z),4,6,DARK,16,'x')
    m.box((17,0,19.8),(16,12,1),DARK,.4)
    for j in range(3):m.box((12+j*5,0,20.5),(2,9,1),YELLOW,.2,.24)
    return m


def pad():
    m=Model()
    for i in range(4):
        a=pi/4+i*pi/2
        y,z=11*cos(a),11*sin(a)
        m.disk((-24,y,z),3.15,37,CHROME,16,'x')
        m.disk((-13,y,z),4,4,STEEL,16,'x')
    m.disk((-22,0,0),6.5,39,STEEL,24,'x')
    for x,r,h,col in [(-9,18,6,DARK),(-4,23,8,WHITE),(1,23,3,EDGE),(4,21,4,INK),(7,20,4,RUBBER),
                       (9,17,1,INK),(9.7,15,1,RUBBER),(10.3,10,1,DARK),(11,8,1,RUBBER)]:
        m.disk((x,0,0),r,h,col,32,'x')
    for i in range(8):
        a=TAU*i/8
        m.disk((3,21*cos(a),21*sin(a)),1,1,STEEL,8,'x')
    return m


def shin():
    m=Model()
    joint(m,(0,0,0),11)
    m.disk((26,0,0),8,45,CHROME,18,'x')
    shell(m,(0,0,0),[(4,12,12),(9,14,14),(31,9,11),(34,8,9)],WHITE,'x')
    for i in range(3):m.disk((36+4*i,0,0),9,2,DARK,20,'x')
    return m


def foot():
    m=Model()
    m.box((6,0,-10),(40,24,8),INK,3)
    m.box((6,0,-4),(37,23,9),STEEL,3)
    m.box((13,0,0),(23,22,11),WHITE,3)
    joint(m,(0,0,1),9)
    for j in (-1,0,1):m.box((23,7*j,-5),(9,6,9),DARK,1)
    m.box((16,0,6),(4,19,.8),AMBER,.3)
    return m


def field():
    name='M_R03Field'
    TOOLS, MEL, LIB = kit.TOOLS, kit.MEL, kit.LIB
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
    mat.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
    # Leave a visible gap around the hull without scaling the attached hit sphere.
    normal=node('VertexNormalWS',-640,520)
    shell=node('Multiply',-320,520,const_b=16.0)
    feed(normal,'',shell,'A')
    out(shell,'WORLD_POSITION_OFFSET')
    tint=node('VectorParameter',-640,-300,parameter_name='ProjectileColor',default_value=u.LinearColor(.06,.7,1,1))
    light=node('Multiply',-280,-300,const_b=1.9)
    feed(tint,'',light,'A')
    out(light,'EMISSIVE_COLOR')
    edge=node('Fresnel',-990,60,exponent=3.5,base_reflect_fraction=.003)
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


def build():
    kit.ROOT=ROOT
    if not kit.LIB.does_asset_exist(ROOT+'M_R03Field'):
        field()
    mat=u.load_asset('/Game/ReflectionLab/Art/Enemies/Reflector02/M_R02Shell')
    assert mat
    cell=Model()
    cell.box((0,0,0),(12,5.6,2),VIOLET,.6)
    parts=dict(Torso=torso(),Head=head(),Arm=link(),Ram=ram(),Pad=pad(),Thigh=link(True),Shin=shin(),Foot=foot(),Cell=cell)
    for key,model in parts.items():
        name='SM_R03'+key
        if not kit.LIB.does_asset_exist(ROOT+name):
            model.save(name,mat)
        print('R03ART',name,len(model.faces))


if __name__=='__main__':
    build()
