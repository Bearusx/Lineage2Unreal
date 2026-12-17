"""Flag server cell edges through door panels for review. Does not emulate pathfinding."""

import collections
import itertools
import json
import sys
from pathlib import Path

from b01_sources import ROOT, address, geo_config, read_geo

out = ROOT / "Saved/B01Audit"
editor = json.loads((out / "editor.json").read_text())
_, geo = geo_config(Path(sys.argv[1]))
output = []
for tile, panels in itertools.groupby(sorted(editor["doors"]), key=lambda d: d[0][3:8]):
    requests = collections.defaultdict(set)
    crossings = []
    for label, mesh, profile, hits, location, origin, axis, width in panels:
        x, y, z = [v / 4 for v in origin]
        # Find horizontal/vertical links between server cell centres crossing
        # the panel's centre line, excluding the hinge and outermost 5 percent.
        for i in range(-4, 5):
            for j in range(-4, 5):
                px, py = (x // 16 + i) * 16 + 8, (y // 16 + j) * 16 + 8
                for dx, dy, flag, back in [(16, 0, 1, 2), (0, 16, 4, 8)]:
                    a, b = axis
                    denom = dx * b - dy * a
                    if abs(denom) < 1e-6:
                        continue
                    u = ((x - px) * b - (y - py) * a) / denom
                    along = (px + dx * u - x) * a + (py + dy * u - y) * b
                    if not (0 <= u < 1 and abs(along) < width * 0.45 / 4):
                        continue
                    ends = []
                    for xx, yy in [(px, py), (px + dx, py + dy)]:
                        assert (
                            tile == f"{int(xx // 32768 + 20)}_{int(yy // 32768 + 18)}"
                        )
                        block, cell = address(int(xx) % 32768, int(yy) % 32768)
                        requests[block].add(cell)
                        ends.append((block, cell))
                    crossings.append((label, px, py, z, dx, dy, ends, flag, back))
    cells, _ = read_geo(geo / f"{tile}_conv.dat", tile, requests)
    for label, x, y, z, dx, dy, ends, flag, back in crossings:
        (h, m), (h2, m2) = [
            min(cells[key], key=lambda f: abs(z - f[0])) for key in ends
        ]
        output.append(
            {
                "label": label,
                "edge": [x, y, x + dx, y + dy],
                "heights": [h, h2],
                "flags": [m, m2],
                "open_both": bool(
                    m & flag
                    and m2 & back
                    and abs(h - h2) <= 32
                    and max(abs(z - h), abs(z - h2)) <= 96
                ),
            }
        )
(out / "doors.json").write_text(json.dumps(output, indent=2))
print(
    "edges, open edges, panels, panels with open edges",
    len(output),
    sum(i["open_both"] for i in output),
    len({i["label"] for i in output}),
    len({i["label"] for i in output if i["open_both"]}),
)
