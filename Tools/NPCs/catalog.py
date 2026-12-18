"""Resolve aCis identities from names and roles, never by numerical client/server equality."""

import collections
import csv
import json
import struct
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/NPC"
root = Path(sys.argv[1])
xml = Path(sys.argv[2]) / "data/xml"
s = root / "system_en"
raw = (s / "L2GameDataName.dat").read_bytes()
names = []
p = 4
for _ in range(struct.unpack_from("<I", raw)[0]):
    n = struct.unpack_from("<I", raw, p)[0]
    p += 4
    names.append(raw[p : p + n].decode("utf-16-le").rstrip("\0"))
    p += n
data = (s / "Npcgrp_Classic.dat").read_bytes()
defs = {
    int(n.get("id")): n
    for f in (xml / "npcs").glob("*.xml")
    for n in ET.parse(f).iter("npc")
    if n.get("id")
}
makers = [
    m
    for t in ("16_24", "16_25", "17_25")
    for m in ET.parse(xml / f"spawnlist/{t}.xml").iter("npcmaker")
]
ids = {int(d.get("id")) for m in makers for d in m.iter("npc")}


def read_names(path):
    d = path.read_bytes()
    p = 4

    def get():
        nonlocal p
        n = d[p]
        p += 1
        wide = n & 128
        n = n & 127
        if n & 64:
            n = (n & 63) + (d[p] << 6)
            p += 1
        if wide:
            n *= 2
        text = d[p : p + n]
        p += n
        if wide:
            return text.decode("utf-16-le").rstrip(chr(0))
        return text.rstrip(b"\0").decode("cp1252", errors="replace")

    rows = {}
    for _ in range(struct.unpack_from("<I", d)[0]):
        key = struct.unpack_from("<I", d, p)[0]
        p += 4
        rows[key] = (get(), get())
        p += 4
    return rows


def group(key):
    i = 0
    while (i := data.find(struct.pack("<H", key), i + 1)) >= 0:
        if i + 11 >= len(data):
            break
        a, b, n = struct.unpack_from("<IIB", data, i + 2)
        if (
            max(a, b) >= len(names)
            or n > 20
            or not names[a].lower().startswith("lineage")
        ):
            continue
        if not names[b].lower().startswith("lineage") and names[b] != "None":
            continue
        ts = [struct.unpack_from("<I", data, i + 11 + j * 4)[0] for j in range(n)]
        if all(t < len(names) for t in ts):
            return names[b], tuple(names[t] for t in ts)


# Repeated names require a role, race or physical variant. Keep these decisions in the report.
roles = {
    "wolf": "wolf",
    "spirit_of_mirrors1": "poison_toad",
    "spirit_of_mirrors2": "orc_fighter",
    "spirit_of_mirrors3": "werewolf",
    "carl": "a_fighterguild_teacher_mhuman",
    "doff": "a_mageguild_teacher_mhuman",
    "rylith": "a_common_people_felf",
    "guide_human_cnacelot": "a_sanctuary_teacher_mhuman",
    "bowman": "a_guard_mhuman",
    "moveguard_human": "a_guard_mhuman",
    "ticket_seller_human": "a_casino_mhuman",
    "event_teleporter_a": "cutie_cat",
    "obelisk": "heroes_obelisk_human",
    "event_human": "a_maida_fhuman",
    "adventurer_agent_town_01": "a_fighterguild_teacher_fhuman",
    "adventurer_agent_town_02": "a_common_peoplea_mhuman",
}


def norm(n):
    return " ".join(n.split()).casefold()


rev = collections.defaultdict(list)
for key, (a, b) in read_names(s / "NpcName_Classic-eu.dat").items():
    rev[norm(a), norm(b)].append(key)
rows = list(csv.DictReader((out / "live.csv").open()))
counts = collections.Counter(int(r["id"]) for r in rows)
models = {}
result = {}
for server_id in sorted(ids | counts.keys()):
    n = defs[server_id]
    alias = n.get("alias")
    choices = collections.defaultdict(list)
    for k in rev[norm(n.get("name")), norm(n.get("title", ""))]:
        g = group(k)
        if not g:
            continue
        if alias in roles and g[0].split(".")[-1].lower() != roles[alias] + "_m00":
            continue
        if alias == "adventurer_agent_town_01" and ".GD_35_scenario." not in g[1][0]:
            continue
        choices[g].append(k)
    info = {
        "name": n.get("name"),
        "title": n.get("title"),
        "alias": alias,
        "active": counts[server_id],
        "role": roles.get(alias),
    }
    result[server_id] = info
    if len(choices) != 1:
        print("Review", alias, list(choices)[:2])
        continue
    (mesh, textures), keys = next(iter(choices.items()))
    info["client_candidates"] = keys
    if mesh == "None":
        info["no_mesh"] = True
        continue
    key = models.setdefault((mesh, textures), f"Appearance_{len(models):03d}")
    info.update(mesh=mesh, textures=textures, key=key)
(out / "catalog.json").write_text(json.dumps(result, indent=2))
print(len(rows), len(counts), len(result), len(models))
