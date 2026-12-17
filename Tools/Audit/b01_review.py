"""Write sortable local inspection lists from a completed B01 audit."""

import csv
import json
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/B01Audit"
source, editor = [
    json.loads((out / (name + ".json")).read_text()) for name in ("sources", "editor")
]


def write(name, columns, rows):
    with (out / (name + ".csv")).open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(columns.split())
        writer.writerows(rows)


def classify(n):
    c = n["capsule"]
    if not c or not n["hit"]:
        return "missing floor"
    if c["overlap"]:
        return "initial overlap"
    if min(c["normal_z"], n["hit"][1]) < 0.707:
        return "steep"
    # Local screening tolerance only. Never apply this bias to placement.
    if max(abs(n["delta"] - 29), abs(n["geo"] - c["foot_cm"] / 4 - 29)) > 32:
        return "height"
    return "sample passed"


write(
    "spawns",
    "status npc x_l2 y_l2 z_l2 geo_z nswe layers x_cm y_cm z_cm capsule_foot_cm surface",
    (
        [
            classify(n),
            n["npc"],
            *n["xyz"],
            n["geo"],
            n["nswe"],
            n["layers"],
            *(x * 4 for x in n["xyz"]),
            (n["capsule"] or {}).get("foot_cm"),
            (n["capsule"] or {}).get("actor"),
        ]
        for n in sorted(editor["floors"], key=lambda n: classify(n) == "sample passed")
    ),
)
write(
    "support",
    "actor mesh gap_cm x_cm y_cm z_cm nearby_collider",
    (
        [a, m, gap, *xyz, editor["contacts"].get(a, "")]
        for a, m, gap, xyz in sorted(
            editor["unsupported"], key=lambda r: r[2] or float("inf"), reverse=True
        )
    ),
)
uv = []
for path, objects in source["objects"].items():
    for mesh, obj in objects.items():
        if obj["uv_sections"]:
            example = next(
                label
                for label, p in source["placements"].items()
                if p["object_json"] == path and p["mesh"] == mesh
            )
            uv.append(
                [
                    obj["uv"]["uv_on_area_over_1cm2"],
                    obj["uv"].get("point_uv", 0),
                    obj["uv"].get("line_uv", 0),
                    mesh,
                    example,
                    ", ".join(str(obj["slots"][int(k)]) for k in obj["uv_sections"]),
                    json.dumps(obj["uv_sections"]),
                    path,
                ]
            )
write(
    "uv",
    "triangles point_uv line_uv mesh example_actor materials gltf_material_counts manifest",
    sorted(uv, reverse=True),
)
