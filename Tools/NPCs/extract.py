"""Export only the model and texture sets requested by the resolved island catalog."""

import json
import re
import subprocess
import sys
from functools import lru_cache
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/NPC"
pipeline = Path(sys.argv[1]).resolve()
source = pipeline / "workspace/05_unpacked"
raw = out / "raw"
raw.mkdir(exist_ok=True)


def run(*args):
    r = subprocess.run(
        [str(pipeline / "build/bin/umodel"), "-game=l2", "-path=.", *args],
        cwd=source,
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    return r.stdout.decode(errors="replace")


@lru_cache(None)
def listing(pkg):
    return {
        obj.lower(): (kind, obj)
        for kind, obj in re.findall(
            r"\b(MeshAnimation|SkeletalMesh|Texture|Shader|FinalBlend|StaticMesh) (\S+)",
            run("-list", pkg),
        )
    }


def export(pkg, obj, kind):
    ext = {
        "MeshAnimation": "psa",
        "Texture": "png",
        "SkeletalMesh": "gltf",
        "StaticMesh": "gltf",
    }[kind]
    dest = raw / pkg.split(".")[0] / kind / (obj + "." + ext)
    if not dest.exists():
        log = run(
            "-export",
            "-png",
            *(["-gltf"] if ext == "gltf" else []),
            "-out=" + str(raw),
            pkg,
            obj,
        )
        if not dest.exists():
            files = [
                p
                for p in raw.glob(f"*/{kind}/*.{ext}")
                if p.name.lower() == dest.name.lower()
                and p.parent.parent.name.lower() == dest.parent.parent.name.lower()
            ]
            if not files:
                raise ValueError((obj, log[-150:]))
            dest = files[0]
    return str(dest.relative_to(out))


def resolve(info):
    pkg, mesh = info["mesh"].split(".")
    pkg += ".ukx"
    table = listing(pkg)
    kind, obj = table[mesh.lower()]
    model = export(pkg, obj, kind)
    anim = table.get(re.sub("_m[0-9]+$", "", mesh.lower()) + "_anim")
    if mesh.lower() == "goblin_m00":
        anim = table.get("goblin_animation")
    if mesh.lower() == "elpy_m00":
        anim = table.get("rabbit_anim")
    if mesh.lower() == "a_fishera_mhuman_m00":
        anim = table.get("a_wharfinger_mhuman_anim")
    if mesh.lower() == "alchemic_box_m00":
        anim = table.get("mimic_anim")
    psa = export(pkg, anim[1], anim[0]) if anim else None
    maps = []
    for name in info["textures"]:
        parts = name.split(".")
        pkg = parts[0] + ".utx"
        tex = listing(pkg)
        target = parts[-1].lower()
        options = [
            tex[t]
            for t in (
                target,
                target + "_ori",
                target + "_d",
                target + "_00",
                target + "_sp",
                target.removesuffix("_t00") + "s_specular",
            )
            if t in tex and tex[t][0] == "Texture"
        ]
        if not options:
            raise ValueError(
                (target, [v for k, v in tex.items() if k.startswith(target)][:6])
            )
        maps.append(export(pkg, options[0][1], "Texture"))
    return {"model": model, "psa": psa, "maps": maps}


models = {}
seen = set()
for info in json.loads((out / "catalog.json").read_text()).values():
    key = info.get("key")
    if not key or key in seen:
        continue
    seen.add(key)
    try:
        models[key] = resolve(info)
        if not models[key]["psa"]:
            print("no anim", info["mesh"])
    except (KeyError, ValueError) as e:
        print(key, info["mesh"], e)
# Item slots in live.csv come from aCis. Resolve each item by its server name.
import csv
import xml.etree.ElementTree as ET

items = {
    r[k] for r in csv.DictReader((out / "live.csv").open()) for k in ("left", "right")
} - {"0"}
if len(sys.argv) > 2:
    for path in (Path(sys.argv[2]) / "data/xml/items").glob("*.xml"):
        for entry in ET.parse(path).iter("item"):
            if entry.get("id") not in items:
                continue
            name = entry.get("name").lower().replace(" ", "_")
            name = {
                "short_sword": "small_sword",
                "monster_only_(fishing_rod)": "fishing_rod_npc",
            }.get(name, name)
            suffix = "sh" if name in ("round_shield", "buckler") else "wp"
            texture = "fishing_rod" if name == "fishing_rod_npc" else name
            key = "Item_" + entry.get("id")
            skins = [f"LineageWeaponsTex.{texture}_t00_{suffix}"]
            if suffix == "sh":
                skins.append(f"LineageWeaponsTex.{texture}_t01_sh")
            models[key] = resolve(
                {"mesh": f"LineageWeapons.{name}_m00_{suffix}", "textures": skins}
            )
(out / "assets.json").write_text(json.dumps(models, indent=2))
print("exported", len(models), "of", len(seen) + len(items))
