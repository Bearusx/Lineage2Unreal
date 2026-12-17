"""Run from an unattended offscreen editor with L2World open. Exits that editor."""

import json
import statistics
import time
import traceback
from pathlib import Path

import unreal as u

if "-B01Benchmark" not in u.SystemLibrary.get_command_line().split():
    raise RuntimeError("Start a separate editor process with -B01Benchmark")
out = (
    Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))
    / "B01Audit"
)
out.mkdir(exist_ok=True)
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
camera = u.get_editor_subsystem(u.UnrealEditorSubsystem)
wp = u.WorldPartitionBlueprintLibrary
points = [
    ("village", (-339200, 972080, -14100), (-12, 10, 0)),
    ("temple", (-286330, 1032610, -12050), (-5, 45, 0)),
    ("coast", (-303000, 957500, -13000), (-10, 120, 0)),
]


def log(msg):
    u.log("B01BENCH " + str(msg))


def aim(point):
    name, xyz, angles = point
    pitch, yaw, roll = angles
    camera.set_level_viewport_camera_info(
        u.Vector(*xyz), u.Rotator(roll=roll, pitch=pitch, yaw=yaw)
    )
    log(name)


def finish():
    u.unregister_slate_post_tick_callback(handle)
    (out / "benchmark.json").write_text(json.dumps(results, indent=2))
    if level.is_in_play_in_editor():
        level.editor_request_end_play()
    u.SystemLibrary.quit_editor()


def tick(delta):
    global frame, idx, last
    try:
        now = time.perf_counter()
        if now - start > 220:
            log("timeout")
            finish()
            return
        if idx == len(points) and not level.is_in_play_in_editor():
            return
        frame += 1
        if frame > 90:
            samples.append((now - last) * 1000)
        last = now
        if frame < 270:
            return
        record = {
            "name": points[idx][0] if idx < len(points) else "PIE",
            "frames": len(samples),
            "median_ms": statistics.median(samples),
            "p95_ms": sorted(samples)[170],
            "mean_ms": statistics.mean(samples),
        }
        results.append(record)
        log(record)
        idx += 1
        samples.clear()
        frame = 0
        if idx < len(points):
            aim(points[idx])
        elif idx == len(points):
            aim(points[0])
            level.editor_request_begin_play()
        else:
            finish()
    except Exception:  # noqa: BLE001 - always release the unattended editor on failure
        log(traceback.format_exc())
        finish()


results = []
samples = []
frame = idx = 0
start = last = time.perf_counter()
try:
    assert "L2World" in editor.get_editor_world().get_name()
    wp.load_actors([d.guid for d in wp.get_actor_descs()])
    log("loaded")
    aim(points[0])
    handle = u.register_slate_post_tick_callback(tick)
except Exception:  # noqa: BLE001 - always release the unattended editor on failure
    log(traceback.format_exc())
    u.SystemLibrary.quit_editor()
