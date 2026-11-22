"""Embed the live minion's movement and laser settings without changing tuning."""
from datetime import datetime
from pathlib import Path
import shutil
import unreal

ROOT = "/Game/ReflectionLab"
SETTINGS = ROOT + "/Data/Enemies/DA_RobotMinion"
BLUEPRINT = ROOT + "/Gameplay/Enemies/BP_RLRobotMinion"
FIELDS = {
    "laser_settings": ("charge_sound fire_sound charge_volume fire_volume preparation_duration "
                       "firing_duration fade_out_duration cooldown length width damage "
                       "damage_interval beam_material decal_material").split(),
    "movement_settings": ("moving_enemy_ratio move_speed post_attack_delay min_player_distance "
                          "max_player_distance max_reposition_distance enemy_separation move_timeout").split(),
}


def snapshot(section, fields):
    values = [section.get_editor_property(field) for field in fields]
    return [value.get_path_name() if isinstance(value, unreal.Object) else value for value in values]


def verify(asset, blueprint, expected):
    defaults = unreal.get_default_object(blueprint.generated_class())
    if defaults.get_editor_property("settings") != asset:
        raise RuntimeError("Minion Blueprint does not use DA_RobotMinion")
    for key, fields in FIELDS.items():
        section = asset.get_editor_property(key)
        if not section or section.get_outer() != asset or snapshot(section, fields) != expected[key]:
            raise RuntimeError("Minion settings failed verification: " + key)


def migrate():
    lib = unreal.EditorAssetLibrary
    asset = unreal.load_asset(SETTINGS)
    blueprint = unreal.load_asset(BLUEPRINT)
    if not isinstance(asset, unreal.RLRobotMinionDataAsset) or not isinstance(blueprint, unreal.Blueprint):
        raise RuntimeError("Minion asset or Blueprint missing")
    defaults = unreal.get_default_object(blueprint.generated_class())
    if defaults.get_editor_property("settings") != asset:
        raise RuntimeError("Unexpected Blueprint settings assignment")
    component = defaults.get_component_by_class(unreal.RLEnemyMovementComponent)
    if not component:
        raise RuntimeError("Missing minion movement component")
    movement = asset.get_editor_property("movement_settings") or component.get_editor_property("movement_settings")
    laser = asset.get_editor_property("laser_settings")
    if not laser or not movement:
        raise RuntimeError("Cannot migrate missing minion settings")
    expected = {
        "laser_settings": snapshot(laser, FIELDS["laser_settings"]),
        "movement_settings": snapshot(movement, FIELDS["movement_settings"]),
    }
    if laser.get_outer() == asset and movement.get_outer() == asset:
        verify(asset, blueprint, expected)
        unreal.log("MINION_SETTINGS_VERIFIED already embedded")
        return

    source = Path(unreal.Paths.project_content_dir()) / "ReflectionLab/Data/Enemies/DA_RobotMinion.uasset"
    backup = Path(unreal.Paths.project_saved_dir()) / "Migrations" / datetime.now().strftime("Minion_%Y%m%d_%H%M%S_%f")
    backup.mkdir(parents=True)
    shutil.copy2(source, backup / source.name)
    try:
        if not asset.consolidate_settings(movement):
            raise RuntimeError("Native consolidation failed")
        verify(asset, blueprint, expected)
        if not lib.save_loaded_asset(asset, False):
            raise RuntimeError("Could not save consolidated minion settings")
        unreal.EditorLoadingAndSavingUtils.reload_packages(
            [asset.get_outermost()], unreal.ReloadPackagesInteractionMode.ASSUME_POSITIVE)
        verify(unreal.load_asset(SETTINGS), blueprint, expected)
    except Exception:
        shutil.copy2(backup / source.name, source)
        raise
    unreal.log("MINION_SETTINGS_VERIFIED saved and reloaded; backup: " + str(backup))


migrate()
