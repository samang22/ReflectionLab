"""One-time expansion of the four authored campaign routes (UE 5.9).
Defaults to validation. Pass -RLExpandTrials to author in a clean offline editor.
Re-running skips completed levels, and rejects partial or unexpected layouts.
"""
import unreal as u

LEVELS = u.get_editor_subsystem(u.LevelEditorSubsystem)
ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
EDITOR = u.get_editor_subsystem(u.UnrealEditorSubsystem)
MAPS = '/Game/ReflectionLab/Maps/Campaign/Rooms/'
RUN = '/Game/ReflectionLab/Data/Difficulty/DA_LinearRun'
SOCKET = '/Game/ReflectionLab/Art/Environment/FixedTurrets/SM_F04Socket'
ROUTES = [
    # level, old last room, new room, width, exit X, center Y, previous count, wave ids
    ('R01_Explosion', 'Approach', 'BlastStorage', 3464.823, -2500, 0, 3, ['BlastStorage', 'BlastSurge']),
    ('R02_Reflection', 'BankCrossfire', 'BankControl', 2911.442, -2160, -770, 2, ['BankControl', 'BankControlFinal']),
    ('R03_OverloadRally', 'RallyPressure', 'RallyReactor', 2600, -1660, 0, 3, ['RallyReactor']),
    ('R04_TwinCores', 'TwinPressure', 'TwinSync', 3000, -2860, 0, 3, ['TwinSync', 'TwinSyncFinal']),
]
WRITE = '-RLExpandTrials' in u.SystemLibrary.get_command_line()
V = u.Vector


def dirty():
    return {p.get_name() for p in (u.EditorLoadingAndSavingUtils.get_dirty_content_packages()
            + u.EditorLoadingAndSavingUtils.get_dirty_map_packages())}


def label(a):
    return a.get_actor_label()


def tags(a):
    return list(map(str, a.get_editor_property('tags')))


def tagged(items, name):
    return [a for a in items if name in tags(a)]


def one(items, name):
    hits = tagged(items, name)
    assert len(hits) == 1, (name, len(hits))
    return hits[0]


def shift(a, dx):
    p = a.get_actor_location()
    a.modify()
    a.set_actor_location(V(p.x + dx, p.y, p.z), False, True)
    assert abs(a.get_actor_location().x - p.x - dx) < .2, label(a)


def setup(a, name, group, new_tags):
    assert a, name
    a.set_actor_label(name)
    a.set_folder_path('Trials/' + group)
    a.set_editor_property('tags', new_tags)
    return a


def copy_at(template, name, room, new_tags, pos=None):
    a = ACTORS.duplicate_actor(template)
    assert a, name
    if a.get_attach_parent_actor():
        keep = u.DetachmentRule.KEEP_WORLD
        a.detach_from_actor(keep, keep, keep)
    a.set_actor_location(pos or template.get_actor_location(), False, True)
    return setup(a, name, room, new_tags)


def point(name, room, pos, new_tags, yaw=0):
    return setup(ACTORS.spawn_actor_from_class(u.TargetPoint, pos, u.Rotator(yaw=yaw)), name, room, new_tags)


def formation(prefix, alias, center, units):
    for index, (x, y, *roles) in enumerate(units, 1):
        suffix = roles.pop(0) if roles and roles[0].startswith('Cross') else 'EnemySpawn'
        point(f'{alias}_{index:02}_{suffix}', prefix, center + V(x, y, 96),
              [alias + suffix] + ['RL.' + role for role in roles], 180)


