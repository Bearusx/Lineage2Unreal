"""Attach server equipment to the corresponding skeleton's weapon sockets."""

import csv
import json
from pathlib import Path

import unreal as u

out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "NPC"


def log(s):
    u.log_warning("NPCLOG " + str(s))


def read(name):
    return json.loads((out / (name + ".json")).read_text())


models = read("imported")
rows = list(csv.DictReader((out / "live.csv").open()))
args = u.SystemLibrary.get_command_line().split()
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
assert level.load_level("/Game/L2/Maps/L2World")
wp = u.WorldPartitionBlueprintLibrary
sub = u.get_editor_subsystem(u.EditorActorSubsystem)
wp.load_actors(
    [
        d.guid
        for d in wp.get_actor_descs()
        if str(d.label).startswith(("B01NPC_", "B01Gear_"))
    ]
)
actors = {a.get_actor_label(): a for a in sub.get_all_level_actors()}
packages = []
snap = u.AttachmentRule.SNAP_TO_TARGET
outcome = []
for info, row in zip(read("placement"), rows, strict=True):
    a = actors[info["label"]]
    c = a.get_component_by_class(u.SkeletalMeshComponent)
    for side, socket in [("left", "Shield-Bone"), ("right", "Sword-Bone")]:
        item = row[side]
        if item == "0":
            continue
        label = info["label"].replace("B01NPC_", "B01Gear_") + "_" + side
        if not c.does_socket_exist(socket):
            log(("Missing socket", label, socket))
            continue
        weapon = actors.get(label)
        mesh = u.load_asset(models["Item_" + item]["SkeletalMesh"][0])
        if not weapon:
            weapon = sub.spawn_actor_from_class(
                u.SkeletalMeshActor, a.get_actor_location(), u.Rotator()
            )
            weapon.set_actor_label(label)
            weapon.set_folder_path(a.get_folder_path())
            weapon.set_editor_property("tags", ["B01Gear", "aCisItem_" + item])
            wc = weapon.get_component_by_class(u.SkeletalMeshComponent)
            wc.set_collision_profile_name("NoCollision")
            wc.set_skeletal_mesh_asset(mesh)
            weapon.attach_to_component(c, socket, snap, snap, snap, False)
            packages.append(weapon.get_package())
        if weapon.get_attach_parent_actor() != a:
            raise RuntimeError("Attachment failed " + label)
        outcome.append(
            (
                label,
                item,
                str(weapon.get_attach_parent_socket_name()),
                weapon.get_package().get_name(),
            )
        )
log(("equipment", len(outcome), "new", len(packages)))
if packages and "-NPCSave" in args:
    assert all(
        p.get_name().startswith("/Game/__ExternalActors__/L2/Maps/L2World/")
        for p in packages
    )
    assert u.EditorLoadingAndSavingUtils.save_packages(packages, True)
(out / "gear.json").write_text(json.dumps(outcome, indent=2))
