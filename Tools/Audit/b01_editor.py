"""Read-only Unreal editor audit. Run after b01_sources.py. Does not save packages."""

import json
import time
from pathlib import Path

import unreal as u

out = (
    Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))
    / "B01Audit"
)
out.mkdir(exist_ok=True)
start = time.perf_counter()
assert u.get_editor_subsystem(u.LevelEditorSubsystem).load_level(
    "/Game/L2/Maps/L2World"
)
world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
wp = u.WorldPartitionBlueprintLibrary
sub = u.get_editor_subsystem(u.EditorActorSubsystem)
descs = wp.get_actor_descs()
tiles = ["16_24", "16_25", "17_24", "17_25"]


def names(tile):
    return [d.guid for d in descs if str(d.label).startswith("L2_" + tile + "_")]


def actors():
    return {a.get_actor_label(): a for a in sub.get_all_level_actors()}


def counts():
    labels = actors()
    return {t: sum(k.startswith("L2_" + t + "_") for k in labels) for t in tiles}


def log(value):
    u.log_warning("B01CHECK " + str(value))


cycles = []
for action in ("load", "unload", "load"):
    t0 = time.perf_counter()
    getattr(wp, action + "_actors")([guid for tile in tiles for guid in names(tile)])
    cycles.append([action, counts(), round(time.perf_counter() - t0, 3)])
log(cycles)
wp.load_actors([d.guid for d in descs])
loaded = actors()
log((len(descs), len(loaded), counts()))
for label, a in loaded.items():
    if "MiniMap" in a.get_class().get_name():
        log((label, a.get_class().get_name(), a.get_actor_bounds(False)))
        if a.get_class().get_name() == "WorldPartitionMiniMap":
            for prop in ["mini_map_world_bounds", "uv_offset", "mini_map_texture"]:
                log((prop, a.get_editor_property(prop)))
            texture = a.get_editor_property("mini_map_texture")
            log(
                (
                    "min alpha",
                    texture.get_editor_property("adjust_min_alpha"),
                    "virtual",
                    texture.get_editor_property("virtual_texture_streaming"),
                )
            )
            export = u.AssetExportTask()
            export.object = texture
            export.automated = True
            export.prompt = False
            export.replace_identical = True
            export.filename = str(out / "minimap.png")
            log(("export", u.Exporter.run_asset_export_task(export)))


def trace(x, y, z, above, below, ignore=()):
    hit = u.SystemLibrary.line_trace_single(
        world,
        u.Vector(x, y, z + above),
        u.Vector(x, y, z - below),
        u.TraceTypeQuery.ECC_VISIBILITY,
        True,
        list(ignore),
        u.DrawDebugTrace.NONE,
        True,
    )
    if not hit:
        return None
    h = hit.to_tuple()
    return (h[5].z, h[7].z, h[9].get_actor_label() if h[9] else "")


source = json.loads((out / "sources.json").read_text())
issues, gaps, doors, floors, meshes = [], [], [], [], {}
door_sweeps = {}
bindings = set()
empty = []
for label, p in source["placements"].items():
    if 0 in p.get("scale", []):
        continue
    a = loaded.get(label)
    c = a.get_component_by_class(u.StaticMeshComponent) if a else None
    mesh = c.get_editor_property("static_mesh") if c else None
    if not mesh or mesh.get_name() != p["mesh"]:
        issues.append([label, "mesh", str(mesh)])
        continue
    info = source["objects"][p["object_json"]][p["mesh"]]
    slots = [m.get_name() if m else None for m in c.get_materials()]
    meshes[mesh.get_path_name()] = slots
    for i, expected in enumerate(info["slots"]):
        if not expected:
            empty.append([mesh.get_name(), i, slots[i : i + 1]])
        if expected and (i >= len(slots) or slots[i] != expected):
            issues.append([label, "slot", i, expected, slots[i : i + 1]])
        elif expected:
            mat = c.get_material(i)
            for param, tex in info["textures"].get(expected, {}).items():
                key = (mat.get_path_name(), param, tex)
                if key in bindings:
                    continue
                bindings.add(key)
                bound = u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(
                    mat, param
                )
                if not bound or bound.get_name() != tex:
                    issues.append(
                        [
                            label,
                            expected,
                            param,
                            tex,
                            bound.get_name() if bound else None,
                        ]
                    )
    if "collide_actors" not in p:
        continue
    profile = str(c.get_collision_profile_name())
    expected = (
        ("BlockAll" if p["block_actors"] or p["block_players"] else "OverlapAll")
        if p["collide_actors"]
        else "NoCollision"
    )
    if profile != expected:
        issues.append([label, "collision", expected, profile])
    origin, extent = a.get_actor_bounds(False)
    bottom = origin.z - extent.z
    if "/Doors/" in p["object_json"]:
        # Count blocking rays across the narrow axis at three heights.
        direction = a.get_actor_right_vector()
        axis = a.get_actor_forward_vector()
        bounds = mesh.get_bounding_box()
        width = (bounds.max.x - bounds.min.x) * abs(a.get_actor_scale3d().x)
        blocked = 0
        for dz in (-0.5, 0, 0.5):
            pos = origin + u.Vector(0, 0, dz * extent.z)
            hit = u.SystemLibrary.line_trace_single(
                world,
                pos - direction * 300,
                pos + direction * 300,
                u.TraceTypeQuery.ECC_VISIBILITY,
                True,
                [],
                u.DrawDebugTrace.NONE,
                True,
            )
            blocked += int(bool(hit) and hit.to_tuple()[9] == a)
        # Sweep from 48 L2 units on each side at panel centre height.
        sweep = u.SystemLibrary.capsule_trace_single_by_profile(
            world,
            origin - direction * 192,
            origin + direction * 192,
            42.0,
            96.0,
            "Pawn",
            False,
            [],
            u.DrawDebugTrace.NONE,
            True,
        )
        door_sweeps[label] = {
            "blocked_by_panel": bool(sweep and sweep.to_tuple()[9] == a),
            "overlap": bool(sweep and sweep.to_tuple()[1]),
            "extent_z": extent.z,
            "ends": [
                [round(v.x / 4), round(v.y / 4)]
                for v in (origin - direction * 192, origin + direction * 192)
            ],
        }
        doors.append(
            [
                label,
                p["mesh"],
                profile,
                blocked,
                p["location_cm"],
                [origin.x, origin.y, origin.z],
                [axis.x, axis.y],
                width,
            ]
        )
    if p["hidden"]:
        continue
    hits = []
    for dx, dy in [(0, 0), (0.65, 0.65), (-0.65, 0.65), (0.65, -0.65), (-0.65, -0.65)]:
        hit = trace(
            origin.x + dx * extent.x, origin.y + dy * extent.y, bottom, 40, 3000, [a]
        )
        if hit:
            hits.append(bottom - hit[0])
    if not hits or min(hits) > 40:
        gaps.append([label, p["mesh"], min(hits) if hits else None, p["location_cm"]])