def populate(n, prefix, center, by):
    def wave(formation_index, layout):
        formation(prefix, ROUTES[n-1][-1][formation_index], center, layout)

    if n == 1:
        for i, (x, y) in enumerate([(-710, 0), (-200, -350), (-200, 350), (355, -650),
                                     (355, 650), (905, -350), (905, 350)], 1):
            a = setup(ACTORS.spawn_actor_from_class(u.RLEnergyCanister, center + V(x, y, 0)),
                      f'BlastCell_{i:02}', prefix, [prefix + 'Canister'])
            for key, path in [('housing_mesh', SOCKET),
                              ('energy_material', '/Game/ReflectionLab/Art/Materials/Projectiles/M_MasterProjectile'),
                              ('discharge_sound', '/Game/ReflectionLab/Audio/SFX/Combat/Explosion/SFX_ExplosiveDetonation')]:
                asset = u.load_asset(path)
                assert asset, path
                a.set_editor_property(key, asset)
        # The original breach turret already fires reflected-bomb ammunition toward -X.
        copy_at(by['BreachBombTurret'], 'BlastStorageTurret', prefix, [prefix + 'Turret'], center + V(1440, 0, 0))
        wave(0, [(-530,-670), (-530,670), (50,-585), (50,585), (700,-690,'Bomber'),
                 (700,690,'Bomber'), (1140,-160), (1140,160)])
        wave(1, [(-820,-720,'Bomber'), (-820,720,'Bomber'), (-75,-715), (-75,715),
                 (600,-820,'Ring'), (600,820), (1140,-460,'Charger'), (1140,460,'Charger'),
                 (-980,-420,'Reinforce'), (-980,420,'Reinforce'), (960,-790,'Bomber','Reinforce'),
                 (960,790,'Charger','Reinforce')])
    elif n == 2:
        for j, direction in enumerate(['West', 'North', 'East', 'South'], 5):
            copy_at(by['ApproachBankShotMirror' + str(j)], prefix + direction, prefix,
                    [prefix + 'PossessionMirror', 'RL.CrossTarget', 'RL.ControlTarget', 'RL.Control' + direction])
        wave(0, [(-310,840,'ControlNorth'), (310,-840,'ControlSouth'), (-490,410,'FixedGuard'),
                 (490,-410,'FixedGuard'), (780,450), (-760,-420), (875,-310,'BankSniper'), (0,215)])
        wave(1, [(-525,450,'FixedGuard'), (525,-450,'FixedGuard'), (545,505,'FixedGuard'),
                 (-545,-505,'FixedGuard'), (50,1030,'BankSniper'), (-50,-1030,'BankSniper'),
                 (950,0), (300,0), (-850,-340,'BankReserve1'), (850,340,'BankReserve1'),
                 (0,740,'BankReserve1','FixedGuard'), (0,-740,'BankReserve1','BankSniper')])
    elif n == 3:
        wave(0, [(575,0), (-785,-430), (-785,430), (-400,-710), (-400,710), (0,-625),
                 (0,625), (535,-675), (535,675), (930,-305), (930,305)])
        # Recessed emitter at the center, no collision or obstruction of the rally lane.
        disc = setup(ACTORS.spawn_actor_from_class(u.StaticMeshActor, center), 'ReactorSocket', prefix, [])
        mesh = disc.static_mesh_component
        mesh.set_static_mesh(u.load_asset(SOCKET))
        mesh.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        bounds = mesh.static_mesh.get_bounding_box()
        diameter = max(bounds.max.x-bounds.min.x, bounds.max.y-bounds.min.y)
        disc.set_actor_scale3d(V(410/diameter, 410/diameter, .12))
        disc.set_actor_location(center + V(0, 0, 2 - bounds.max.z*.12), False, True)
    else:
        wave(0, [(-460,-470,'CrossReceiver'), (460,470,'CrossSource'), (-370,-1140), (370,1140),
                 (970,-300), (-970,300)])
        wave(1, [(0,-795,'CrossReceiver'), (0,795,'CrossSource'), (-460,-525), (460,-525),
                 (-460,525), (460,525), (1080,-315), (1080,315)])

