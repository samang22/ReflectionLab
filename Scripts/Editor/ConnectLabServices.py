"""Service layout in level-local centimetres. Run rebuild() in the open UE level.
The same specifications drive the Blender fittings and editor placement.
"""
ROOMS = ['T00_Orientation','R01_Explosion','R02_Reflection','R03_OverloadRally','R04_TwinCores','R05_RobotBoss']
BRIDGES = ['C01_02_Reflection','C02_03_OverloadRally','C03_04_TwinCores','C04_05_Robot']
# X limits, deck Y centre and half-width, existing rack key. Boss wings share one trunk.
RUNS = [
    [(-12850,-10470,0,920,''),(-9960,-8080,0,740,''),(-7550,-5550,0,800,''),
     (-5020,-3060,0,770,''),(-2530,-830,0,630,''),(-430,430,0,440,'')],
    [(-10914.823,-8664.823,0,1180,'WarmupFloor'),(-8664.823,-5964.823,0,1330,'PressureFloor'),
     (-5964.823,-2500,0,1583.92,'ApproachFloor'),(-1650,1600,0,950,'Floor_1')],
    [(-9763,-6031,-770,1495,'Gallery'),(-5071,-2160,-770,1495,'CrossfireRoomFloor'),
     (-1650,1710,0,1450,'Floor_1')],
    [(-6860,-1660,0,1000,'ApproachFloor'),(-1150,1150,0,760,'Floor_1')],
    # R04 uses the door planes and a straight service trunk outside both shaped decks.
    [(-8410,-2860,0,1800,'ApproachFloor'),(-2350,2180,0,1750,'Floor_1')],
    [(-7660,-2860,0,1950,'ApproachFloor'),(-2350,2180,0,1750,'Floor_1')],
]
# Local Y of the corridor's last door relative to the next room's entrance.
ENTRY_SHIFT = [380,-350,0,0]
TRIM = 210
ROOT = '/Game/ReflectionLab/Art/Environment/TestChamber/SM_Lab'
def route(n, i, side):
    lo,hi,cy,h,key = RUNS[n][i]
    left = TRIM if i or n>1 else 0
    right = TRIM if i+1<len(RUNS[n]) or 0<n<5 else 0
    if n==1:
        if i==0: right=320
        if i==1: left,right=320,400
        if i==2: left=400
    return lo+left,hi-right,cy+side*(h+550)

def joins(name):
    for side in (-1,1):
        if name in BRIDGES:
            n=BRIDGES.index(name)+1
            a=route(n,len(RUNS[n])-1,side)
            b=route(n+1,0,side)
            yield side,0,a[1],a[2],RUNS[n][-1][1]+1320+TRIM-(20 if n==1 else 0),b[2]+ENTRY_SHIFT[n-1]
        else:
            n=ROOMS.index(name)
            for i in range(len(RUNS[n])-1):
                a,b=route(n,i,side),route(n,i+1,side)
                yield side,i,a[1],a[2],b[0],b[2]

def profile(a,y,b,z):
    return (round(b-a),round(abs(z-y)))

def fitting(width,delta):
    return 'ServiceLink%dD%d' % (width,delta)

