"""Author R04 interlocked crash-test machines. Units cm, X forward, Z up."""
import sys
from math import cos, sin, pi
import unreal as u

folder = u.Paths.convert_relative_path_to_full(u.Paths.project_dir() + 'Scripts/Editor')
if folder not in sys.path:
    sys.path.insert(0, folder)
import BuildR02Hover as kit
from BuildR02Hover import Model, WHITE, EDGE, DARK, INK, STEEL, CHROME
from BuildR03Impact import shell, target

ROOT = '/Game/ReflectionLab/Art/Enemies/Twin04/'
BP = '/Game/ReflectionLab/Gameplay/Enemies/BP_RLCrossReturnBoss'
FIELD = '/Game/ReflectionLab/Art/Enemies/Impact03/M_R03Field'
PAINT = '/Game/ReflectionLab/Art/Enemies/Reflector02/M_R02Shell'
ORANGE = (1, .29, .006, .86)
CYAN = (.005, .88, 1, .78)
GLASS = (.008, .011, .017, 0)
CERAMIC = (.70, .67, .61, 0)
RUBBER = (.025, .028, .034, 0)
IMPACT = ['TwinBody', 'TwinHead', 'TwinLeftArm', 'TwinRightArm', 'TwinRightFore']
lib = u.EditorAssetLibrary


def panel(m, origin, path, color, axis='z', power=.68):
    shell(m, origin, path, color, axis, power)


def bearing(m, origin, r, mark=True):
    x,y,z = origin
    m.disk(origin,r,r*1.7,RUBBER,24,'y')
    for sign in (-1,1):
        for d,rad,col in [(.8,.88,STEEL),(.93,.72,INK),(1,.58,CHROME)]:
            m.disk((x,y+r*d*sign,z),r*rad,r*.16,col,24,'y')
        if mark:
            target(m,(x,y+sign*r*1.09,z),r*.48,'y')


def body(dash):
    m = Model()
    col = CYAN if dash else ORANGE
    w = 24 if dash else 39
    # Torsion column, pelvis and a white segmented breastplate.
    for z,r,h,c in [(-42,15,13,DARK),(-35,14,7,STEEL),(-25,13,21,INK)]:
        m.disk((-9 if dash else 0,0,z),r,h,c)
    for z in range(-36,-19,4):
        m.disk((-9 if dash else 0,0,z),14,1.7,DARK)
    panel(m,(-18 if dash else 0,0,-44),[(-10,10,12),(-8,15,17),(0,17,22),(8,15,18)],CERAMIC)
    panel(m,(0,0,0),[(-24,15,w*.65),(-9,24,w),(8,27,w),(19,22,w*.9)],RUBBER)
    panel(m,(9,0,-4),[(-18,12,w*.5),(-12,18,w*.8),(5,20,w*.94),(14,14,w*.85)],CERAMIC)
    for s in (-1,1):
        panel(m,(10,s*w*.62,0),[(-13,12,w*.22),(-8,17,w*.32),(6,20,w*.34),(12,17,w*.32)],WHITE)
        m.disk((0,s*w,1),15 if not dash else 10,14,STEEL,28,'y')
        m.disk((27,s*w*.64,3),4.1,2,INK,20,'x')
        target(m,(28.1,s*w*.64,3),3.5,'x')
    # The slightly raised black glass and glyph share a plane normal, not a depth.
    w = 25 if dash else 36
    panel(m,(-5,0,0),[(10,25,w*.8),(17,32,w),(21,32,w),(23,30,w-1)],INK,power=.57)
    panel(m,(-5,0,0),[(22,31,w),(24,35,w+2),(30,35,w+2),(33,31,w-1)],WHITE,power=.56)
    panel(m,(-5,0,0),[(32.9,29,w-4),(33.6,28.4,w-4.6)],GLASS,power=.64)
    for s in (-1,1):
        m.box((-34,s*13,15),(7,13,12),STEEL,1)
        for i in range(3):
            m.box((-38,s*13,11+i*3.7),(2,12,1.9),INK,.4)
        m.box((-11,s*(w+1),25),(14,3,2),col,.35)
    return m


def helmet():
    m=Model()
    m.disk((-10,0,-1),11,25,INK,24,'x')
    for j in range(3):
        m.disk((-17+4*j,0,-1),12,1.4,STEEL,24,'x')
    panel(m,(0,0,0),[(-16,5,6),(-11,10,10),(-5,13,12),(6,14,13),(12,11,10),(15,7,7),(16,3,3)],WHITE,power=.94)
    panel(m,(2,0,0),[(-9,9,10),(-5,13.3,12),(3,13.7,13),(4.7,12.7,12.3)],GLASS,power=.88)
    for s in (-1,1):
        m.disk((-3,s*12,0),4,2,STEEL,20,'y')
        m.disk((-3,s*13,0),3,1,INK,16,'y')
    return m


