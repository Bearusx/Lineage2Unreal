"""Limit overlapping local shadows and persist aCis display tags across PIE and cooking."""

import json
import re
from pathlib import Path

import unreal as u

out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))
names = json.loads((out / "NPC/catalog.json").read_text())
save = "-ApplyIsland" in u.SystemLibrary.get_command_line()
assert u.get_editor_subsystem(u.LevelEditorSubsystem).load_level(
    "/Game/L2/Maps/L2World"
)
wp = u.WorldPartitionBlueprintLibrary
wp.load_actors([d.guid for d in wp.get_actor_descs()])
packages = []
lights = []
total = 0


def dirty(a):
    package = a.get_package()
    assert package.get_name().startswith("/Game/__ExternalActors__/L2/Maps/L2World/")
    packages.append(package)
    a.modify()


for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors():
    label = a.get_actor_label()
    if label.startswith("B01NPC_"):
        tags = [str(t) for t in a.tags]
        sid = next(t[5:] for t in tags if t.startswith("aCis_"))
        n = names[sid]
        new = [t for t in tags if not t.startswith(("Display_", "Title_"))] + [
            "Display_" + n["name"],
            "Title_" + n["title"],
        ]
        if new != tags:
            dirty(a)
            a.set_editor_property("tags", new)
        total += 1
    if re.match(r"L2_1[67]_2[45]_", label):
        c = a.get_component_by_class(u.PointLightComponent)
        if c:
            lights.append((a, c))
# Lights in each group have disjoint attenuation spheres, including spot cones.
groups = [[] for _ in range(4)]
before = 0
for a, c in sorted(
    lights,
    key=lambda v: (
        not isinstance(v[1], u.SpotLightComponent),
        -v[1].intensity,
        v[0].get_actor_label(),
    ),
):
    before += c.cast_shadows
    pos = c.get_world_location()
    radius = c.attenuation_radius
    shadow = False
    for group in groups:
        if all((pos - other).length() > radius + r for other, r in group):
            group.append((pos, radius))
            shadow = True
            break
    if c.cast_shadows != shadow:
        dirty(a)
        c.modify()
        c.set_cast_shadows(shadow)
u.log_warning(
    "L2PLAYER "
    + str((total, len(lights), before, [len(g) for g in groups], len(packages)))
)
assert total == 572 and len(lights) >= 64
if save and packages:
    assert u.EditorLoadingAndSavingUtils.save_packages(packages, True)
