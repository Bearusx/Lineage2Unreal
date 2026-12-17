"""Sample PIE pawn-driven streaming without manually loading World Partition cells."""

import json
import time
import traceback
from pathlib import Path

import unreal as u

if "-B01Streaming" not in u.SystemLibrary.get_command_line().split():
    raise RuntimeError("Run in a dedicated -B01Streaming editor")
out = (
    Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))
    / "B01Audit"
)
out.mkdir(exist_ok=True)
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
stops = [
    ("village", (-339200, 972080, -14100)),
    ("seam", (-393216, 917504, -9000)),
    ("entrance", (-453960, 942104, -14000)),
    ("north", (-416234, 890161, -12000)),
    ("east", (-320000, 881000, -10000)),
    ("village", (-339200, 972080, -14100)),
]
report = {"stops": []}


def save():
    (out / "play.json").write_text(json.dumps(report, indent=2))


def finish():
    save()
    u.unregister_slate_post_tick_callback(handle)
    if level.is_in_play_in_editor():
        level.editor_request_end_play()
    u.SystemLibrary.quit_editor()


def tick(_delta):
    global step, frames
    try:
        if time.monotonic() - start > 120:
            raise TimeoutError("PIE did not complete")
        world = editor.get_game_world()
        if not world:
            return
        pawn = u.GameplayStatics.get_player_pawn(world, 0)
        if not pawn:
            return
        name, xyz = stops[step]
        if frames == 0:
            report["pawn"] = pawn.get_class().get_name()
            pawn.set_actor_location(u.Vector(*xyz), False, True)
        frames += 1
        if frames < 150:
            return
        actors = u.GameplayStatics.get_all_actors_of_class(world, u.StaticMeshActor)
        labels = [a.get_actor_label() for a in actors]
        pos = pawn.get_actor_location()
        report["stops"].append(
            {
                "name": name,
                "position": [pos.x, pos.y, pos.z],
                "meshes": len(labels),
                "tiles": {
                    k: sum(l.startswith("L2_" + k + "_") for l in labels)
                    for k in ("16_24", "16_25", "17_24", "17_25")
                },
                "entrance": "L2_16_25_StaticMeshActor1484" in labels,
            }
        )
        save()
        frames = 0
        step += 1
        if step == len(stops):
            finish()
    except Exception:  # noqa: BLE001 - record failure and close dedicated editor
        report["error"] = traceback.format_exc()
        finish()


step = frames = 0
start = time.monotonic()
if "L2World" not in editor.get_editor_world().get_name():
    raise RuntimeError("Open L2World")
save()
handle = u.register_slate_post_tick_callback(tick)
level.editor_request_begin_play()
