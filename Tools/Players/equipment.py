"""Resolve single-mesh Classic equipment records against local texture exports."""

import collections
import json
import struct
import sys
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/Players"
s = Path(sys.argv[1]) / "system_en"
raw = (s / "L2GameDataName.dat").read_bytes()
names = []
p = 4
for _ in range(struct.unpack_from("<I", raw)[0]):
    n = struct.unpack_from("<I", raw, p)[0]
    p += 4
    names.append(raw[p : p + n].decode("utf-16-le").rstrip("\0"))
    p += n
parts = {
    k.lower().replace("/", "."): k.lower()
    for k in json.loads((out / "meshes.json").read_text())
}
textures = {
    (p.parent.parent.name + "." + p.stem).lower(): str(p.relative_to(out))
    for ext in ("tga", "png")
    for p in (out / "raw").glob("*/Texture/*." + ext)
}
refs = {}
for i, name in enumerate(names):
    fields = name.lower().split(".")
    refs[i] = textures.get(fields[0] + "." + fields[-1])
matches = {}
for table in ("Armor", "Weapon"):
    data = (s / (table + "grp_Classic.dat")).read_bytes()
    # A single mesh reference followed by a counted array of texture names.
    for i, name in enumerate(names):
        key = parts.get(name.lower())
        if not key or ("weapon" in key) != (table == "Weapon"):
            continue
        needle = b"\x01" + struct.pack("<I", i)
        start = 0
        while (pos := data.find(needle, start)) >= 0:
            start = pos + 5
            if start >= len(data):
                break
            count = data[start]
            if not 1 <= count <= 16 or start + 1 + 4 * count > len(data):
                continue
            paths = [
                refs.get(t) for t in struct.unpack_from(f"<{count}I", data, start + 1)
            ]
            if all(paths):
                matches.setdefault(key, paths)
                break
db = out / "skins.json"
saved = json.loads(db.read_text()) if db.exists() else {}
print(collections.Counter((k in saved, len(v)) for k, v in matches.items()))
(out / "equipment_slots.json").write_text(json.dumps(matches, indent=2))
