"""Regression checks for the Talking Island fixture. Run after the editor, PIE and aCis probes."""

import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from b01_sources import ROOT

out = ROOT / "Saved/B01Audit"
xml = Path(sys.argv[1]) / "data/xml"


def load(name):
    return json.loads((out / (name + ".json")).read_text())


def require(ok, message):
    if not ok:
        raise ValueError(message)


for tile, npc, position in [
    ("16_25", "30427", "-113490;235526;-3646;57800"),
    ("21_25", "30429", "49328;248416;-5952;24576"),
]:
    tree = ET.parse(xml / f"spawnlist/{tile}.xml")
    require(
        len(tree.findall(f".//npc[@id='{npc}'][@pos='{position}']")) == 1,
        f"Check {npc} in {tile}",
    )
    require(
        tree.find(".//npc[@id='30429'][@pos='-115744;235924;-4032;16384']") is None,
        "Isolated duplicate active",
    )
for npc, destination in [
    ("30427", (48736, 248463, -6162)),
    ("30429", (-113329, 235327, -3653)),
]:
    loc = ET.parse(xml / "instantTeleports.xml").find(
        f".//telPosList[@npcId='{npc}']/loc"
    )
    require(
        loc is not None and tuple(int(loc.get(k)) for k in "xyz") == destination,
        f"Check teleport {npc}",
    )
source = load("sources")
require(
    source["shared_vertices"] == 1027 and not source["different_heights"],
    "Landscape seam",
)
for tile, region in source["tiles"].items():
    require(
        not any(region[k] for k in ("missing_or_changed", "extra", "unresolved")), tile
    )
editor = load("editor")
require(not editor["issues"], "Editor asset or collision mismatch")
require(len(editor["floors"]) == 120, "Check fixed spawn count")
for f in [*editor["floors"], editor["return_probe"]]:
    c = f["capsule"]
    require(
        c
        and f["hit"]
        and not c["overlap"]
        and min(c["normal_z"], f["hit"][1]) >= 0.707
        and max(abs(f["delta"] - 29), abs(f["geo"] - c["foot_cm"] / 4 - 29)) <= 32,
        str(f),
    )
play = load("play")
stops = play["stops"]
require(not play.get("error") and len(stops) == 6, "Incomplete PIE route")
require(
    stops[0]["tiles"] == stops[-1]["tiles"]
    and stops[0]["tiles"]["17_25"] > 0
    and [s["entrance"] for s in stops] == [False, False, True, False, False, False],
    "PIE streaming state changed",
)
moves = load("movement")
edges = [v for k, v in moves.items() if k.startswith("boundary-")]
require(len(edges) == 32 and not any(map(any, edges)), "Recheck orphan geodata")
for k in ("inside", "entrance", "arrival", "departure", "dungeon"):
    require(all(moves[k]), f"Check movement at {k}")
panels = load("panels")
require(len(panels) == 24, "Check door count")
for label, p in panels.items():
    require(p["pawn_blocked"] and p["same_floor"] and not p["passable"], label)
print(
    "Passed spawn, teleport, seam, binding, PIE, movement and door regression checks."
)
