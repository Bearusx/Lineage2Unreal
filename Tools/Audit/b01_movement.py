"""Call the real aCis GeoEngine without starting network listeners or using the game DB."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

from b01_sources import ROOT, TILES, geo_config

server = Path(sys.argv[1]).resolve()
out = ROOT / "Saved/B01Audit"
config, geo = geo_config(server)
routes = []
for i, d in enumerate(json.loads((out / "doors.json").read_text())):
    x, y, a, b = map(int, d["edge"])
    z, h = d["heights"]
    routes.append((f"door-{i}", x, y, z, a, b, h))
editor = json.loads((out / "editor.json").read_text())
for label, _, _, _, _, origin, _, _ in editor["doors"]:
    sweep = editor["door_sweeps"][label]
    (x, y), (a, b) = sweep["ends"]
    z = round((origin[2] - sweep["extent_z"]) / 4 + 29)
    for distance in (40, 48, 56, 64, 80, 96, 112, 128, 144, 160):
        dx = round((a - x) * distance / 96)
        dy = round((b - y) * distance / 96)
        cx, cy = round(origin[0] / 4), round(origin[1] / 4)
        # Sample the centre and both sides inside each 37-unit panel.
        for along in (-12, 0, 12):
            xx = cx - round((b - y) * along / 96)
            yy = cy + round((a - x) * along / 96)
            routes.append(
                (
                    f"panel-{label}-{distance}-{along}",
                    xx - dx,
                    yy - dy,
                    z,
                    xx + dx,
                    yy + dy,
                    z,
                )
            )
for i in range(8):
    x, y = -115840 + i * 16 + 8, 235904 + i * 16 + 8
    for side, (a, b, dx, dy) in enumerate(
        [
            (x, 235912, 0, -16),
            (x, 236024, 0, 16),
            (-115832, y, -16, 0),
            (-115720, y, 16, 0),
        ]
    ):
        routes.append((f"boundary-{i}-{side}", a, b, -4032, a + dx, b + dy, -4032))
routes.extend(
    [
        ("inside", -115744, 235924, -4032, -115792, 235952, -4032),
        ("entrance", -113490, 235526, -3640, -113329, 235327, -3653),
        ("arrival", 48736, 248463, -6162, 48752, 248463, -6162),
        ("departure", -113329, 235327, -3653, -113313, 235327, -3653),
        ("dungeon", 49328, 248416, -5960, 49344, 248416, -5960),
    ]
)
with tempfile.TemporaryDirectory() as work:
    wd = Path(work)
    (wd / "config").mkdir()
    (wd / "cells").mkdir()
    regions = (*TILES, "21_25")
    (wd / "config/geoengine.properties").write_text("\n".join(regions) + "\n")
    for tile in regions:
        if tile not in config.split():
            raise ValueError(f"{tile} disabled")
        name = tile + "_conv.dat"
        (wd / "cells" / name).symlink_to(geo / name)
    (wd / "routes.txt").write_text(
        "".join(" ".join(map(str, row)) + "\n" for row in routes)
    )
    result = subprocess.run(
        [
            "java",
            "-cp",
            str(server / "libs/*"),
            str(Path(__file__).with_name("B01Movement.java").resolve()),
        ],
        cwd=work,
        check=True,
        text=True,
        stdout=subprocess.PIPE,
        timeout=90,
    )
    checked = {}
    heights = {}
    for line in result.stdout.splitlines():
        if line.startswith("HEIGHT "):
            _, name, a, b, z = line.split()
            heights[name] = [int(a), int(b), int(z)]
        if line.startswith("ROUTE "):
            _, name, f, r = line.split()
            checked[name] = [f == "true", r == "true"]
    if len(checked) != len(routes):
        raise ValueError("Incomplete movement results")
    (out / "door-heights.json").write_text(json.dumps(heights, indent=2))
    (out / "movement.json").write_text(json.dumps(checked, indent=2))
    panels = {}
    for label, sweep in editor["door_sweeps"].items():
        valid = [
            k
            for k, (a, b, z) in heights.items()
            if k.startswith("panel-" + label + "-")
            and max(abs(a - z), abs(b - z)) <= 32
        ]
        panels[label] = {
            "same_floor": len(valid),
            "passable": sum(any(checked[k]) for k in valid),
            "pawn_blocked": sweep["blocked_by_panel"] and not sweep["overlap"],
        }
    (out / "panels.json").write_text(json.dumps(panels, indent=2))
    print(
        "Panels to inspect",
        [
            k
            for k, v in panels.items()
            if not v["same_floor"] or v["passable"] or not v["pawn_blocked"]
        ],
    )
    for group in (
        "door",
        "panel",
        "boundary",
        "inside",
        "entrance",
        "dungeon",
        "arrival",
        "departure",
    ):
        values = [v for k, v in checked.items() if k.startswith(group)]
        print(group, len(values), sum(v[0] for v in values), sum(v[1] for v in values))
