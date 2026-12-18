"""Bind a default material for each mesh with a matching client texture family."""

import json
import re
from pathlib import Path

import unreal as u

out = (
    Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "Players"
)
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary
root = "/Game/L2/Characters/Players/Skins"
masters = [
    lib.load_asset("/Game/L2/Characters/NPCs/B01/M_B01Skin" + m)
    for m in ["Opaque", "Masked"]
]
parts = {k.lower(): v for k, v in json.loads((out / "meshes.json").read_text()).items()}
textures = {}
for f in sorted((out / "raw").glob("*/Texture/*.png")):
    textures.setdefault(f.stem.lower(), f)
byfamily = {}
bybase = {}
for n in textures:
    family = re.sub("_t[0-9]+", "", re.sub("_(ori|sp)$", "", n))
    byfamily.setdefault(family, []).append(n)
    bybase.setdefault(re.split("_t[0-9]", n)[0], []).append(n)


def lookup(k):
    pkg, n = k.split("/")
    if pkg.startswith("lineageaccessory"):
        stem = re.sub("^[mf](darkelf|elf|dwarf|fighter|orc|magic|shaman)_", "", n)
        opts = [stem + "_t00", stem + "_t00_ori", stem + "_t00_sp"]
    elif pkg.startswith("lineageweapons"):
        stem = re.sub("_m[0-9]+(_[a-z]+)?$", "", n)
        opts = [stem + "_t00_" + n.split("_")[-1] + x for x in ("", "_ori", "_sp")] + [
            stem + "_t00_sp",
            stem + "_t00",
        ]
    else:
        opts = [n.replace("_m000_", "_m000_t1000_"), n.replace("_m000_", "_m000_t00_")]
        opts += sorted(
            byfamily.get(n, []), key=lambda x: ("t00" not in x, "_sp" in x, x)
        )
        if n == "fdarkelf_m000_b":
            opts.append("fdarkelf_m001_t01_b")
    if not pkg.startswith("lineageweapons"):
        base = stem if pkg.startswith("lineageaccessory") else n
        opts += sorted(
            [
                v
                for v in bybase.get(base, [])
                if v.startswith(base + "_t") and not v.endswith(("_mk", "_n", "_mask"))
            ],
            key=lambda v: ("_sp" in v, v),
        )
    return next((textures[o] for o in opts if o in textures), None)


db = out / "skins.json"
saved = json.loads(db.read_text()) if db.exists() else {}
slots = json.loads((out / "equipment_slots.json").read_text())
todo = [
    (k, out / slots[k][0] if len(slots.get(k, [])) == 1 else lookup(k))
    for k in parts
    if k not in saved
]
todo = [(k, t) for k, t in todo if t]


def folder(t):
    return root + "/" + t.parent.parent.name


def name(t):
    return re.sub("[^A-Za-z0-9_-]", "_", t.stem)


for i in range(0, len(todo), 32):
    batch = todo[i : i + 32]
    tasks = []
    for t in {t for _, t in batch}:
        if lib.does_asset_exist(folder(t) + "/" + name(t)):
            continue
        task = u.AssetImportTask()
        task.filename = str(t)
        task.destination_path = folder(t)
        task.automated = True
        task.save = True
        tasks.append(task)
    if tasks:
        tools.import_asset_tasks(tasks)
    for task in tasks:
        task.get_objects()
    for k, t in batch:
        mesh = lib.load_asset(parts[k])
        tex = lib.load_asset(folder(t) + "/" + name(t))
        if not tex:
            continue
        mi_name = "MI_" + name(t)
        path = folder(t) + "/" + mi_name
        if lib.does_asset_exist(path):
            mi = lib.load_asset(path)
        else:
            mi = tools.create_asset(
                mi_name,
                folder(t),
                u.MaterialInstanceConstant,
                u.MaterialInstanceConstantFactoryNew(),
            )
            edit.set_material_instance_parent(
                mi, masters[int(k.endswith(("_ah", "_bh")))]
            )
            assert edit.set_material_instance_texture_parameter_value(
                mi, "NPCSkin", tex
            )
            edit.update_material_instance(mi)
            assert lib.save_loaded_asset(mi, False)
        slots = mesh.get_editor_property("materials")
        for j in range(len(slots)):
            m = slots[j].copy()
            m.set_editor_property("material_interface", mi)
            slots[j] = m
        mesh.set_editor_property("materials", slots)
        assert lib.save_loaded_asset(mesh, False)
        saved[k] = str(t.relative_to(out))
    tmp = db.with_suffix(".tmp")
    tmp.write_text(json.dumps(saved, indent=2))
    tmp.replace(db)
    u.log_warning("L2PLAYER skins " + str(len(saved)))
    if i % 256 == 0:
        u.SystemLibrary.collect_garbage()