def plan(name):
    # name, mesh, X, Y, Z, yaw, scale, existing rack
    def module(label,mesh,x,y,z=-22,yaw=0,scale=(1,1,1),reuse=False):
        return (label if reuse else 'RL_Service_'+label,mesh,x,y,z,yaw,scale,reuse)

    for side,i,a,y,b,z in joins(name):
        tag='Join%d_%s'%(i,'S' if side<0 else 'N')
        mirror=-side
        sign=1 if (z-y)*mirror<=0 else -1
        if name==ROOMS[1] and i==0:
            if side<0: continue  # original approved assembly
            mesh='ServiceOffset150'
        else:
            mesh=fitting(*profile(a,y,b,z))
        yield module(tag,mesh,(a+b)/2,(y+z)/2,scale=(sign,mirror,1))
        yield module(tag+'_Box','ServiceManifold', (b-96 if sign==1 else a+96),
                     (z if sign==1 else y)+75*mirror,scale=(sign,mirror,1))
    # One recessed steel frame per corridor. The floor itself conceals its centre.
    if name in BRIDGES:
        n=BRIDGES.index(name)+1
        left=RUNS[n][-1][1]
        right=left+1320-(20 if n==1 else 0)
        y0,h0=RUNS[n][-1][2:4]
        y1,h1=RUNS[n+1][0][2:4]
        y1+=ENTRY_SHIFT[n-1]
        low,high=min(y0-h0,y1-h1),max(y0+h0,y1+h1)
        for side in (-1,1):
            mid=(low+high)/2
            yield module('Frame'+str(side),'ServiceUnderframe',(left+right)/2,
                         mid+side*((high-low)/4+35),-165,scale=((right-left)/500,(high-low)/1000+.14,1))
        return
    n=ROOMS.index(name)
    prefix=name[:3]+'_Services_'
    if n==4:
        # Recess the support grid under the cutaway corners and the transfer corridor.
        lo,hi,_,h,_=RUNS[n][0]
        for side in (-1,1):
            for i in range(8):
                for j in range(3):
                    if (j==0 and i in (1,4,5,6)) or (j==1 and i in (1,5)):
                        continue  # completely covered by the paired deck or the central cross
                    # Tuck the lowered outer truss behind the pipe rack even under perspective.
                    depth=h/3+(430 if j==2 else 0)
                    yield module('TwinDeck%d_%d_%d'%(side,i,j),'ServiceUnderframe',
                                 lo+(i+.5)*(hi-lo)/8,side*(j*h/3+depth/2),-172,
                                 scale=((hi-lo)/4000,depth/500,1))
            for x,h,label,direction in [(-6810,1400,'Pair',1),(-4860,1500,'Cross',-1)]:
                yield module('TwinPier'+label+str(side),'ServicePier',x,side*h,0,scale=(direction,-side,1))
    for i,(a,b) in enumerate(zip(RUNS[n],RUNS[n][1:])):
        width=b[0]-a[1]
        if width<50:continue
        for side in (-1,1):
            edge=max(a[3]+side*a[2],b[3]+side*b[2])
            inside=side*(a[2]+b[2])/2
            yield module('Frame%d_%d'%(i,side),'ServiceUnderframe',(a[1]+b[0])/2,
                         side*((edge+inside)/2+35),-165,scale=(width/500,(edge-inside+70)/500,1))
    if n>=2:
        for i,(x1,x2,inner) in enumerate({
            2:[(-1650,-1400,1040),(1400,1710,1040)],
            3:[(-1150,-760,380),(760,1150,380)],
            4:[(-2350,-1550,1050),(1400,2180,1280)],
            5:[(-2350,-1550,1050),(1400,2180,1280)]}[n]):
            outer=RUNS[n][-1][3]
            for side in (-1,1):
                yield module('WingFrame%d_%d'%(i,side),'ServiceUnderframe',(x1+x2)/2,
                             side*(outer+inner)/2,-170,scale=((x2-x1)/500,(outer-inner+150)/500,1))
    for side in (-1,1):
        s='S' if side<0 else 'N'
        for i,(lo,hi,cy,h,key) in enumerate(RUNS[n]):
            a,b,y=route(n,i,side)
            label=prefix+key+str(side) if key else 'Run%d_'%i+s
            if key=='Gallery':label='R02_ServiceGallery_'+('2' if side<0 else '1')
            if not (n==1 and i==0 and side<0):
                yield module(label,'ServiceVoid',(a+b)/2,y,-22,90*side,(1,(b-a)/3686,1),bool(key))
            # Raised saddle over a closed corner, never across the corridor opening.
            for direction,x in ((-1,lo),(1,hi)):
                if n==1 and ((i==0 and direction>0) or (i==1 and direction<0)):continue
                wall=h
                if n==4 and i==0:
                    x,wall=(-8110,1400) if direction<0 else (-3860,1500)
                if key=='Floor_1' and n>=2:
                    wall={2:(1040,1040),3:(380,380),4:(1050,1280),5:(1050,1280)}[n][direction>0]
                if key in ('Gallery','CrossfireRoomFloor'):
                    wall=1510
                if n==2 and i==0 and direction<0:x=-9743
                if n==2 and i==2 and side<0:
                    # Only 35 cm separate the outer wall from the door jamb.
                    continue
                yield module('Pier%d_%s_%d'%(i,s,direction),'ServicePier',x,cy+side*wall,0,
                             scale=(direction,-side,0.93 if not n else 1))
        if n==1:
            if side>0:yield module('WarmupCap','ServiceStep150',-8664.823,1255,0,scale=(1,-1,1))
            # A through-wall already spans this step. Fit the saddle over its middle.
            yield module('BreachCap'+s,'ServicePier',-5964.823,1457*side,0,scale=(1,-side,1))
        if n>=2:
            left,right={2:(-1400,1400),3:(-760,760),4:(-1550,1400),5:(-1550,1400)}[n]
            for j,x in enumerate((left,right)):
                yield module('BossWing%d_'%j+s,'ServicePier',x,RUNS[n][-1][3]*side,0,scale=(1,-side,1))
    # Turn the longitudinal pipes into the transverse run at each closed end.
    for direction in (-1,1):
        if n and not ((n==1 and direction<0) or (n==5 and direction>0)):continue
        lo,hi,cy,h,key=RUNS[n][0 if direction<0 else -1]
        x=lo if direction<0 else hi
        label=prefix+('WarmupFloorIn' if direction<0 else 'End') if n else 'End%d'%direction
        yield module(label,'ServiceVoid',x+direction*550,cy,-22,0 if direction<0 else 180,(1,2*h/3686,1),bool(n))
        for side in (-1,1):
            yield module('Bend%d_%d'%(direction,side),'ServiceElbow',x,cy+side*h,scale=(-direction,-side,1))
    if n>=2:
        # Keep the transverse rack under the connector as a lower service tier.
        label='R02_ServiceGallery_0' if n==2 else prefix+'ApproachFloorIn'
        lo,_,cy,h,_=RUNS[n][0]
        yield module(label,'ServiceVoid',lo-550,cy,-745,0,(1,2*h/3686,1),True)

