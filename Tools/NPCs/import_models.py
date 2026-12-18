"""Import each resolved appearance once under its own Content Browser folder."""

import json
from pathlib import Path

import unreal as u

out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "NPC"
tools = u.AssetToolsHelpers.get_asset_tools()
lib = u.EditorAssetLibrary
assets = {}
for key, clip in json.loads((out / "clips.json").read_text()).items():
    if "-NPCSample" in u.SystemLibrary.get_command_line() and key != "Appearance_022":
        continue
    folder = "/Game/L2/Characters/NPCs/B01/" + key
    if key in ("Appearance_043", "Appearance_003") and clip != "static":
        folder += "_Animated"
    if not lib.does_directory_exist(folder) or not lib.list_assets(folder):
        task = u.AssetImportTask()
        task.filename = str(out / "prepared" / key / (key + ".gltf"))
        task.destination_path = folder
        task.automated = True
        task.save = True
        task.replace_existing = False
        tools.import_asset_tasks([task])
        task.get_objects()
    items = {}
    for path in lib.list_assets(folder):
        asset = lib.load_asset(path)
        items.setdefault(asset.get_class().get_name(), []).append(path)
        if isinstance(asset, u.SkeletalMesh):
            u.log_warning(
                "NPCLOG " + str((key, asset.get_bounds(), len(asset.materials)))
            )
    assets[key] = items
    (out / "imported.json").write_text(json.dumps(assets, indent=2))
    u.log_warning("NPCLOG " + str((key, list(items))))
