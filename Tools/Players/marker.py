"""Bring the local client's luminous sprite textures into the island preview."""

from pathlib import Path

import unreal as u

source = (
    Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))
    / "Players/marker/LineageEffectsTexturesCha/Texture"
)
dest = "/Game/L2/Characters/Players/Marker"
for name in ["ballstyle", "point_shine"]:
    task = u.AssetImportTask()
    task.filename = str(source / (name + ".png"))
    task.automated = True
    task.destination_path = dest
    task.save = True
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    task.get_objects()
    assert u.EditorAssetLibrary.load_asset(dest + "/" + name)
    u.log_warning("L2PLAYER loaded " + name)