def glyph(c):
    m=Model()
    yaw = pi/4 if c == CYAN else 0
    m.box((0,0,.45),(39,6.8,.9),c,.26,yaw)
    for s in (-1,1):
        m.box((-sin(yaw)*s*11.5,cos(yaw)*s*11.5,.45),(6.8,16.2,.9),c,.25,yaw)
    return m


def link(span,r,thigh=False):
    m=Model()
    bearing(m,(0,0,0),r*.83)
    m.disk((span*.52,0,0),r*.57,span*.96,DARK,24,'x')
    for x in (.17,.84,.91):
        m.disk((span*x,0,0),r*.68,span*.055,STEEL,20,'x')
    panel(m,(0,0,0),[(.13*span,r*.65,r*.7),(.24*span,r*.89,r*.9),(.48*span,r,r),
                      (.73*span,r*.83,r*.8),(.82*span,r*.68,r*.64)],CERAMIC if thigh else WHITE,'x',.82)
    for s in (-1,1):
        m.disk((span*.51,s*r*.98,0),r*.125,1,STEEL,10,'y',.15)
    return m


def shoulder():
    m=Model()
    # A clamped load drum, with an amber light pipe at the outer end.
    for y,r,l,c in [(0,21,24,DARK),(0,22.5,18,CERAMIC)]:
        m.disk((0,y,0),r,l,c,40,'y',1.3)
    for s in (-1,1):
        for y,r,h,c in [(10,23,2,CHROME),(12,21,3,INK),(13,21.3,1.6,ORANGE),(16,22,5,EDGE),
                        (19,18,3,STEEL),(21,14,2,WHITE),(22,8,1.6,INK)]:
            m.disk((0,s*y,0),r,h,c,40,'y')
        target(m,(0,s*22.9,0),6.6,'y')
    return m


def cannon():
    m=Model()
    bearing(m,(0,0,0),14)
    panel(m,(0,0,0),[(0,11,17),(6,17,24),(42,17,26),(54,15,25)],DARK,'x',.54)
    for x,h,c in [(4,14,CERAMIC),(19,11,WHITE),(31,15,WHITE)]:
        panel(m,(0,0,0),[(x,17,25),(x+1,19,27),(x+h-1,19,27),(x+h,17,25)],c,'x',.53)
    panel(m,(0,0,0),[(46,17,25),(48,18,27),(52,18,27),(55,16,25)],EDGE,'x',.58)
    panel(m,(0,0,0),[(54.9,14,24),(55.6,13,23.7)],INK,'x',.58)
    for y in [-16,0,16]:
        m.disk((55.8,y,0),7.75,3,STEEL,32,'x')
        m.disk((57.4,y,0),6.6,1.6,INK,32,'x')
    m.box((21,0,19.6),(36,13,3),STEEL,1)
    m.box((38,0,20.4),(4,11,1.7),ORANGE,.35)
    return m


def lens():
    m=Model()
    m.disk((4.5,0,0),6.2,1.6,ORANGE,28,'x')
    m.disk((5.3,0,0),4.3,1.2,(1,.66,.055,.9),28,'x')
    # Individually sequenced windows remain visible from directly overhead.
    m.box((-6,0,17.8),(7,8,1.7),INK,.5)
    m.box((-6,0,18.9),(5.6,6,1),ORANGE,.35)
    return m

def hand(dash):
    m=Model()
    bearing(m,(0,0,0),6 if dash else 9,False)
    k = .7 if dash else 1.
    panel(m,(0,0,0),[(0,5*k,7*k),(5,8*k,11*k),(14*k,6*k,12*k),(17*k,5*k,10*k)],WHITE,'x')
    for i in (-1,0,1):
        y=i*7*k
        m.disk((19*k,y,0),3.1*k,10*k,RUBBER,12,'x')
        m.disk((24*k,y,0),3.2*k,5.1*k,STEEL,12,'y')
        if dash:
            m.box((30*k,y+i*.9,-1),(13*k,4*k,4*k),INK,.6,i*.19)
        else:
            m.box((24,y,-5),(6,5,12),DARK,1.2)
            m.box((20,y,-11),(10,5,5),INK,1)
    m.box((11*k,-12*k,-4*k),(12*k,6*k,8*k),DARK,.8,-.53)
    return m


def boot(dash):
    m=Model()
    bearing(m,(0,0,0),8 if dash else 12)
    w=9 if dash else 18
    panel(m,(6,0,0),[(-14,22,w-2),(-12,24,w),(-6,23,w),(-4,21,w-1)],RUBBER,power=.53)
    panel(m,(9,0,0),[(-5,19,w-1),(-2,18,w-1),(5,10,w*.75),(7,8,w*.67)],CERAMIC,power=.69)
    m.box((25,0,-5),(11,w,5),STEEL,1.)
    m.box((29,0,-3.4),(5,w*.8,4),CYAN if dash else ORANGE,.45)
    return m


