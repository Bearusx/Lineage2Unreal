"""Place the captured population in the island world using server identities."""

import csv
import json
from pathlib import Path

import unreal as u

out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "NPC"


def log(s):
    u.log_warning("NPCLOG " + str(s))


def read(name):
    return json.loads((out / (name + ".json")).read_text())


catalog = read("catalog")
models = read("imported")
rows = list(csv.DictReader((out / "live.csv").open()))
args = u.SystemLibrary.get_command_line().split()
save = "-NPCSave" in args
probe = "-NPCProbe" in args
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
existing = {
    a.get_actor_label(): a
    for a in sub.get_all_level_actors()
    if "B01NPC" in [str(tag) for tag in a.tags]
}


def actor_label(row):
    return f"B01NPC_{row['id']}_{row['x']}_{row['y']}_{catalog[row['id']]['name']}"


expected = {actor_label(r) for r in rows}
if len(expected) != len(rows) or (existing and expected != set(existing)):
    raise RuntimeError(
        "Duplicate or changed snapshot. Reconcile existing actors before saving."
    )
if probe:
    rows = [n for n in rows if n["id"] == "30427"]
before = {p.get_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_map_packages()}
report = []
packages = []
for row in rows:
    sid = row["id"]
    info = catalog[sid]
    model = models[info["key"]]
    x, y, z, h = [int(row[k]) for k in ("x", "y", "z", "heading")]
    label = actor_label(row)
    mesh = u.load_asset(model["SkeletalMesh"][0])
    clip = u.load_asset(model["AnimSequence"][0]) if model.get("AnimSequence") else None
    hit = u.SystemLibrary.line_trace_single(
        world,
        u.Vector(x * 4, y * 4, z * 4 + 80),
        u.Vector(x * 4, y * 4, z * 4 - 900),
        u.TraceTypeQuery.ECC_VISIBILITY,
        True,
        [],
        u.DrawDebugTrace.NONE,
        True,
    )
    floor = hit.to_tuple()[5].z if hit else None
    target = z * 4 - 116
    if floor is not None and abs(floor - target) <= 160:
        target = floor
    pos = u.Vector(4 * x, 4 * y, target)
    rot = u.Rotator(yaw=h * 360 / 65536 - 90)
    a = existing.get(label)
    if a:
        if "-NPCRefresh" in args:
            a.modify()
            a.set_actor_location_and_rotation(pos, rot, False, True)
            packages.append(a.get_package())
        c = a.get_component_by_class(u.SkeletalMeshComponent)
        if c.get_skeletal_mesh_asset() != mesh:
            if "-NPCRefresh" not in args or info["key"] != "Appearance_043":
                raise RuntimeError("Model mismatch " + label)
            c.modify()
            c.set_skeletal_mesh_asset(mesh)
            c.set_animation_mode(u.AnimationMode.ANIMATION_SINGLE_NODE)
            c.override_animation_data(clip, True, True, 0.0, 1.0)
        if probe:
            log(
                (
                    a.get_actor_location(),
                    a.get_actor_rotation(),
                    a.get_actor_bounds(False),
                    a.get_actor_scale3d(),
                )
            )
            for m in c.get_materials():
                log(
                    (
                        m.get_name(),
                        m.get_editor_property("parent").get_name(),
                        u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(
                            m, "NPCSkin"
                        ),
                    )
                )
            log(
                [
                    str(v)
                    for v in c.get_all_socket_names()
                    if "word" in str(v) or "hield" in str(v)
                ]
            )
    if not a:
        a = sub.spawn_actor_from_class(u.SkeletalMeshActor, pos, rot)
        a.set_actor_label(label)
        a.set_folder_path(
            f"NPCs/{x // 32768 + 20}_{y // 32768 + 18}/{info['title'] or 'Residents and creatures'}"
        )
        a.set_editor_property(
            "tags",
            [
                "B01NPC",
                "aCis_" + sid,
                "L2XYZ_" + str(x) + "_" + str(y) + "_" + str(z),
                "Left_" + row["left"],
                "Right_" + row["right"],
            ],
        )
        a.set_actor_scale3d(u.Vector(4, 4, 4))
        c = a.get_component_by_class(u.SkeletalMeshComponent)
        c.set_collision_profile_name("NoCollision")
        c.set_skeletal_mesh_asset(mesh)
        if clip:
            c.set_animation_mode(u.AnimationMode.ANIMATION_SINGLE_NODE)
            c.override_animation_data(clip, True, True, 0.0, 1.0)
        package = a.get_package()
        if not package.get_name().startswith(
            "/Game/__ExternalActors__/L2/Maps/L2World/"
        ):
            raise ValueError(package.get_name())
        packages.append(package)
        if probe:
            log([n for n in dir(a) if "package" in n or "outer" in n])
            log([n for n in dir(u.EditorLoadingAndSavingUtils) if "package" in n])
            log((a.get_actor_bounds(False), c.get_editor_property("animation_data")))
            log(
                [
                    str(p.get_name())
                    for p in u.EditorLoadingAndSavingUtils.get_dirty_map_packages()
                ][:5]
            )
            log(
                [
                    str(p.get_name())
                    for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()
                ][:5]
            )
    report.append(
        {
            "package": a.get_package().get_name(),
            "label": label,
            "geo_z": z * 4,
            "floor": floor,
            "z": target,
        }
    )
if not probe:
    (out / "placement.json").write_text(json.dumps(report, indent=2))
log(len(report))

if save and packages:
    folders = [
        p
        for p in u.EditorLoadingAndSavingUtils.get_dirty_map_packages()
        if p.get_name() not in before
        and p.get_name().startswith("/Game/__ExternalObjects__/L2/Maps/L2World/")
    ]
    log(("saving", len(packages), len(folders)))
    if not u.EditorLoadingAndSavingUtils.save_packages(packages + folders, True):
        raise RuntimeError("NPC save failed")
