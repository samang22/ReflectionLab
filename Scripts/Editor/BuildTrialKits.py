"""Selected A C / B B A C / B B / B C C / B. Build local-space, detachable equipment in cm."""
from math import pi, sin, cos
import sys
import unreal as u

sys.path.insert(0, u.Paths.convert_relative_path_to_full(u.Paths.project_dir()+'Scripts/Editor'))
import BuildR02Hover as kit
from BuildR02Hover import Model, WHITE, EDGE, CHROME, INK, DARK, STEEL, TAU
from BuildR03Impact import shell, target

ROOT = '/Game/ReflectionLab/Art/Enemies/TrialKits/'
BASE = '/Game/ReflectionLab/Gameplay/Enemies/BP_RL'
PAINT = '/Game/ReflectionLab/Art/Enemies/Reflector02/M_R02Shell'
RED = (.78,.012,.022,.08)
ALARM = (1,.014,.018,.94)
ORANGE = (1,.235,.003,.78)
HOT = (1,.58,.045,.95)
GOLD = (1,.43,.01,.8)
VIOLET = (.52,.035,1,.9)
CYAN = (.006,.85,1,.82)
lib = u.EditorAssetLibrary


def tube(m, center, r, length, color, axis='x'):
    m.disk(center,r,length,color,24,axis,min(.75,length*.22))


def ring(m, center, r, width, depth, color, axis='x', n=32):
    loops = []
    for i in range(n+1):
        a = TAU*i/n
        loops.append([kit.transform(kit.xy(rad,a,z),center,0,axis)
                      for rad,z in [(r-width,-depth/2),(r-width,depth/2),(r,depth/2),(r,-depth/2)]])
    m.loft(loops,color,False)


def lens(m,x,y,z,r,color):
    for i,(k,c) in enumerate([(1,INK),(.86,STEEL),(.73,color),(.5,color),(.26,HOT if color in [GOLD,ORANGE] else color)]):
        tube(m,(x+r*.09*i,y,z),r*k,r*.16,c)


def helmet():
    m=Model()
    shell(m,(0,0,0),[(-14,6,6),(-10,11,10),(-4,13,12),(4,14,12),(10,11,9),(13,7,6),(14,2,2)],WHITE,power=.95)
    shell(m,(4,0,0),[(-10,8,8),(-5,12,11.8),(0,12,12.5),(3,10,12)],INK,power=.82)
    for s in [-1,1]:
        tube(m,(0,s*12,0),3.6,2.4,STEEL,'y')
        target(m,(0,s*13.3,0),2.8,'y')
    return m


def pressure():
    m=Model()
    shell(m,(0,0,0),[(30*sin(i*pi/20),30*cos(i*pi/20),30*cos(i*pi/20))
                      for i in range(-9,10)],(1,.215,.002,.36),power=1)
    for axis in ['x','y','z']:
        ring(m,(0,0,0),32.2,3.6,5.5,WHITE,axis)
    for z,r,h,c in [(30,12,4,STEEL),(33,10,3,WHITE),(35,7,2,ORANGE),(-29,14,8,INK)]:
        tube(m,(0,0,z),r,h,c,'z')
    target(m,(0,0,36.2),4.5)
    return m


def nozzle():
    m=Model()
    shell(m,(0,0,0),[(-20,8,8),(-16,12,11),(12,14,13),(18,12,11)],WHITE,'x')
    ring(m,(10,0,0),14,2,2,STEEL)
    lens(m,18,0,0,11,ORANGE)
    m.box((1,0,13),(17,6,2),INK,.45)
    m.box((2,0,14),(13,4,1),HOT,.3)
    return m