def spring():
    m=Model()
    bearing(m,(0,0,0),8.2)
    m.disk((25,0,0),4,50,CHROME,20,'x')
    for x in [8,40]:
        m.disk((x,0,0),7,11,DARK,20,'x')
        m.disk((x+3,0,0),7.35,2,STEEL,20,'x')
    for i in range(6):
        m.disk((14+i*3.8,0,0),5.7,1.8,CYAN,20,'x',.25)
        m.disk((15.8+i*3.8,0,0),6.2,1.6,STEEL,20,'x',.2)
    return m


def fin():
    m=Model()
    # Long blade-like shoulder shells with a recessed forward running light.
    panel(m,(0,0,0),[(-34,2,3),(-25,7,6),(-6,10,8),(22,10,8.5),(44,7,6.2),(65,3,4)],WHITE,'x',.55)
    m.box((27,0,-7),(56,9,5),DARK,1.5)
    for a,b,c in [(24,52,STEEL),(26,50,CYAN)]:
        z=0 if c==STEEL else .4
        m.loft([[(x,y,h+z) for y,h in [(-2.6,top-1),(2.6,top-1),(2.6,top),(-2.6,top)]]
                for x,top in [(a,10.2),(44,7.6),(b,6.1)]],c)
    return m


def strip():
    m=Model()
    m.box((0,0,0),(9,5,4),INK,.7)
    m.box((-3,0,2),(5,3.8,2.4),CYAN,.45)
    return m


def coupler():
    m=Model()
    m.band(87,94,0,3,(1,1,1,.95),pi/2,pi*1.5,60,.6)
    for i in range(16):
        m.band(78,83,0,2,(1,1,1,.5),pi/2+i*pi/16,pi/2+(i+.7)*pi/16,6,.3)
    return m


def generate(verify):
    builders = dict(GunBody=lambda:body(False), DashBody=lambda:body(True), Helmet=helmet,
        Plus=lambda:glyph(ORANGE), Cross=lambda:glyph(CYAN), Shoulder=shoulder, Fin=fin,
        GunArm=lambda:link(37,16), GunFore=lambda:link(38,14), Fist=lambda:hand(False),
        Cannon=cannon, Lens=lens, GunThigh=lambda:link(40,19,True), GunShin=lambda:link(40,16),
        Boot=lambda:boot(False), DashArm=lambda:link(37,9), DashFore=lambda:link(36,8),
        Palm=lambda:hand(True), DashThigh=lambda:link(50,13,True), Spring=spring, Toe=lambda:boot(True),
        Strip=strip, Dock=coupler)
    mat = lib.load_asset(PAINT)
    assert mat
    old_root = kit.ROOT
    meshes = {}
    try:
        kit.ROOT = ROOT
        for key, make in builders.items():
            name = 'SM_R04'+key
            if not lib.does_asset_exist(ROOT+name):
                assert not verify, name
                make().save(name, mat)
            mesh = lib.load_asset(ROOT+name)
            assert mesh and mesh.get_material(0) == mat, name
            meshes[u.Name(key)] = mesh
    finally:
        kit.ROOT = old_root
    return meshes


def bind(verify=False):
    assert not u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor()
    dirty = {p.get_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    assert BP not in dirty and not any(p.startswith(ROOT) for p in dirty)
    assets = generate(verify)
    field = lib.load_asset(FIELD)
    bp = lib.load_asset(BP)
    assert field and bp

    def templates():
        actor = u.get_default_object(bp.generated_class())
        visual = next(c for c in actor.get_components_by_class(u.StaticMeshComponent) if c.get_name()=='ShieldVisual')
        return actor.get_component_by_class(u.RLTwinReactorComponent), visual, actor.get_component_by_class(u.RLEnemyFeedbackComponent)

    rig, shield, fx = templates()
    surfaces = list(map(u.Name, IMPACT))
    if not verify:
        assert dict(rig.get_editor_property('meshes')) in ({}, assets)
        assert list(fx.get_editor_property('impact_surfaces')) in ([], surfaces)
        assert shield.get_material(0).get_name() in ('MI_Projectile_Reflected','M_R03Field')
        if dict(rig.get_editor_property('meshes')) != assets or shield.get_material(0)!=field or list(fx.get_editor_property('impact_surfaces'))!=surfaces:
            for obj in (bp, rig, shield, fx):
                obj.modify()
            rig.set_editor_property('meshes', assets)
            fx.set_editor_property('impact_surfaces', IMPACT)
            shield.set_material(0, field)
            u.BlueprintEditorLibrary.compile_blueprint(bp)
            assert lib.save_loaded_asset(bp, False)
            rig, shield, fx = templates()
    assert dict(rig.get_editor_property('meshes')) == assets
    assert shield.get_material(0) == field
    assert list(fx.get_editor_property('impact_surfaces')) == surfaces
    print('TWIN_RIG_VERIFIED',len(assets),shield.get_material(0).get_name(),len(surfaces))


if __name__=='__main__':
    bind('-VerifyTwinReactor' in u.SystemLibrary.get_command_line())
