"""Reload the saved map and check actor identity, mesh, animation and equipment persistence."""

import csv
import json
from pathlib import Path

import unreal as u

out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "NPC"


def read(name):
    return json.loads((out / (name + ".json")).read_text())


models = read("imported")
people = read("catalog")
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
assert level.load_level("/Game/L2/Maps/L2World")
world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
wp = u.WorldPartitionBlueprintLibrary
sub = u.get_editor_subsystem(u.EditorActorSubsystem)
descs = wp.get_actor_descs()
tiles = [d.guid for d in descs if str(d.label).startswith("L2_")]
wp.load_actors(tiles)
wp.unload_actors(tiles)
wp.load_actors(tiles)
wp.load_actors([d.guid for d in descs])
# Resolve static collision before querying the floors under NPC feet.
for actor in sub.get_all_level_actors():
    if isinstance(actor, u.StaticMeshActor):
        component = actor.get_component_by_class(u.StaticMeshComponent)
        if component.static_mesh:
            component.static_mesh.get_bounding_box()
            component.get_materials()
            actor.get_actor_bounds(False)
actors = {a.get_actor_label(): a for a in sub.get_all_level_actors()}
enabled = []
issues = []
floors = []


def check(key, label):
    a = actors[label]
    c = a.get_component_by_class(u.SkeletalMeshComponent)
    paths = models[key]
    if c.get_skeletal_mesh_asset() != u.load_asset(paths["SkeletalMesh"][0]):
        issues.append([label, "wrong mesh"])
    if paths.get("AnimSequence"):
        if c.get_editor_property("animation_data").get_editor_property(
            "anim_to_play"
        ) != u.load_asset(paths["AnimSequence"][0]):
            issues.append([label, "wrong animation"])
        else:
            enabled.append(label)
    for i, m in enumerate(c.get_materials()):
        t = u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(
            m, "NPCSkin"
        )
        if not t or t.get_name() != f"T_{key}_{i}":
            issues.append([label, "wrong texture", i])
    return a


for gear, id, socket, pkg in read("gear"):
    a = check("Item_" + id, gear)
    if (
        a.get_attach_parent_actor()
        != actors[gear.rsplit("_", 1)[0].replace("B01Gear_", "B01NPC_", 1)]
        or str(a.get_attach_parent_socket_name()) != socket
    ):
        issues.append([gear, "attachment"])
for row, p in zip(
    csv.DictReader((out / "live.csv").open()), read("placement"), strict=True
):
    label = p["label"]
    a = check(people[row["id"]]["key"], label)
    if "aCis_" + row["id"] not in map(str, a.tags):
        issues.append([label, "missing ID"])
    x, y, z = [4 * int(row[k]) for k in ("x", "y", "z")]
    loc = a.get_actor_location()
    if abs(loc.x - x) > 0.01 or abs(loc.y - y) > 0.01:
        issues.append([label, "position"])
    hit = u.SystemLibrary.line_trace_single(
        world,
        u.Vector(x, y, z + 80),
        u.Vector(x, y, z - 900),
        u.TraceTypeQuery.ECC_VISIBILITY,
        True,
        [],
        u.DrawDebugTrace.NONE,
        True,
    )
    ground = hit.to_tuple()[5].z if hit else None
    if ground is None or abs(loc.z - ground) > 5:
        floors.append([label, loc.z, ground, z])
report = {
    "issues": issues,
    "floors": floors,
    "animated": len(enabled),
    "actors": sum(l.startswith("B01NPC_") for l in actors),
    "gear": sum(l.startswith("B01Gear_") for l in actors),
}
(out / "verified.json").write_text(json.dumps(report, indent=2))
u.log_warning("NPCLOG " + str((len(issues), len(floors), len(enabled))))