def nose():
    m=Model()
    path=[(-54,14,2,3),(-43,18,7,10),(-22,19,12,17),(-3,11,19,21),(17,1,21,20),
          (35,-11,16,17),(44,-15,10,12),(48,-14,3,7)]
    def hood(color,lo,hi,r):
        m.loft([[(x,ry*r*cos(lo+(hi-lo)*j/20),z+rz*r*sin(lo+(hi-lo)*j/20)) for j in range(21)]
                for x,z,rz,ry in path],color)
    hood(WHITE,0,TAU*23/24,1)
    hood(RED,.61,pi-.61,1.055)
    shell(m,(25,0,-14),[(-12,10,15),(-5,15,18),(10,13,18),(19,8,12),(22,3,8)],INK,'x',.76)
    for s in [-1,1]:
        m.box((17,19*s,8),(14,2,3),ORANGE,.6)
    return m


def spring():
    m=Model()
    for x,r,h,c in [(0,6.5,40,STEEL),(-2,7,25,RED),(-16,9,9,WHITE),(15,9,11,WHITE),(9,8,2,INK)]:
        tube(m,(x,0,0),r,h,c)
    return m


def pane(frame):
    # One of three independent curved panels spanning the existing 280 cm collision plane.
    m=Model()
    def arc(y,z,width,depth,height,color):
        path=[]
        for i in range(17):
            a=(y+width*(i/16-.5))/540
            path.append([((540+d)*cos(a)-540,(540+d)*sin(a),z+h)
                         for d,h in [(-depth/2,-height/2),(-depth/2,height/2),(depth/2,height/2),(depth/2,-height/2)]])
        m.loft(path,color)
    if frame:
        for s in [-1,1]:
            arc(0,77*s,94,12,10,WHITE)
            arc(0,82*s,93,7,2,GOLD)
            arc(0,71*s,93,8,3,INK)
            m.box((-2,s*46,0),(8,3,154),STEEL,.9)
            for z in [-64,64]:
                m.box((-2,45*s,z),(14,7,25),WHITE,2)
    else:
        arc(0,0,92,3,145,(1,.3,.014,.2))
    return m


def scope():
    m=Model()
    m.box((-20,0,0),(106,16,17),WHITE,3)
    m.box((-20,0,-8),(99,13,4),DARK,1)
    m.box((-25,0,8),(83,5,2),INK,.5)
    m.box((-25,0,9),(78,2.8,1.4),GOLD,.25)
    for x,r,l,c in [(34,8,12,STEEL),(49,5,24,INK),(66,6,14,WHITE),(74,4,4,GOLD)]:
        tube(m,(x,0,0),r,l,c)
    tube(m,(14,0,21),16,28,WHITE)
    lens(m,28,0,21,15,GOLD)
    for x in [-60,-54,-48,-42]:
        m.box((x,0,1),(2,17,10),DARK,.35)
    return m


def dish():
    m=Model()
    shell(m,(0,0,0),[(-9,9,9),(-6,19,19),(2,31,31),(10,38,38),(13,38,38)],WHITE,power=1)
    m.loft([[kit.xy(r,TAU*i/40,z) for i in range(40)] for z,r in [(13.4,36),(13.45,31),(13.5,17),(13.6,6)]],
           (.28,.005,.01,.09))
    ring(m,(0,0,14),35,1.8,1.5,RED,'z')
    for z,r,l,c in [(21,2,22,INK),(30,3,9,ALARM),(14,5,4,STEEL)]:
        tube(m,(0,0,z),r,l,c,'z')
    tube(m,(0,0,-15),7,20,STEEL,'z')
    return m


def wheel():
    m=Model()
    for y,r,w,c in [(0,26,13,RED),(-7,27,3,CHROME),(7,27,3,CHROME),
                    (0,17,19,RED),(0,9,22,WHITE),(0,6,24,STEEL)]:
        tube(m,(0,y,0),r,w,c,'y')
    for s in [-1,1]:
        target(m,(0,s*12.1,0),5,'y')
    return m


