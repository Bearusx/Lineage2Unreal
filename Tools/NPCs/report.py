"""Reconcile the read-only editor measurements and local source manifests."""

import csv
import json
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/NPC"


def read(name):
    return json.loads((out / (name + ".json")).read_text())


def table(name, rows):
    with (out / (name + ".csv")).open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)


s = read("scale_source")
b = read("bounds")
catalog = read("catalog")
gear = {label: "Item_" + i for label, i, *_ in read("gear")}
tests = read("sweeps")
verified = read("verified")
issues = []


def compare(label, actual, expected, tol):
    err = max(abs(x - y) for x, y in zip(actual, expected, strict=True))
    if err > tol:
        issues.append([label, actual, expected, err])
    return err


measurements = []


def dimensions(key):
    return [y - x for x, y in s["ref"][key]]


for label, (key, scale, pos) in s["placements"].items():
    sc, size, loc, mesh = b[label]
    assert mesh == key.split("|")[1]
    compare(label + " scale", sc, scale, 0.0001)
    compare(label + " location", loc, pos, 0.1)
    error = compare(label + " mesh", size, dimensions(key), 0.1)
    measurements.append(
        {"actor": label, "mesh": mesh, "max_error_cm": round(error, 5), "scale": sc}
    )
table("scenery", measurements)
landscape = [k for k in b if "Landscape" in k]
assert landscape
for l in landscape:
    compare(l, b[l][0], [512, 512, 152], 0.001)
for i in [16, 17]:
    for j in [24, 25]:
        label = f"L2_{i}_{j}_BSP"
        scale, pos = b[label]
        compare(label, scale, [1] * 3, 0.0001)
        compare(label, pos[:2], [(i - 19.5) * 131072, (j - 17.5) * 131072], 0.1)
roster = []


def check_actor(label, key):
    sc, extent, _origin = b[label]
    compare(label + " scale", sc, [4] * 3, 0.0001)
    actual = [2 * x * y for x, y in zip(sc, extent)]
    compare(label + " mesh", actual, dimensions(key), 0.1)
    return round(actual[2], 2)


for label, key in gear.items():
    check_actor(label, key)
for p, r in zip(
    read("placement"), csv.DictReader((out / "live.csv").open()), strict=True
):
    key = catalog[r["id"]]["key"]
    roster.append(
        dict(
            **r,
            label=p["label"],
            mesh_height_cm=check_actor(p["label"], key),
            floor_cm=p["floor"],
            placed_z_cm=p["z"],
        )
    )
table("roster", roster)
table(
    "identity",
    [
        {
            "server_id": k,
            "name": v["name"],
            "title": v["title"],
            "alias": v["alias"],
            "active": v["active"],
            "role_filter": v["role"],
            "client_candidates": v.get("client_candidates"),
            "mesh": v.get("mesh"),
            "textures": v.get("textures"),
            "idle": read_clips.get(v.get("key")),
        }
        for read_clips in [read("clips")]
        for k, v in catalog.items()
    ],
)
table(
    "players",
    [
        dict(
            class_sex=k,
            **v,
            failed_sweeps=len(tests[f"{v['radius_cm']}x{v['half_height_cm']}"]),
        )
        for k, v in s["profiles"].items()
    ],
)
print(
    len(measurements),
    len(landscape),
    len(roster),
    len(gear),
    len(tests),
    len(issues),
    issues[:3],
)
(out / "scale_issues.json").write_text(json.dumps(issues, indent=2))
assert len(roster) == verified["actors"] and len(gear) == verified["gear"]
assert not (issues or any(tests.values()) or verified["issues"] or verified["floors"])
