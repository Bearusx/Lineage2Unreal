"""Rebind imported skins to project-owned skeletal materials."""

import json
from pathlib import Path

import unreal as u

out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "NPC"
tools = u.AssetToolsHelpers.get_asset_tools()
lib = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
base = "/Game/L2/Characters/NPCs/B01"


def master(mask):
    name = "M_B01Skin" + ("Masked" if mask else "Opaque")
    path = base + "/" + name
    if lib.does_asset_exist(path):
        return lib.load_asset(path)
    mat = tools.create_asset(name, base, u.Material, u.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    node = edit.create_material_expression(
        mat, u.MaterialExpressionTextureSampleParameter2D, -500, 0
    )
    node.set_editor_property("parameter_name", "NPCSkin")
    node.set_editor_property(
        "texture", lib.load_asset("/Engine/EngineResources/DefaultTexture")
    )
    assert edit.connect_material_property(node, "RGB", u.MaterialProperty.MP_BASE_COLOR)
    if mask:
        mat.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED)
        assert edit.connect_material_property(
            node, "A", u.MaterialProperty.MP_OPACITY_MASK
        )
    rough = edit.create_material_expression(
        mat, u.MaterialExpressionConstant, -320, 300
    )
    rough.set_editor_property("r", 0.72)
    edit.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
    edit.recompile_material(mat)
    assert lib.save_loaded_asset(mat, False)
    return mat


masters = {a: master(a) for a in (True, False)}
models = json.loads((out / "imported.json").read_text())
raw = json.loads((out / "assets.json").read_text())
for key, assets in models.items():
    mesh = lib.load_asset(assets["SkeletalMesh"][0])
    slots = mesh.get_editor_property("materials")
    for path in assets["MaterialInstanceConstant"]:
        if not path.split("/")[-1].startswith("M_"):
            continue
        slot = int(path.split("_")[-1])
        tex = next(t for t in assets["Texture2D"] if t.endswith("_" + str(slot)))
        texture = lib.load_asset(tex)
        folder = path.rsplit("/", 1)[0]
        name = "MI_Skin_" + key + "_" + str(slot)
        instance = folder + "/" + name
        mi = (
            lib.load_asset(instance)
            if lib.does_asset_exist(instance)
            else tools.create_asset(
                name,
                folder,
                u.MaterialInstanceConstant,
                u.MaterialInstanceConstantFactoryNew(),
            )
        )
        mask = not raw[key]["maps"][slot].lower().endswith(("_sp.png", "_specular.png"))
        edit.set_material_instance_parent(mi, masters[mask])
        assert edit.set_material_instance_texture_parameter_value(
            mi, "NPCSkin", texture
        )
        edit.update_material_instance(mi)
        assert lib.save_loaded_asset(mi, False)
        updated = slots[slot].copy()
        updated.set_editor_property("material_interface", mi)
        slots[slot] = updated
    mesh.set_editor_property("materials", slots)
    assert lib.save_loaded_asset(mesh, False)
u.log_warning("NPCLOG materials saved")