landing = source["return_landing"]
for npc in [
    *source["spawns"],
    {"id": "return", "xyz": landing, "floors": [(landing[2], None)]},
]:
    x, y, z = npc["xyz"]
    geo, mask = min(npc["floors"], key=lambda f: abs(z - f[0]))
    hit = trace(4 * x, 4 * y, 4 * geo, 80, 900)
    # Probe simple pawn collision independently of the visibility trace.
    sweep = u.SystemLibrary.capsule_trace_single_by_profile(
        world,
        u.Vector(4 * x, 4 * y, 4 * geo + 176),
        u.Vector(4 * x, 4 * y, 4 * geo - 804),
        42.0,
        96.0,
        "Pawn",
        False,
        [],
        u.DrawDebugTrace.NONE,
        True,
    )
    capsule = None
    if sweep:
        h = sweep.to_tuple()
        capsule = {
            "overlap": h[1],
            "foot_cm": h[4].z - 96,
            "normal_z": h[7].z,
            "actor": h[9].get_actor_label() if h[9] else "",
        }
    floors.append(
        {
            "capsule": capsule,
            "npc": npc["id"],
            "xyz": npc["xyz"],
            "geo": geo,
            "nswe": mask,
            "layers": len(npc["floors"]),
            "hit": hit,
            "delta": geo - hit[0] / 4 if hit else None,
        }
    )
return_probe = floors.pop()
# Retest broad bounds flags using mesh vertices. A higher surface can mean
# embedding or an overhead object. Treat these as inconclusive.
unsupported = []
contacts = {}
for label, mesh, _, location in gaps:
    p = source["placements"][label]
    obj = source["objects"][p["object_json"]][mesh]
    a = loaded[label]
    transform = a.get_actor_transform()
    hit_distances = []
    points = [
        u.MathLibrary.transform_location(transform, u.Vector(*local))
        for local in obj["vertices"]
    ]
    bottom = min(pt.z for pt in points)
    for pt in points:
        if pt.z > bottom + 10:
            continue
        floor = trace(pt.x, pt.y, pt.z, 400, 4000, [a])
        if floor:
            hit_distances.append(pt.z - floor[0])
            if hit_distances[-1] <= 40:
                break
    if not hit_distances or min(hit_distances) > 40:
        # Check side attachments and intersections near any vertex. A close
        # collider is evidence for review, not proof of structural support.
        for pt in points:
            hit = u.SystemLibrary.sphere_trace_single(
                world,
                pt,
                pt + u.Vector(0, 0, 0.1),
                8.0,
                u.TraceTypeQuery.ECC_VISIBILITY,
                True,
                [a],
                u.DrawDebugTrace.NONE,
                True,
            )
            if hit and hit.to_tuple()[9]:
                contacts[label] = hit.to_tuple()[9].get_actor_label()
                break
        unsupported.append(
            [label, mesh, min(hit_distances) if hit_distances else None, location]
        )
probes = {}
for f in floors:
    if f["delta"] is not None and abs(f["delta"] - 29) <= 32:
        continue
    x, y, z = f["xyz"]
    probes[str(f["xyz"])] = [
        [i, j, trace(4 * x + i * 64, 4 * y + j * 64, 4 * z, 300, 3000)]
        for i in range(-2, 3)
        for j in range(-2, 3)
    ]
report = {
    "contacts": contacts,
    "unsupported": unsupported,
    "probes": probes,
    "texture_checks": len(bindings),
    "empty": empty,
    "cycles": cycles,
    "counts": counts(),
    "descriptors": len(descs),
    "issues": issues,
    "gap_candidates": gaps,
    "door_sweeps": door_sweeps,
    "doors": doors,
    "floors": floors,
    "return_probe": return_probe,
    "meshes": meshes,
    "seconds": time.perf_counter() - start,
}
(out / "editor.json").write_text(json.dumps(report, indent=2))
log(("done", len(issues), len(gaps), len(doors), len(floors), len(meshes)))
