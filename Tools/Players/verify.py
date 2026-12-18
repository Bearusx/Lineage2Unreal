"""Audit saved paths and smoke-test results without starting another editor."""

import csv
import json
import re
from pathlib import Path

root = Path(__file__).resolve().parents[2]
out = root / "Saved/Players"
content = root / "Content"
data = content / "L2/PlayerData"


def asset(path):
    assert path.startswith("/Game/"), path
    package = content / (path.split(".")[0][6:] + ".uasset")
    assert package.is_file() and package.stat().st_size > 0, package


meshes = json.loads((out / "meshes.json").read_text())
skins = json.loads((out / "skins.json").read_text())
for path in meshes.values():
    asset(path)
for file in ("Bodies.tsv", "Weapons.txt", "Outfits.tsv", "Items.tsv"):
    for row in (data / file).read_text().splitlines():
        for path in row.split("\t"):
            if path.startswith("/Game/"):
                asset(path)
bodies = {r.split("\t")[0] for r in (data / "Bodies.tsv").read_text().splitlines()}
clips = set()
with (out / "animations.csv").open("w", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(["rig", "action", "frames", "fps", "source", "reference"])
    for row in (out / "clips.tsv").read_text().splitlines():
        name, source, ref, _, _, count, rate, _ = row.split("\t")
        asset("/Game/L2/Characters/Players/Animations/" + name)
        rig, action = name.split("/")
        writer.writerow([rig, action, count, rate, source, ref])
        clips.add((rig, action))
with (out / "equipment.csv").open("w", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(["key", "preview_texture", "asset"])
    for key, path in meshes.items():
        writer.writerow([key, skins.get(key.lower(), ""), path])
log = (out / "game.log").read_text()
assert len(bodies) == 14 and set(re.findall(r"L2PLAYER test (\w+) run_", log)) == bodies
assert "Error:" not in log and "[VSM]" not in log and "Fatal error" not in log
assert "L2PLAYER bow playback 1" in log
assert "L2PLAYER yaw drift 0.000" in log
match = re.search(r"destination residual ([\d.]+) cm remaining 0", log)
assert match and float(match[1]) < 32
for body in bodies:
    for action in ("walk_hand", "run_hand", "wait_hand", "social_dance", "atk01_hand"):
        assert (body, action) in clips
print(
    len(meshes),
    "meshes",
    len(skins),
    "default skins",
    len(clips),
    "clips",
    sum(b in bodies for b, a in clips),
    "body clips",
    match[1],
    "cm residual",
)
