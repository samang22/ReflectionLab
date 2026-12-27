"""Editor-only VERA queue. Only process persisted rows on the game thread."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import time
import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
TABLE = "/Game/ReflectionLab/Audio/VERA/DT_Vera"
PACKAGE = ROOT / "Content" / (TABLE[6:] + ".uasset")
DEST = "/Game/ReflectionLab/Audio/VERA/Generated"
CACHE = ROOT / "Saved/VERA/Cache"
PYTHON = Path(os.getenv("LOCALAPPDATA", "")) / "ReflectionLab/VERA/Scripts/python.exe"
WORKER = ROOT / "Scripts/VERA/generate.py"
assets = ue.EditorAssetLibrary


def read(table):
    return json.loads(table.export_to_json_string())


def key(text, expression):
    signature = f"vera-pa1|{expression:.6f}|{text}"
    return "SW_Vera_" + hashlib.sha256(signature.encode()).hexdigest()[:20]


def import_voice(name):
    path = DEST + "/" + name
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    task = ue.AssetImportTask()
    for field, value in dict(
        filename=str(CACHE / (name + ".wav")),
        destination_path=DEST,
        destination_name=name,
        automated=True,
        replace_existing=False,
        save=True,
    ).items():
        task.set_editor_property(field, value)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    voice = assets.load_asset(path)
    if not isinstance(voice, ue.SoundWave) or not assets.save_loaded_asset(
        voice, False
    ):
        raise RuntimeError("SoundWave import failed " + path)
    return voice


def sync(table, allow_launch=True):
    waiting = {}
    ready = []
    for row in read(table):
        text = row["English"]
        expression = float(row["Expression"])
        if not text.strip():
            continue
        normal = " ".join(text.split())
        name = key(normal, expression)
        path = DEST + "/" + name
        if assets.does_asset_exist(path):
            if path + "." + name in str(row.get("Voice")):
                continue
        elif not (CACHE / (name + ".wav")).is_file():
            if not normal.isascii() or len(normal) > 150 or not 0 <= expression <= 1:
                ue.log_warning(
                    "VERA: use short ASCII English lines, Expression 0..1: "
                    + row["Name"]
                )
                continue
            waiting[name] = f"{name}|{expression}|{normal}"
            continue
        ready.append((row, import_voice(name)))
    if ready:
        for row, voice in ready:
            if not ue.RLVeraDialogue.bind_generated_voice(
                table, row["Name"], row["English"], row["Expression"], voice
            ):
                raise RuntimeError("Changed row " + row["Name"])
        if not assets.save_loaded_asset(table, False):
            raise RuntimeError("Could not save " + TABLE)
        ue.log("VERA: linked " + str(len(ready)) + " lines")
    if not waiting:
        return
    if not allow_launch:
        ue.log_warning(
            "VERA: pending lines. See Saved/VERA/Cache/generate.log and save again."
        )
        return
    CACHE.mkdir(parents=True, exist_ok=True)
    job = CACHE / f"lines_{os.getpid()}.txt"
    job.write_text("\n".join(waiting.values()), encoding="utf-8")
    ue.log("VERA: generating " + str(len(waiting)) + " lines")
    with (CACHE / "generate.log").open("ab") as log:
        return subprocess.Popen(
            [str(PYTHON), str(WORKER), str(job)],
            stdin=subprocess.DEVNULL,
            stdout=log,
            stderr=subprocess.STDOUT,
            creationflags=subprocess.CREATE_NO_WINDOW,
        )


class Watch:
    def __init__(self):
        self.stamp = None
        self.next_check = 0
        self.worker = None

    def tick(self, delta):
        if time.monotonic() < self.next_check:
            return
        self.next_check = time.monotonic() + 1
        try:
            if not PACKAGE.exists():
                return
            stamp = PACKAGE.stat().st_mtime_ns
            if self.worker:
                if self.worker.poll() is None:
                    return
            elif stamp == self.stamp:
                return
            level_editor = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
            if level_editor is None or level_editor.is_in_play_in_editor():
                return
            if any(
                p.get_name() == TABLE
                for p in ue.EditorLoadingAndSavingUtils.get_dirty_content_packages()
            ):
                return
            table = assets.load_asset(TABLE)
            allow = self.worker is None or stamp != self.stamp
            self.worker = None
            self.stamp = stamp
            self.worker = sync(table, allow)
            self.stamp = PACKAGE.stat().st_mtime_ns
        except Exception as error:
            ue.log_error("VERA: " + repr(error))
            self.next_check = time.monotonic() + 30


def register_vera():
    # UnrealEditor -game also loads init_unreal.py, but has no editor subsystems.
    if not ue.is_editor() or "-run=" in ue.SystemLibrary.get_command_line().lower():
        return
    if not PYTHON.is_file():
        return
    global watcher, handle
    watcher = Watch()
    handle = ue.register_slate_post_tick_callback(watcher.tick)