def fist():
    m=Model()
    # Recessed segmented induction drum.
    ring(m,(0,0,0),25,7,34,WHITE)
    ring(m,(17,0,0),24,5,3,STEEL)
    ring(m,(6,0,0),19,2,19,VIOLET)
    for i in range(16):
        a=i*TAU/16
        tube(m,(8,17*cos(a),17*sin(a)),1,18,INK)
    tube(m,(-6,0,0),20,4,INK)
    lens(m,-4,0,0,12,VIOLET)
    tube(m,(-18,0,0),16,10,DARK)
    for s in [-1,1]:
        m.box((1,s*24,0),(19,3,6),INK,1)
        m.box((1,s*25,0),(15,3,3),VIOLET,.35)
    m.box((0,0,25),(15,4,1),VIOLET,.35)
    return m


def battery():
    m=Model()
    for z,r,h,c in [(-7,5,12,STEEL),(-2,5.4,4,INK),(6,4.2,14,VIOLET),(13,3.9,1.5,EDGE)]:
        tube(m,(0,0,z),r,h,c,'z')
    return m

def plate(dash):
    m=Model()
    c=CYAN if dash else ORANGE
    for z,w,d,r,col in [(0,21,25,8,STEEL),(5,23,26,7,WHITE),(10,20,22,3,INK)]:
        shell(m,(0,0,z),[(-r,w*.84,d*.84),(-r*.5,w,d),(r*.5,w,d),(r,w*.9,d*.9)],col,power=.49,n=24)
    angle = pi/4 if dash else 0
    for a in [angle,angle+pi/2]:
        m.box((0,0,13.5+a*.08),(30,5,1.5),c,.3,a)
    for s in [-1,1]:
        m.box((3,s*24,2),(22,6,9),WHITE,1.6)
        m.box((3,s*25,6),(14,3,2),c,.5)
    return m


def triple():
    m=Model()
    for y,z in [(-10,-6),(10,-6),(0,11)]:
        tube(m,(-2,y,z),12,43,WHITE)
        tube(m,(19,y,z),10,4,STEEL)
        lens(m,21,y,z,9,ORANGE)
        tube(m,(-24,y,z),10,7,INK)
    tube(m,(-29,0,0),15,7,STEEL)
    m.box((0,0,-18),(23,18,5),DARK)
    return m


def piston():
    m=Model()
    tube(m,(0,0,0),7,38,STEEL)
    tube(m,(0,0,0),7.4,26,CYAN)
    for s in [-1,1]:
        tube(m,(16*s,0,0),9.8,9,WHITE)
        tube(m,(12*s,0,0),8.8,2,INK)
    m.box((0,0,-7),(35,5,3),STEEL,.6)
    return m


def guide():
    m=Model()
    m.box((0,0,0),(31,17,17),WHITE,3)
    m.box((0,0,8),(25,14,3),INK,1)
    for x in [-8,-1,6]:
        for s in [-1,1]:
            m.box((x,s*2.8,9.6),(7,2.6,1),GOLD,.26,-s*.85)
    tube(m,(15,0,0),6,4,DARK)
    tube(m,(17,0,0),4,2,GOLD)
    return m


def chassis():
    m=Model()
    for z,r,t,c in [(-24,30,12,DARK),(-18,37,7,CHROME),(-14,35,4,INK),(-10,33,5,RED)]:
        tube(m,(0,0,z),r,t,c,'z')
    shell(m,(0,0,0),[(-50,24,25),(-34,42,41),(20,36,43),(52,24,31),(57,18,26)],WHITE,'x',.56)
    m.box((-8,0,41),(48,13,3),INK,1)
    m.box((-8,0,43),(42,6,2),ALARM,.65)
    for s in [-1,1]:
        tube(m,(-12,s*35,0),14,10,STEEL,'y')
        target(m,(-12,s*40.1,0),11,'y')
    for i in range(5):
        m.box((-50,0,-15+i*7),(4,32,3),DARK,.6)
    return m


