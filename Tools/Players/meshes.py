"""Resumable player parts and equipment import. Keep client package namespaces."""

import json
import re
from pathlib import Path

import unreal as u

out = (
    Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "Players"
)
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
db = out / "meshes.json"
assets = json.loads(db.read_text()) if db.exists() else {}


def priority(p):
    n = p.stem.lower()
    return (
        0
        if "_m000_" in n
        or n.startswith(
            (
                "broad_sword_",
                "dagger_",
                "short_spear_",
                "buckler_",
                "hunting_bow_",
                "wooden_shield_",
            )
        )
        else 1
        if "_m001_" in n
        else 2,
        str(p),
    )


files = sorted((out / "raw").glob("*/SkeletalMesh/*.gltf"), key=priority)
pending = []
for p in files:
    pkg = p.parent.parent.name
    k = pkg + "/" + p.stem
    if k in assets and lib.does_asset_exist(assets[k]):
        continue
    folder = (
        "/Game/L2/Characters/Players/Parts/"
        + pkg
        + "/"
        + re.sub("[^A-Za-z0-9_]", "_", p.stem)
    )
    pending.append((p, k, folder))
for i in range(0, len(pending), 16):
    tasks = []
    batch = pending[i : i + 16]
    for p, k, folder in batch:
        task = u.AssetImportTask()
        task.filename = str(p)
        task.destination_path = folder
        task.automated = True
        task.save = True
        task.replace_existing = False
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    for task, (p, k, folder) in zip(tasks, batch):
        task.get_objects()
        for path in lib.list_assets(folder):
            if isinstance(lib.load_asset(path), u.SkeletalMesh):
                assets[k] = path
                break
        if k not in assets:
            u.log_warning("L2PLAYER missing " + k)
    tmp = db.with_suffix(".tmp")
    tmp.write_text(json.dumps(assets, indent=2))
    tmp.replace(db)
    u.log_warning(f"L2PLAYER meshes {len(assets)}/{len(files)}")
    if i % 128 == 0:
        u.SystemLibrary.collect_garbage()
