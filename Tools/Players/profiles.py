"""Stage the local preview's mesh paths and aCis measurements."""

import json
from pathlib import Path

root = Path(__file__).resolve().parents[2]
out = root / "Content/L2/PlayerData"
out.mkdir(exist_ok=True)
db = {
    k.lower(): v
    for k, v in json.loads((root / "Saved/Players/meshes.json").read_text()).items()
}
profiles = json.loads((root / "Saved/NPC/scale_source.json").read_text())["profiles"]
rows = []
for race in ["Fighter", "Magic", "Elf", "DarkElf", "Orc", "Shaman", "Dwarf"]:
    for sex in ["M", "F"]:
        body = sex + race
        meta = next(p for p in profiles.values() if p["body"] == body)
        paths = [
            db.get((race + "/" + body + "_m000_" + part).lower(), "-")
            for part in ("u", "l", "g", "b", "f", "m00_ah", "m00_bh")
        ]
        assert "-" not in paths[:5]
        paths.extend(
            db[(race + "/" + body + "_m001_" + part).lower()] for part in "ulgb"
        )
        rows.append(
            [
                body,
                *[
                    meta[k]
                    for k in ("radius_cm", "half_height_cm", "walk_cm_s", "run_cm_s")
                ],
                *paths,
            ]
        )
(out / "Bodies.tsv").write_text(
    "".join("\t".join(map(str, row)) + "\n" for row in rows)
)
weapons = [
    "broad_sword_m00_wp",
    "buckler_m00_sh",
    "claymore_m00_wp",
    "draconic_bow_m00_wp",
    "short_spear_m00_wp",
    "dagger_m00_wp",
]
(out / "Weapons.txt").write_text(
    "".join(db["lineageweapons/" + n] + "\n" for n in weapons)
)
# Only preview complete mesh groups with all four textures resolved.
skins = json.loads((root / "Saved/Players/skins.json").read_text())
outfits = []
for row in rows:
    body = row[0]
    for i in range(1, 1000):
        keys = [f"{body[1:]}/{body}_m{i:03}_{piece}".lower() for piece in "ulgb"]
        if all(k in skins and k in db for k in keys):
            outfits.append([body, str(i), *[db[k] for k in keys]])
(out / "Outfits.tsv").write_text("".join("\t".join(r) + "\n" for r in outfits))
items = [
    (k, v)
    for k, v in db.items()
    if k.startswith("lineageweapons")
    and k in skins
    and "gracia_soldier_shield" not in k
]
(out / "Items.tsv").write_text("".join(k + "\t" + v + "\n" for k, v in items))
print(len(outfits), "outfits", len(items), "items")