def extend(n, route, items):
    _, prev, new, width, end, y, _, _ = route
    start, center = end - width, V(end - width/2, y, 0)
    by = {label(a): a for a in items}
    exit_door = one(items, prev + 'ExitDoor')
    assert abs(exit_door.get_actor_location().x - end) < .5
    assert abs(one(items, prev + 'Bounds').get_actor_location().x - center.x) < .5
    # Retain the original gate with its frame. Its former position becomes the new boss-side exit.
    door = copy_at(exit_door, new+'ExitDoor', new, [new+'ExitDoor'])
    keep = u.AttachmentRule.KEEP_WORLD
    for i, child in enumerate(a for a in items if a.get_attach_parent_actor() == exit_door):
        part = copy_at(child, new+'Frame'+str(i), new, [])
        part.attach_to_actor(door, '', keep, keep, keep, False)
    for suffix in ['Bounds', 'CameraBounds', 'CombatCameraFrame', 'Entry']:
        if not tagged(items, prev+suffix) and suffix == 'CombatCameraFrame':
            continue
        a = copy_at(one(items, prev+suffix), new+suffix, new, [new+suffix])
        if suffix == 'Entry':
            a.set_actor_location(V(start+210, y, 98), False, True)
    point(new+'PlayerSpawn', new, V(start+330, y, 96), [new+'PlayerSpawn'])
    for old in [[], ['Pressure'], ['BankCrossfire'], ['RallyPressure'], ['TwinPressure']][n]:
        loc = one(items, old+'Entry').get_actor_location()
        point(old+'PlayerSpawn', old, V(loc.x+130-width,y,96), [old+'PlayerSpawn'])
    populate(n, new, center, by)

    floor = ['', 'ApproachFloor', 'CrossfireRoomFloor', 'RallyPressureFloor', 'TwinPressureFloor'][n]
    trial = ['', 'Trial_Fracture_', 'Trial_Prism_', 'Trial_Relay_', 'TwinPressurePanel_'][n]
    owned = ['','R01_Services_ApproachFloor','R02_Services_CrossfireRoomFloor',
             'R03_Services_ApproachFloor','R04_Services_ApproachFloor'][n]
    join = ['', 'Join2_', 'Join1_', 'Join0_', 'Join0_'][n]
    for a in items:
        x, key = a.get_actor_location().x, label(a)
        if x > end+.5 or a.get_attach_parent_actor():
            continue
        if isinstance(a, u.NavMeshBoundsVolume):
            _, half = a.get_actor_bounds(False, False)
            size = a.get_actor_scale3d()
            a.set_actor_scale3d(V(size.x*(1+width/(2*half.x)),size.y,size.z))
            shift(a, -width/2)
            continue
        if key.startswith(('RL_Service_'+join, 'EntranceDoor_')):
            continue
        if key.startswith(owned) and n in (3,4):
            # Continuous service runs cover both of the old rooms.
            _, half = a.get_actor_bounds(False, False)
            size = a.get_actor_scale3d()
            a.set_actor_scale3d(V(size.x,size.y*(1+width/(2*half.x)),size.z))
            shift(a, -width/2)
            continue
        duplicate = key == floor or key.startswith(owned) or key.endswith('ApproachExitDoorLamp')
        if key.startswith(trial):
            duplicate = x > start+1 and key not in ('Trial_Fracture_Panel_38','Trial_Fracture_Panel_39')
        if key.startswith('RL_Service_') and (abs(x-end)<1 or (n == 4 and x > start+1)):
            duplicate = True
        if '_Optics_' in key and x > start+1 and ('Floor_' in key):
            duplicate = True
        if n == 4 and key.startswith(('TwinPressure_', 'TwinPressureRelay_')):
            light_tag = 'TwinSyncFinalLight' if key.startswith('TwinPressureRelay_') else 'TwinSyncLight'
            copy_at(a, new+'_'+key, new, ['RL.TwinBayLight', light_tag] if tags(a) else [])
        elif duplicate:
            copy_at(a, new+'_'+key, new, [])
        shift(a, -width)
    # The trial floor is shared across the seam, with only one pair of jambs and side panels.
    assert abs(one(items, prev+'ExitDoor').get_actor_location().x-start)<.5