def rebuild():
    import unreal as u
    editor=u.get_editor_subsystem(u.UnrealEditorSubsystem)
    level=u.get_editor_subsystem(u.LevelEditorSubsystem)
    actors=u.get_editor_subsystem(u.EditorActorSubsystem)
    name=editor.get_editor_world().get_name()
    if level.is_in_play_in_editor() or name not in ROOMS+BRIDGES:
        raise RuntimeError('Open a campaign level outside PIE')
    existing={}
    for a in actors.get_all_level_actors():
        existing.setdefault(a.get_actor_label(),[]).append(a)
    items=[]
    for label,mesh,x,y,z,yaw,scale,reuse in plan(name):
        matches=existing.get(label,[])
        sm=u.load_asset(ROOT+mesh)
        if not sm or len(matches)>1 or (reuse and not matches):
            raise RuntimeError('Missing mesh or ambiguous actor: '+label)
        a=matches[0] if matches else None
        if a and (not isinstance(a,u.StaticMeshActor) or a.static_mesh_component.static_mesh!=sm or a.get_actor_enable_collision()):
            raise RuntimeError('Unexpected service actor: '+label)
        if mesh=='ServiceVoid':
            scale=(1,scale[1]*3686/(2*sm.get_bounds().box_extent.y),1)
        items.append((label,sm,a,u.Vector(x,y,z),u.Rotator(yaw=yaw),u.Vector(*scale)))
    with u.ScopedEditorTransaction('Connect laboratory service racks'):
        for label,sm,a,pos,rot,scale in items:
            if not a:
                a=actors.spawn_actor_from_class(u.StaticMeshActor,pos,rot)
                a.set_actor_label(label)
                a.set_folder_path(name+'/Architecture/Services')
                a.static_mesh_component.set_static_mesh(sm)
                a.static_mesh_component.set_collision_profile_name('NoCollision')
                a.static_mesh_component.set_editor_property('generate_overlap_events',False)
                a.set_actor_enable_collision(False)
            a.modify()
            a.set_actor_location_and_rotation(pos,rot,False,True)
            a.set_actor_scale3d(scale)
    u.log('JOINT placed '+name+' '+str(len(items)))

if __name__=='__main__':
    rebuild()
