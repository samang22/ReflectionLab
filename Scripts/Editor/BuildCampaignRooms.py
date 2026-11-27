"""Build the initial campaign blockouts with Unreal Editor Python.

Existing maps are kept so this script can finish an interrupted generation or
wire the campaign asset again without overwriting level design work.
"""
import unreal


ROOT = "/Game/ReflectionLab/Maps/Campaign"
MAIN = "/Game/ReflectionLab/Maps/Main"
RUN = "/Game/ReflectionLab/Data/Difficulty/DA_LinearRun"
MATERIALS = "/Game/ReflectionLab/Art/Materials/World/"
DOOR_HALF_WIDTH = 235
WALL_THICKNESS = 44
CORRIDOR_LENGTH = 1320

# Contiguous floor sections in local X. Their Y limits also define the perimeter.
ROOMS = [
    ("R02_Explosion", [(-1650, -900, -950, 950), (-900, 950, -1550, 1550),
                      (950, 1600, -1100, 1100)], 2950,
     (-1100, 0), (920, 0), [(795, -175), (795, 175)]),
    ("R03_Cover", [(-1850, -1000, -950, 1050), (-1000, 900, -1200, 1200),
                  (900, 1900, -1050, 1050)], 3100,
     (-1220, 0), (1080, -380), [(-550, 380), (1000, 400)]),
    ("R04_Reflection", [(-1650, -1400, -1040, 1040), (-1400, 1400, -1450, 1450),
                       (1400, 1710, -1040, 1040)], 3950,
     (-970, 0), (910, -280), []),
    ("R05_Rhythm", [(-1150, -760, -380, 380), (-760, 760, -760, 760),
                   (760, 1150, -380, 380)], 2350,
     (-520, 0), (610, 0), []),
    ("R06_Final", [(-2350, -1550, -1050, 1050), (-1550, 1400, -1750, 1750),
                  (1400, 2180, -1280, 1280)], 3750,
     (-1390, 0), (350, 0), []),
]
CORRIDOR_OFFSETS = [-420, -420, 420, 0]

levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assets = unreal.EditorAssetLibrary
cube = unreal.load_asset("/Engine/BasicShapes/Cube")
floor = unreal.load_asset(MATERIALS + "M_LabFloorPanels")
wall = unreal.load_asset(MATERIALS + "M_LabWallPanels")
cyan = unreal.load_asset(MATERIALS + "M_LabGuideCyan")
mirror_class = unreal.load_class(None, "/Script/ReflectionLab.RLProjectileMirrorWall")


def spawn(actor_class, label, position, rotation=None, tags=()):
    actor = actors.spawn_actor_from_class(actor_class, unreal.Vector(*position),
                                          rotation or unreal.Rotator())
    if not actor:
        raise RuntimeError("Could not place " + label)
    actor.set_actor_label(label)
    actor.set_editor_property("tags", list(tags))
    return actor


def box(label, position, size, material=wall, block=True, yaw=0, tags=()):
    actor = spawn(unreal.StaticMeshActor, label, position, unreal.Rotator(yaw=yaw), tags)
    mesh = actor.static_mesh_component
    mesh.set_static_mesh(cube)
    mesh.set_material(0, material)
    mesh.set_collision_profile_name("BlockAll" if block else "NoCollision")
    actor.set_actor_scale3d(unreal.Vector(*(value / 100 for value in size)))
    return actor


def marker(tag, x, y=0, z=0, label=None, yaw=0):
    return spawn(unreal.TargetPoint, label or tag, (x, y, z), unreal.Rotator(yaw=yaw), (tag,))


def ground(label, left, right, bottom, top):
    box(label, ((left + right) / 2, (bottom + top) / 2, -12),
        (right - left, top - bottom, 24), floor)


def long_wall(label, start, end, y, height):
    box(label, ((start + end) / 2, y, height / 2),
        (end - start + WALL_THICKNESS, WALL_THICKNESS, height))


def end_wall(label, x, start, end, height):
    if end > start:
        box(label, (x, (start + end) / 2, height / 2),
            (WALL_THICKNESS, end - start + WALL_THICKNESS, height))


def floor_guide(label, start, end, y):
    box(label, ((start + end) / 2, y, 1), (end - start, 16, 2), cyan, False)


def door(x, tag, threshold_x, point_tag):
    gate = box(tag, (x, 0, 125), (44, DOOR_HALF_WIDTH * 2 - 18, 250), cyan, tags=(tag,))
    gate.static_mesh_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    gate.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)
    threshold = marker(point_tag, threshold_x)
    threshold.set_actor_scale3d(unreal.Vector(1, DOOR_HALF_WIDTH / 100, 1))
    floor_guide(tag + "_Sill", x - 34, x + 34, 0)
    for side in (-1, 1):
        box(tag + "_Jamb", (x, side * DOOR_HALF_WIDTH, 130), (72, 34, 260), cyan)