def tripod():
    m=Model()
    tube(m,(0,0,0),15,28,INK,'y')
    tube(m,(0,0,0),11,30,STEEL,'y')
    shell(m,(0,0,0),[(-9,10,11),(12,19,18),(49,16,13),(73,10,9)],WHITE,'x',.64)
    tube(m,(71,0,0),13,25,STEEL,'y')
    tube(m,(71,0,0),9,27,DARK,'y')
    return m


def strut():
    m=Model()
    shell(m,(0,0,0),[(0,8,10),(12,14,12),(67,9,8),(77,7,8)],WHITE,'x')
    tube(m,(69,0,0),11,17,INK)
    return m


def shoe():
    m=Model()
    m.box((0,0,0),(40,27,17),STEEL,3)
    m.box((0,0,7),(35,24,13),WHITE,3)
    m.box((20,0,0),(2,18,6),ALARM,.5)
    return m


def mantle():
    m=Model()
    # Heavy test frame. The segmented collar and shoulder bearings share a single breakaway mount.
    shell(m,(0,0,-7),[(-13,10,17),(-3,17,25),(8,19,28),(15,16,23),(18,11,16)],WHITE,power=.62)
    shell(m,(6,0,-4),[(-10,13,21),(-7,14,22),(5,14,21),(10,12,17),(12,9,13)],DARK,power=.65)
    shell(m,(11,0,-2),[(-9,10,14),(-5,12,17),(3,11,20),(8,9,16)],WHITE,power=.62)
    for s in [-1,1]:
        y=s*30
        tube(m,(0,y,0),15,22,INK,'y')
        tube(m,(0,y,0),16.5,13,STEEL,'y')
        shell(m,(0,y,2),[(-10,12,8),(-3,17,12),(9,16,12),(15,13,8),(17,8,6)],WHITE,power=.74)
        tube(m,(0,42*s,2),7,2,INK,'y')
        target(m,(0,s*43.1,2),5.5,'y')
        m.box((2,y,18),(13,3,2),STEEL,.6)
    return m


def yoke():
    m=Model()
    tube(m,(0,0,0),15,95,INK)
    for i in range(-4,5):
        tube(m,(10*i,0,0),17,5,STEEL)
    tube(m,(47,0,0),20,12,CHROME)
    return m


def optic():
    m=Model()
    for x,w,h,c in [(-22,46,54,INK),(-11,43,51,STEEL),(0,40,48,WHITE),(16,35,42,EDGE),(29,32,37,WHITE)]:
        m.box((x,0,0),(29,w,h),c,3)
    lens(m,44,0,0,15,ALARM)
    return m


