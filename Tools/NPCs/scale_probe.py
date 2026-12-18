"""Read-only scale checks in L2World after the saved NPC validation."""

import json
import runpy
from pathlib import Path

import unreal as u

context = runpy.run_path(str(Path(__file__).with_name("verify.py")))
actors, world, read, out = [
    context[name] for name in ("actors", "world", "read", "out")
]
source = read("scale_source")
data = {}
for label, a in actors.items():
    if label.startswith(("B01NPC_", "B01Gear_")):
        c = a.get_component_by_class(u.SkeletalMeshComponent)
        m = c.get_skeletal_mesh_asset()
        data[label] = [
            a.get_actor_scale3d().to_tuple(),
            m.get_imported_bounds().box_extent.to_tuple(),
            m.get_imported_bounds().origin.to_tuple(),
        ]
    elif isinstance(a, u.LandscapeProxy) or label.endswith("_BSP"):
        data[label] = [
            a.get_actor_scale3d().to_tuple(),
            a.get_actor_location().to_tuple(),
        ]
    elif label in source["placements"]:
        m = a.static_mesh_component.static_mesh
        if m:
            data[label] = [
                a.get_actor_scale3d().to_tuple(),
                (m.get_bounding_box().max - m.get_bounding_box().min).to_tuple(),
                a.get_actor_location().to_tuple(),
                m.get_name(),
            ]
(out / "bounds.json").write_text(json.dumps(data))
profiles = source["profiles"]
tests = {}
for r, h in sorted({(p["radius_cm"], p["half_height_cm"]) for p in profiles.values()}):
    fails = []
    for p in read("placement"):
        v = actors[p["label"]].get_actor_location()
        sweep = u.SystemLibrary.capsule_trace_single_by_profile(
            world,
            v + u.Vector(0, 0, h + 25),
            v + u.Vector(0, 0, h - 50),
            r,
            h,
            "Pawn",
            False,
            [],
            u.DrawDebugTrace.NONE,
            True,
        )
        t = sweep.to_tuple() if sweep else None
        if not t or t[1] or t[7].z < 0.707 or abs(t[4].z - h - v.z) > 24:
            fails.append(
                [
                    p["label"],
                    "no support"
                    if not t
                    else "overlap"
                    if t[1]
                    else "steep"
                    if t[7].z < 0.707
                    else "offset",
                ]
            )
    tests[f"{r}x{h}"] = fails
(out / "sweeps.json").write_text(json.dumps(tests, indent=2))
u.log_warning("NPCLOG " + str([len(f) for f in tests.values()]))
