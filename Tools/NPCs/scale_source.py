"""Generate reference dimensions from local client glTF geometry and server templates."""

import json
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/NPC"
pipeline, server = (Path(x).resolve() for x in sys.argv[1:])
workspace = pipeline / "workspace"
root = server / "data/xml"


def bounds(path):
    g = json.loads(path.read_text())
    pos = [
        g["accessors"][p["attributes"]["POSITION"]]
        for m in g["meshes"]
        for p in m["primitives"]
    ]
    pos = [a for a in pos if a["count"] > 0]
    return [
        (min(a["min"][i] for a in pos) * 400, max(a["max"][i] for a in pos) * 400)
        for i in [0, 2, 1]
    ]


profiles = {}
for path in sorted((root / "classes").glob("*.xml")):
    race = path.stem
    pkg = {
        "humanFighter": "Fighter",
        "humanMystic": "Magic",
        "orcFighter": "Orc",
        "orcMystic": "Shaman",
        "dwarfFighter": "Dwarf",
    }.get(race, "DarkElf" if race.startswith("dark") else "Elf")
    for sex, suffix in [("M", ""), ("F", "Female")]:
        body = sex + pkg
        models = out / "bodies" / pkg / "SkeletalMesh"
        parts = []
        for part in [*"bulgf", "h", "m00_ah", "m00_bh"]:
            name = body + "_m000_" + part
            if not (models / (name + ".gltf")).exists():
                subprocess.run(
                    [
                        pipeline / "build/bin/umodel",
                        "-game=l2",
                        "-path=.",
                        "-export",
                        "-gltf",
                        "-out=" + str(out / "bodies"),
                        pkg,
                        name,
                    ],
                    cwd=workspace / "05_unpacked",
                    stdout=subprocess.DEVNULL,
                    check=part in "bulgf",
                )
            if not (models / (name + ".gltf")).exists() and part in [
                "h",
                "m00_ah",
                "m00_bh",
            ]:
                continue
            parts.append(bounds(models / (name + ".gltf"))[2])
        for c in ET.parse(path).findall("class"):
            d = {k: v for s in c.findall("set") for k, v in s.attrib.items()}
            profiles[d["id"] + "_" + sex] = {
                "race": race,
                "body": body,
                "height_cm": round(
                    max(p[1] for p in parts) - min(p[0] for p in parts), 2
                ),
                "radius_cm": 4 * float(d["radius" + suffix]),
                "half_height_cm": 4 * float(d["height" + suffix]),
                "walk_cm_s": 4 * float(d["walkSpd"]),
                "run_cm_s": 4 * float(d["runSpd"]),
            }
assets = json.loads((out / "assets.json").read_text())
ref = {k: bounds(out / v["model"]) for k, v in assets.items()}
placements = {}
for tile in ("16_24", "16_25", "17_24", "17_25"):
    doc = json.loads(
        (workspace / "20_normalized/World/Tiles" / tile / "tile.json").read_text()
    )
    assert doc["scale_cm_per_unit"] == 4 and doc["terrain"]["quad_cm"] == [512, 512]
    for p in doc["placements"]:
        if p["replaced"] or 0 in p["scale"]:
            continue
        key = p["object_json"] + "|" + p["mesh"]
        placements[f"L2_{tile}_{p['actor']}"] = [key, p["scale"], p["location_cm"]]
        if key not in ref:
            obj = json.loads((workspace / p["object_json"]).read_text())
            mesh = next(m for m in obj["meshes"] if m["ue_name"] == p["mesh"])
            ref[key] = bounds(workspace / mesh["gltf"])
(out / "scale_source.json").write_text(
    json.dumps({"profiles": profiles, "ref": ref, "placements": placements}, indent=2)
)
print(len(profiles), len(ref))