def glass():
    name='M_AmberPane'
    if lib.does_asset_exist(ROOT+name):
        return lib.load_asset(ROOT+name)
    mat=kit.TOOLS.create_asset(name,ROOT[:-1],u.Material,u.MaterialFactoryNew())
    mat.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('two_sided',True)
    mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
    edit=kit.MEL
    def node(kind,x,y,**props):
        expr=edit.create_material_expression(mat,getattr(u,'MaterialExpression'+kind),x,y)
        for k,v in props.items():
            expr.set_editor_property(k,v)
        return expr
    color=node('VectorParameter',-810,0,parameter_name='Tint',default_value=u.LinearColor(1,.33,.02,1))
    glow=node('ScalarParameter',-810,170,parameter_name='Glow',default_value=.9)
    mul=node('Multiply',-430,0)
    edge=node('Fresnel',-430,300,base_reflect_fraction=.32,exponent=2.2)
    assert edit.connect_material_expressions(color,'',mul,'A')
    assert edit.connect_material_expressions(glow,'',mul,'B')
    assert edit.connect_material_property(mul,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert edit.connect_material_property(edge,'',u.MaterialProperty.MP_OPACITY)
    edit.recompile_material(mat)
    assert lib.save_loaded_asset(mat,False)
    return mat


DUMMY=dict(Helmet=helmet,Pressure=pressure,Nozzle=nozzle,Nose=nose,Spring=spring,
           Frame=lambda:pane(True),Pane=lambda:pane(False),Scope=scope,Dish=dish,
           Wheel=wheel,Fist=fist,Cell=battery,Plus=lambda:plate(False),Cross=lambda:plate(True),
           Triple=triple,Piston=piston,Guide=guide,Mantle=mantle)
ROBOT=dict(Chassis=chassis,Tripod=tripod,Strut=strut,Shoe=shoe,Optic=optic,Yoke=yoke)


def meshes(builders,verify):
    assets={}
    editor=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    assert editor, 'Use -ExecutePythonScript in an editor process to author collision.'
    def collision_count(mesh):
        return editor.get_simple_collision_count(mesh)+editor.get_convex_collision_count(mesh)
    prev=kit.ROOT
    try:
        kit.ROOT=ROOT
        for key,make in builders.items():
            name='SM_Trial'+key
            if verify:
                assert lib.does_asset_exist(ROOT+name),name
                if key=='Pane':
                    assert lib.does_asset_exist(ROOT+'M_AmberPane')
            mat=glass() if key=='Pane' else lib.load_asset(PAINT)
            assert mat
            if not lib.does_asset_exist(ROOT+name):
                make().save(name,mat)
            mesh=lib.load_asset(ROOT+name)
            assert mesh and mesh.get_material(0)==mat,name
            if not verify and not collision_count(mesh):
                shape=dict(Pressure='SPHERE',Helmet='SPHERE',Wheel='NDOP26',Fist='NDOP26').get(key,'BOX')
                assert editor.add_simple_collisions(mesh,getattr(u.ScriptingCollisionShapeType,shape))>=0,name
                assert lib.save_loaded_asset(mesh,False)
            assert collision_count(mesh)>0,name
            assets[u.Name(key)]=mesh
    finally:
        kit.ROOT=prev
    return assets


def build():
    args=u.SystemLibrary.get_command_line()
    verify='-VerifyTrialKits' in args
    assert not u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor()
    dirty={p.get_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    assert not any(p.startswith(ROOT) or p.startswith(BASE) for p in dirty)
    for suffix,builders in [('EnemyCharacter',DUMMY),('RobotMinion',ROBOT)]:
        assets=meshes(builders,verify)
        if '-TrialMeshesOnly' not in args:
            bp=lib.load_asset(BASE+suffix)
            def component():
                return u.get_default_object(bp.generated_class()).get_component_by_class(u.RLEnemyKitComponent)
            rig=component()
            existing=dict(rig.get_editor_property('meshes'))
            def shield():
                obj=u.get_default_object(bp.generated_class())
                return next(c for c in obj.get_components_by_class(u.StaticMeshComponent) if c.get_name()=='ShieldVisual')
            barrier=lib.load_asset('/Game/ReflectionLab/Art/Enemies/ImpactDummy/M_DummyBarrier')
            scanner=suffix=='RobotMinion'
            assert barrier
            if not verify and (existing!=assets or (scanner and shield().get_material(0)!=barrier)):
                assert all(assets.get(k)==v for k,v in existing.items()), 'Keep manually assigned meshes on '+suffix
                if scanner:
                    assert shield().get_material(0).get_name() in ('MI_Projectile_Reflected','M_DummyBarrier')
                bp.modify()
                rig.modify()
                rig.set_editor_property('meshes',assets)
                if scanner:
                    shield().modify()
                    shield().set_material(0,barrier)
                u.BlueprintEditorLibrary.compile_blueprint(bp)
                assert lib.save_loaded_asset(bp,False)
            if scanner:
                assert shield().get_material(0)==barrier
            assert dict(component().get_editor_property('meshes'))==assets,suffix
        print('TRIAL_KIT_OK',suffix,len(assets),'verify',verify)


if __name__=='__main__':
    build()