def corridor_shell(sections, height, entry_open=True, exit_open=True):
    for index, (left, right, bottom, top) in enumerate(sections):
        ground(f"Floor_{index}", left, right, bottom, top)
        long_wall(f"Perimeter_{index}_South", left, right, bottom, height)
        long_wall(f"Perimeter_{index}_North", left, right, top, height)
        if index:
            last_bottom, last_top = sections[index - 1][2:]
            end_wall(f"Step_{index}_South", left, min(bottom, last_bottom), max(bottom, last_bottom), height)
            end_wall(f"Step_{index}_North", left, min(top, last_top), max(top, last_top), height)
    for label, x, bottom, top, opened in [
        ("Entry", sections[0][0], *sections[0][2:], entry_open),
        ("Exit", sections[-1][1], *sections[-1][2:], exit_open),
    ]:
        if opened:
            end_wall(label + "_South", x, bottom, -DOOR_HALF_WIDTH, height)
            end_wall(label + "_North", x, DOOR_HALF_WIDTH, top, height)
        else:
            end_wall(label + "_Wall", x, bottom, top, height)


def place_mirrors(placements):
    for index, (x, y, yaw, half_length) in enumerate(placements):
        actor = spawn(mirror_class, f"Mirror_{index + 1}", (x, y, 100),
                      unreal.Rotator(yaw=yaw), ("ReflectionSurface",))
        actor.set_actor_scale3d(unreal.Vector(half_length / 50, 0.4, 2))
        actor.get_editor_property("visual").set_material(0, cyan)


def place_rhythm_boundary():
    for y in (-320, 320):
        box("RhythmBoundary", (0, y, 20), (2280, 44, 40), cyan, False)
        collider = box("RhythmPawnCollision", (0, y, 110), (2280, 44, 220), cyan, False)
        collider.set_actor_hidden_in_game(True)
        mesh = collider.static_mesh_component
        mesh.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_DYNAMIC)
        mesh.set_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN, unreal.CollisionResponseType.ECR_BLOCK)
        mesh.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
        mesh.set_editor_property("can_ever_affect_navigation", False)


def author_room(index, room):
    name, sections, _, player, boss, enemies = room
    path = ROOT + "/Rooms/" + name
    if assets.does_asset_exist(path):
        return path
    if not levels.new_level_from_template(path, MAIN):
        raise RuntimeError("Could not create " + path)
    # Reuse the existing nav bounds brush, without copying legacy geometry or gameplay actors.
    navigation = None
    for actor in actors.get_all_level_actors():
        if isinstance(actor, unreal.NavMeshBoundsVolume):
            navigation = actor
        elif not isinstance(actor, unreal.WorldSettings):
            actors.destroy_actor(actor)
    if navigation is None:
        raise RuntimeError("Main has no navigation bounds brush")
    nav_scale = navigation.get_actor_scale3d()
    navigation.set_actor_scale3d(unreal.Vector(
        nav_scale.x * (sections[-1][1] - sections[0][0] - 80) / 4000,
        nav_scale.y * (max(s[3] for s in sections) - min(s[2] for s in sections) - 80) / 4000,
        nav_scale.z))
    navigation.set_actor_location(unreal.Vector((sections[0][0] + sections[-1][1]) / 2, 0, 0), False, True)

    first_x, last_x = sections[0][0], sections[-1][1]
    last_room = index == len(ROOMS) - 1
    corridor_shell(sections, 165 if index == 3 else 240, True, not last_room)
    marker("RoomRoot", 0)
    bounds = marker("RoomBounds", (first_x + last_x) / 2)
    bounds.set_actor_scale3d(unreal.Vector((last_x - first_x) / 200, max(s[3] for s in sections) / 100, 2))
    camera_bounds = marker("CameraBounds", (first_x + last_x) / 2)
    camera_bounds.set_actor_scale3d(unreal.Vector(3, 4, 1) if index == 2 else bounds.get_actor_scale3d() * 0.8)
    marker("PlayerSpawnPoint", *player, 96)
    marker("BossSpawnPoint", *boss, 96, yaw=180)
    for enemy_index, (x, y) in enumerate(enemies):
        # Numeric suffix is part of the actor name used to order identical spawn tags.
        marker("EnemySpawnPoint", x, y, 96, f"EnemySpawnPoint_{enemy_index + 1:02}", 180)
    door(first_x, "EntranceDoor", first_x + 115, "EntrancePoint")
    if not last_room:
        door(last_x, "ExitDoor", last_x + 115, "ExitPoint")
    if index == 3:
        marker("RewardSpawnPoint", last_x - 230)
        floor_guide("RewardBay", last_x - 370, last_x - 90, 0)

    if index == 0:
        for side in (-1, 1):
            box("BlastWing", (-550, 690 * side, 70), (680, 50, 140), yaw=side * 22)
        marker("TurretSpawnPoint", 1120, 460, yaw=180)
        floor_guide("ExplosiveShotLane", -310, 950, 460)
    elif index == 1:
        box("CentralCover", (530, 0, 90), (100, 1000, 180), tags=("Obstacle",))
        for side in (-1, 1):
            floor_guide("FlankingLane", -1570, 1200, 700 * side)
        marker("TurretSpawnPoint", -1710, 700)
    elif index == 2:
        box("LineOfSightBaffle", (650, 0, 100), (80, 620, 200), tags=("Obstacle",))
        marker("BossAlternatePoint", 910, 280, 96)
        place_mirrors([(-950, 800, 45, 560), (950, 800, -45, 560),
                       (-950, -800, 135, 560), (950, -800, -135, 560)])
    elif index == 3:
        place_rhythm_boundary()
        for y in (-135, 135):
            floor_guide("BeatLane", -850, 850, y)
        for x in (-850, 850):
            box("EmitterHousing", (x, -220 if x < 0 else 220, 35), (125, 105, 70), cyan, False)
    else:
        box("CentralBaffle", (640, 0, 100), (90, 580, 200), tags=("Obstacle",))
        for side in (-1, 1):
            box("SideCover", (120, 1050 * side, 90), (430, 70, 180), tags=("Obstacle",))
        place_mirrors([(-930, 850, 45, 620), (1050, 870, -45, 620),
                       (-930, -850, 135, 620), (1050, -870, -135, 620)])
        marker("TurretSpawnPoint", -1750, 700)
        marker("BossAlternatePoint", 900, 0, 96)
        floor_guide("ReturnLane", -1570, -1050, 700)
    if not levels.save_current_level():
        raise RuntimeError("Could not save " + path)
    unreal.log("RL_ROOM_SAVED " + path)
    return path