def verify(n, route, items):
    _, prev, new, width, end, y, _, names = route
    for suffix in ['Bounds','CameraBounds','Entry','ExitDoor','PlayerSpawn']:
        a = one(items, new+suffix)
        assert end-width < a.get_actor_location().x <= end+.5
    assert abs(one(items,prev+'ExitDoor').get_actor_location().x-(end-width))<.5
    for alias in names:
        spawns = tagged(items, alias+'EnemySpawn')
        if n==4:
            spawns += [one(items,alias+suffix) for suffix in ['CrossSource','CrossReceiver']]
        assert len(spawns) >= 2
        for a in spawns:
            assert end-width < a.get_actor_location().x < end
    if n == 1:
        cells = tagged(items, new+'Canister')
        assert len(cells)==7 and one(items, new+'Turret')
        for a in cells:
            assert all(a.get_editor_property(k) for k in ('housing_mesh','energy_material','discharge_sound'))
    if n == 2:
        panels = tagged(items, 'RL.ControlTarget')
        assert len(panels) == 4
        guards = tagged(tagged(items, new+'EnemySpawn'), 'RL.FixedGuard')
        for side in ['RL.ControlNorth', 'RL.ControlSouth']:
            location = one(panels, side).get_actor_location()
            assert any((guard.get_actor_location()-location).length()<900 for guard in guards), side
    u.log(f'RL_EXPANSION room verified {n} {new}')


def main():
    assert not LEVELS.is_in_play_in_editor() and not dirty(), dirty()
    assert u.SystemLibrary.get_engine_version().startswith('5.9.')
    assert u.Paths.get_project_file_path().endswith('ReflectionLab.uproject')
    da = u.load_asset(RUN)
    rounds = list(da.get_editor_property('rounds'))
    modified = False
    for n, route in enumerate(ROUTES,1):
        level, prev, new, width, end, y, count, names = route
        row = next(r for r in rounds if r.get_editor_property('room_level').get_name() == level)
        extra = list(row.get_editor_property('additional_chamber_approaches'))
        assert len(extra)+1 in (count,count+len(names))
        if len(extra)+1 == count:
            assert WRITE
            template = extra[0] if n in (3,4) else extra[-1]
            for alias in names:
                stage = u.RLChamberApproachDefinition()
                stage.import_text(template.export_text())
                stage.set_editor_property('room_tag_prefix', new)
                stage.set_editor_property('spawn_tag_prefix', alias if alias!=new else 'None')
                text = u.TextLibrary.text_from_string_table
                stage.set_editor_property('briefing', text('RLContent','Briefing.'+alias))
                wave = stage.get_editor_property('wave')
                wave.set_editor_property('display_name', text('RLContent','Wave.'+alias))
                wave.set_editor_property('wave_name', alias)
                stage.set_editor_property('wave', wave)
                extra.append(stage)
            row.set_editor_property('additional_chamber_approaches', extra)
            modified = True
        for stage, alias in zip(extra[count-1:], names):
            assert str(stage.get_editor_property('room_tag_prefix')) == new
            assert str(stage.get_editor_property('spawn_tag_prefix')) == (alias if alias!=new else 'None')
            assert str(stage.get_editor_property('wave').get_editor_property('wave_name'))==alias
            assert 'LOCTABLE("RLContent", "Wave.'+alias+'")' in stage.export_text(), alias
        assert not u.EditorLoadingAndSavingUtils.get_dirty_map_packages()
        assert LEVELS.load_level(MAPS+level)
        assert EDITOR.get_editor_world().get_name()==level
        items = list(ACTORS.get_all_level_actors())
        if not tagged(items,new+'Bounds'):
            assert WRITE
            extend(n,route,items)
            verify(n,route,list(ACTORS.get_all_level_actors()))
            assert LEVELS.save_current_level()
        else:
            verify(n,route,items)
    if modified:
        da.set_editor_property('rounds',rounds)
        assert u.EditorAssetLibrary.save_loaded_asset(da,only_if_is_dirty=False)
    u.log('RL_EXPANSION COMPLETE')


if __name__ == '__main__':
    main()
