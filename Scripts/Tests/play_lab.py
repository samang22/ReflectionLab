"""Run only through PlayLab.ps1 in a disposable offscreen UE process."""
import json
import re
import time
import traceback
from pathlib import Path

import unreal as u

cmd = u.SystemLibrary.get_command_line()
match = re.search(r"-LabRun=([0-9-]+)\b", cmd)
if not match or "-RenderOffscreen" not in cmd or "-unattended" not in cmd:
    raise RuntimeError("Launch with PlayLab.ps1")
folder = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "Lab" / "Runs" / match[1]
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
game = u.GameplayStatics
room = editor.get_editor_world().get_name()
number = int(re.search(r"-LabRound=(\d+)", cmd)[1])
seconds = int(re.search(r"-LabSeconds=(\d+)", cmd)[1])
preset = re.search(r"-LabPreset=(\w+)", cmd)[1]
boss, panel, probe = [flag in cmd for flag in ("-LabBoss", "-LabPanel", "-LabProbe")]
swing = "-LabSwing" in cmd
show_ui = panel or "-LabUI" in cmd
run = u.load_asset("/Game/ReflectionLab/Data/Difficulty/DA_LinearRun")
run.set_editor_property("start_from_boss", boss)
run.set_editor_property("start_invincible", True)
deadline = time.monotonic() + 100
started = captured = None
stopping = fired = swung = False
record = dict(room=room, round=number, boss=boss, panel=panel, probe=probe,
              preset=preset, seconds=seconds, swing=swing, ui=show_ui, engine=u.SystemLibrary.get_engine_version())


def finish(message):
    global stopping
    stopping = True
    u.log("PLAYLAB " + message)
    level.editor_request_end_play()


def tick(_):
    global started, captured, fired, swung
    if stopping:
        if not level.is_in_play_in_editor():
            u.unregister_slate_post_tick_callback(callback)
            u.EditorPythonScripting.set_keep_python_script_alive(False)
            u.SystemLibrary.execute_console_command(editor.get_editor_world(), "QUIT_EDITOR")
        return
    try:
        if time.monotonic() > deadline:
            return finish("FAIL timeout")
        if captured is not None:
            if time.monotonic() - captured > .4 and any(folder.glob("frame*.png")):
                (folder / "session.json").write_text(json.dumps(record, indent=2), encoding="utf-8")
                finish("PASS " + json.dumps(record))
            return
        world = editor.get_game_world()
        mode = game.get_game_mode(world) if world else None
        if not mode or mode.get_run_state() != u.RLRunState.PLAYING_ROUND:
            return
        player = game.get_player_character(world, 0)
        if not player:
            return
        now = game.get_time_seconds(world)
        if started is None:
            expected = run.get_editor_property("rounds")[number - 1].get_editor_property("room_level")
            if mode.get_current_round_number() != number or not expected or room != expected.get_name():
                return finish("FAIL unexpected room or round")
            wave = mode.get_current_wave_index()
            if (wave > 0) != boss or wave < 0:
                return finish(f"FAIL unexpected wave {wave}")
            started = now
            record["wave_index"] = wave
            if preset != "Default":
                u.SystemLibrary.execute_console_command(world, "rl.Lab " + preset)
            if panel:
                u.SystemLibrary.execute_console_command(world, "rl.Lab panel")
        elapsed = now - started
        if probe and not fired and elapsed >= seconds - .3:
            fired = True
            u.SystemLibrary.execute_console_command(world, "rl.Lab fire")
        if swing and not swung and elapsed >= seconds - .14:
            swung = True
            player.start_parry()
        if swung and player.is_parry_active():
            record["parry_window"] = True
        if elapsed >= seconds:
            record.update(elapsed=round(elapsed, 3), enemies=mode.get_remaining_enemy_count(),
                          hp=player.get_current_health(), speed=player.get_component_by_class(u.CharacterMovementComponent).max_walk_speed,
                          shots=sum(x.is_pool_active() for x in game.get_all_actors_of_class(world, u.RLProjectile)))
            if swing and not record.get("parry_window"):
                if elapsed < seconds + .6:
                    return
                return finish("FAIL no active parry window")
            if record["enemies"] < 1:
                return finish("FAIL no targets")
            u.SystemLibrary.execute_console_command(world, "rl.Lab status")
            u.SystemLibrary.execute_console_command(world, f'Shot {"SHOWUI" if show_ui else ""} filename="{folder.as_posix()}/frame.png"')
            captured = time.monotonic()
    except Exception:
        finish("FAIL " + traceback.format_exc().replace("\n", " "))


u.EditorPythonScripting.set_keep_python_script_alive(True)
callback = u.register_slate_post_tick_callback(tick)
level.editor_request_begin_play()
