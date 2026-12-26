"""Run from UE Python with R01_Explosion open. Updates only the lower Warmup/Pressure joint. Review before saving."""
import unreal as u


def rebuild():
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    if level.is_in_play_in_editor() or editor.get_editor_world().get_path_name() != '/Game/ReflectionLab/Maps/Campaign/Rooms/R01_Explosion.R01_Explosion':
        raise RuntimeError('Open R01_Explosion outside PIE')
    existing = actors.get_all_level_actors()

    def find(label, optional=False):
        matches = [a for a in existing if a.get_actor_label() == label]
        if not matches and optional:
            return None
        if len(matches) != 1:
            raise RuntimeError('Expected one actor: ' + label)
        return matches[0]

    # In the full kit the Pressure rack ends at a second fitting. Keep its far end fixed.
    warm, pressure = [find('R01_Services_' + key + 'Floor-1') for key in ('Warmup', 'Pressure')]
    for a in (warm, pressure):
        if (a.static_mesh_component.static_mesh.get_name() != 'SM_LabServiceVoid'
                or abs(a.get_actor_rotation().yaw + 90) > .01):
            raise RuntimeError('Expected -90 degree service runs')
    start, end = warm.get_actor_location(), pressure.get_actor_location()
    if abs(start.y - end.y - 150) > .1 or abs(start.z - end.z) > .1:
        raise RuntimeError('This fitting needs 150 cm of lateral offset and level runs')

    # The two floor edges define the seam. Preserve the far ends of both original runs.
    def edge(a, sign):
        pos, extent = a.get_actor_bounds(False)
        return pos.x + sign * extent.x

    x = edge(find('WarmupFloor'), 1)
    if abs(x - edge(find('PressureFloor'), -1)) > 1:
        raise RuntimeError('Floor edges must meet')
    y = (start.y + end.y) / 2
    runs = []
    for a, sign in ((warm, -1), (pressure, 1)):
        far = edge(a, sign)
        near = x + sign * 320
        length = (far - near) * sign
        if length < 500:
            raise RuntimeError('Insufficient straight run')
        span = a.static_mesh_component.static_mesh.get_bounds().box_extent.y * 2
        runs.append((a, (near + far) / 2, length / span))

    modules = []
    # Anchor the cap to the deck edges, independently of the recessed pipe rack.
    floors = [find(key + 'Floor') for key in ('Warmup', 'Pressure')]
    bounds = [floor.get_actor_bounds(False) for floor in floors]
    edges = [center.y - extent.y for center, extent in bounds]
    tops = [center.z + extent.z for center, extent in bounds]
    if abs(edges[0] - edges[1] - 150) > .1 or abs(tops[0] - tops[1]) > .1:
        raise RuntimeError('Step150 needs level decks and a 150 cm step')
    for suffix, pos in (
        ('Offset150', u.Vector(x, y, start.z)),
        ('Manifold', u.Vector(x + 226, y, start.z)),
        ('Step150', u.Vector(x, sum(edges) / 2, tops[0])),
    ):
        label = 'R01_Services_WarmupPressure_' + suffix
        mesh = u.load_asset('/Game/ReflectionLab/Art/Environment/TestChamber/SM_LabService' + suffix)
        a = find(label, True)
        if not mesh or (a and a.static_mesh_component.static_mesh != mesh):
            raise RuntimeError('Missing or conflicting service module: ' + label)
        modules.append((a, label, mesh, pos))

    with u.ScopedEditorTransaction('Connect Warmup and Pressure service runs'):
        for a, cx, scale in runs:
            a.modify()
            pos = a.get_actor_location()
            a.set_actor_location(u.Vector(cx, pos.y, pos.z), False, True)
            a.set_actor_scale3d(u.Vector(1, scale, 1))
        for a, label, mesh, pos in modules:
            if not a:
                a = actors.spawn_actor_from_class(u.StaticMeshActor, pos, u.Rotator())
                a.set_actor_label(label)
                a.set_folder_path(warm.get_folder_path())
            a.modify()
            a.set_actor_location_and_rotation(pos, u.Rotator(), False, True)
            a.static_mesh_component.set_static_mesh(mesh)
            a.static_mesh_component.set_collision_profile_name('NoCollision')
            a.static_mesh_component.set_editor_property('generate_overlap_events', False)
            a.set_actor_enable_collision(False)
    u.log('JOINT connected at ' + str((x, y, start.z)))


if __name__ == '__main__':
    rebuild()