def author_connector(index, source_exit, y_shift):
    path = ROOT + f"/Connectors/C{index + 2:02}_{index + 3:02}"
    if assets.does_asset_exist(path):
        return path
    if not levels.new_level(path, False):
        raise RuntimeError("Could not create " + path)
    bottom, top = min(0, y_shift), max(0, y_shift)
    sections = [
        (source_exit, source_exit + 430, -DOOR_HALF_WIDTH, DOOR_HALF_WIDTH),
        (source_exit + 430, source_exit + 890, bottom - DOOR_HALF_WIDTH, top + DOOR_HALF_WIDTH),
        (source_exit + 890, source_exit + CORRIDOR_LENGTH,
         y_shift - DOOR_HALF_WIDTH, y_shift + DOOR_HALF_WIDTH),
    ]
    # Connector ends are intentionally open. The rooms own the doors.
    for part, (left, right, low, high) in enumerate(sections):
        ground(f"ConnectorFloor_{part}", left, right, low, high)
        long_wall(f"ConnectorSouth_{part}", left, right, low, 230)
        long_wall(f"ConnectorNorth_{part}", left, right, high, 230)
        if part:
            last_low, last_high = sections[part - 1][2:]
            end_wall(f"ConnectorStepSouth_{part}", left, min(low, last_low), max(low, last_low), 230)
            end_wall(f"ConnectorStepNorth_{part}", left, min(high, last_high), max(high, last_high), 230)
    marker("ConnectorWaypoint1", source_exit + 540, 0)
    marker("ConnectorWaypoint2", source_exit + 650, y_shift)
    marker("ConnectorWaypoint3", source_exit + 1020, y_shift)
    floor_guide("ConnectorEntryGuide", source_exit + 45, source_exit + 630, 0)
    floor_guide("ConnectorExitGuide", source_exit + 690, source_exit + CORRIDOR_LENGTH - 45, y_shift)
    if y_shift:
        box("ConnectorTurnGuide", (source_exit + 660, y_shift / 2, 1), (16, abs(y_shift), 2), cyan, False)
    if not levels.save_current_level():
        raise RuntimeError("Could not save " + path)
    unreal.log("RL_CONNECTOR_SAVED " + path)
    return path


def main():
    run = unreal.load_asset(RUN)
    rows = list(run.get_editor_property("rounds"))
    names = [str(row.get_editor_property("round_name")) for row in rows]
    expected = ["EXPLOSION", "COVER", "REFLECTION", "RHYTHM", "FINAL TEST"]
    if names == ["TRAINING"] + expected and rows[0].get_editor_property("is_tutorial"):
        rows = rows[1:]
        names = names[1:]
    if names != expected:
        raise RuntimeError("Campaign round order has changed")
    x, y = 14120, 420
    for index, room in enumerate(ROOMS):
        row = rows[index]
        path = author_room(index, room)
        if not row.get_editor_property("room_level"):
            row.set_editor_property("room_level", unreal.load_asset(path))
            row.set_editor_property("room_world_offset", unreal.Vector(x, y, 0))
            row.set_editor_property("room_camera_arm_length", float(room[2]))
        if index < len(CORRIDOR_OFFSETS):
            source_exit = room[1][-1][1]
            shift = CORRIDOR_OFFSETS[index]
            connector = author_connector(index, source_exit, shift)
            if not row.get_editor_property("exit_connector_level"):
                row.set_editor_property("exit_connector_level", unreal.load_asset(connector))
            x += source_exit + CORRIDOR_LENGTH - ROOMS[index + 1][1][0][0]
            y += shift
    run.set_editor_property("rounds", rows)
    if not assets.save_loaded_asset(run, False):
        raise RuntimeError("Could not save " + RUN)
    unreal.log("RL_CAMPAIGN_ROOMS_SAVED")


main()
