"""Read-only Talking Island checks against exported client manifests and aCis L2OFF files."""

import argparse
import collections
import json
import math
import statistics
import struct
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TILES = ("16_24", "16_25", "17_24", "17_25")


def read_geo(path, tile, wanted):
    """Match GeoEngine.loadGeoBlocks, returning every floor at requested cells."""
    data = path.read_bytes()
    if tuple(data[:2]) != tuple(map(int, tile.split("_"))):
        raise ValueError(f"Wrong region header in {path}")
    words = struct.unpack_from(f"<{(len(data) - 18) // 2}h", data, 18)
    cursor = 0
    cells = {}
    kinds = collections.Counter()
    for block in range(65536):
        kind = words[cursor]
        cursor += 1
        requested = wanted.get(block, ())
        if kind == 0:
            kinds["flat"] += 1
            for index in requested:
                cells[block, index] = [(words[cursor], 15)]
            cursor += 2
        elif kind == 64:
            kinds["complex"] += 1
            for index in requested:
                value = words[cursor + index]
                cells[block, index] = [((value & -16) >> 1, value & 15)]
            cursor += 64
        else:
            kinds["multi"] += 1
            for index in range(64):
                count = words[cursor]
                cursor += 1
                if count < 1:
                    raise ValueError(f"Bad layer count in {tile} block {block}")
                if index in requested:
                    cells[block, index] = [
                        ((v & -16) >> 1, v & 15) for v in words[cursor : cursor + count]
                    ]
                cursor += count
    if 18 + cursor * 2 != len(data):
        raise ValueError(f"Unexpected file size in {tile}")
    return cells, kinds


def address(x, y):
    # Input in native client units, including negative X.
    return (x // 128) * 256 + y // 128, ((x // 16) % 8) * 8 + (y // 16) % 8


def check_uv(gltf):
    model = json.loads(gltf.read_text())
    buffers = [(gltf.parent / b["uri"]).read_bytes() for b in model["buffers"]]

    def rows(i):
        a = model["accessors"][i]
        v = model["bufferViews"][a["bufferView"]]
        fmt = struct.Struct(
            "<"
            + {5126: "f", 5125: "I", 5123: "H", 5121: "B"}[a["componentType"]]
            * {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        )
        offset = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = v.get("byteStride", fmt.size)
        return [
            fmt.unpack_from(buffers[v["buffer"]], offset + j * stride)
            for j in range(a["count"])
        ]

    result = collections.Counter()
    positions = set()
    affected = collections.Counter()
    for mesh in model["meshes"]:
        for p in mesh["primitives"]:
            result["sections"] += 1
            if "TEXCOORD_0" not in p["attributes"]:
                result["missing_uv"] += 1
                continue
            verts = rows(p["attributes"]["POSITION"])
            # umodel and the BSP writer store (X, Z, Y). GLTFCore swaps Y/Z without negation.
            positions.update((x * 400, z * 400, y * 400) for x, y, z in verts)
            uv = rows(p["attributes"]["TEXCOORD_0"])
            idx = [i for (i,) in rows(p["indices"])]
            result["nonfinite_uv"] += sum(not math.isfinite(x + y) for x, y in uv)
            for i in range(0, len(idx), 3):
                (a, b), (c, d), (e, f) = (uv[k] for k in idx[i : i + 3])
                result["triangles"] += 1
                if abs((a - e) * (d - f) - (b - f) * (c - e)) < 1e-10:
                    result["zero_area_uv"] += 1
                    r, s, t = [verts[k] for k in idx[i : i + 3]]
                    x, y, z = [a - b for a, b in zip(s, r)]
                    l, m, n = [a - b for a, b in zip(t, r)]
                    if (
                        math.hypot(y * n - z * m, z * l - x * n, x * m - y * l) * 80000
                        > 1
                    ):
                        result["uv_on_area_over_1cm2"] += 1
                        affected[p.get("material")] += 1
                        span = max(abs(a - c), abs(a - e), abs(b - d), abs(b - f))
                        result["point_uv" if span < 1e-6 else "line_uv"] += 1
    # Determine the bottom after instance rotation and scale in the editor.
    candidates = sorted(positions, key=lambda p: (p[2], p[0], p[1]))

    return (
        result,
        candidates,
        affected,
    )


def geo_config(server):
    config = (server / "config/geoengine.properties").read_text()
    props = {
        k.strip(): v.strip()
        for k, v in (
            l.split("=", 1)
            for l in config.splitlines()
            if "=" in l and not l.startswith("#")
        )
    }
    if props["GeoDataType"] != "L2OFF":
        raise ValueError("This audit only handles L2OFF")
    return config, server / props["GeoDataPath"]


def main(workspace, server):
    out = ROOT / "Saved/B01Audit"
    out.mkdir(parents=True, exist_ok=True)
    records, grids, placements, spawns, objects = {}, {}, {}, [], {}
    wanted = {t: collections.defaultdict(set) for t in TILES}
    config, geo = geo_config(server)
    for tile in TILES:
        if tile not in [s.strip() for s in config.splitlines()]:
            raise ValueError(f"{tile} not enabled")
        folder = workspace / "20_normalized/World/Tiles" / tile
        doc = json.loads((folder / "tile.json").read_text())
        raw = json.loads(
            (workspace / "10_raw/World" / tile / "actors.json").read_text()
        )
        source = {
            p["name"]: p["mesh"] for p in raw["static_meshes"] if not p["deleted"]
        }
        placed = {p["actor"]: p["source_mesh"] for p in doc["placements"]}
        records[tile] = {
            "source": len(source),
            "unresolved": doc["unresolved"],
            "missing_or_changed": [k for k in source if placed.get(k) != source[k]],
            "extra": sorted(placed.keys() - source.keys()),
        }
        for p in doc["placements"]:
            if not p["replaced"]:
                placements[f"L2_{tile}_{p['actor']}"] = p
        if doc["bsp"]:
            placements[f"L2_{tile}_BSP"] = {
                "object_json": doc["bsp"]["object_json"],
                "mesh": "SM_BSP_" + tile,
            }
        t = doc["terrain"]
        assert (
            t["vertices"] == [257, 257]
            and t["quad_cm"] == [512, 512]
            and doc["scale_cm_per_unit"] == 4
        )
        grids[tile] = [
            t["origin_cm"][2] + h * t["height_cm_per_step"]
            for h in struct.unpack("<66049H", (folder / t["heights"]).read_bytes())
        ]
        for x in range(256):
            for y in range(256):
                wanted[tile][x * 256 + y].add(0)
        xml = server / "data/xml/spawnlist" / f"{tile}.xml"
        if xml.exists():
            for npc in ET.parse(xml).iter("npc"):
                loc = npc.get("pos", "").split(";")
                if len(loc) < 3:
                    continue
                x, y, z = map(int, loc[:3])
                region = f"{x // 32768 + 20}_{y // 32768 + 18}"
                if region in wanted:
                    block, cell = address(x % 32768, y % 32768)
                    wanted[region][block].add(cell)
                    spawns.append(
                        {"id": npc.get("id"), "xyz": [x, y, z], "tile": region}
                    )
    seams = {}
    for tile, grid in grids.items():
        tx, ty = map(int, tile.split("_"))
        for other, offset, step in [
            (f"{tx + 1}_{ty}", 256, 257),
            (f"{tx}_{ty + 1}", 256 * 257, 1),
        ]:
            if other in grids:
                seams[tile + "-" + other] = max(
                    abs(grid[offset + i * step] - grids[other][i * step])
                    for i in range(257)
                )
        cells, kinds = read_geo(geo / f"{tile}_conv.dat", tile, wanted[tile])
        delta = [
            min(z for z, _ in cells[x * 256 + y, 0]) - grid[y * 257 + x] / 4
            for x in range(256)
            for y in range(256)
        ]
        med = statistics.median(delta)
        records[tile].update(
            blocks=kinds,
            median_delta=med,
            within_32=sum(abs(d - med) <= 32 for d in delta),
        )
        for npc in spawns:
            if npc["tile"] == tile:
                x, y, z = npc["xyz"]
                npc["floors"] = cells[address(x % 32768, y % 32768)]
    return_loc = ET.parse(server / "data/xml/instantTeleports.xml").find(
        ".//telPosList[@npcId='30429']/loc"
    )
    if return_loc is None:
        raise ValueError("Missing Elven Ruins return teleport")
    landing = [int(return_loc.get(k)) for k in ("x", "y", "z")]
    doors = []
    for door in ET.parse(server / "data/xml/doors.xml").iter("door"):
        p = door.find("position")
        if (
            p is not None
            and f"{int(p.get('x')) // 32768 + 20}_{int(p.get('y')) // 32768 + 18}"
            in TILES
        ):
            doors.append(door.attrib)
    for p in placements.values():
        path = p["object_json"]
        obj = objects.setdefault(path, {})
        if p["mesh"] in obj:
            continue
        data = json.loads((workspace / path).read_text())
        m = next(m for m in data["meshes"] if m["ue_name"] == p["mesh"])
        slots = [s["material"] for s in m["slots"]]
        mats = {a["ue_name"]: a for a in data["materials"]}
        uv, base, affected = check_uv(workspace / m["gltf"])
        obj[p["mesh"]] = {
            "slots": slots,
            "uv": uv,
            "vertices": base,
            "uv_sections": affected,
            "missing_materials": sorted(set(slots) - {None} - mats.keys()),
            "textures": {
                n: {
                    param: mats[n][key]["texture"]
                    for param, key in [
                        ("BaseColor", "base_color"),
                        ("Opacity", "opacity"),
                        ("Emissive", "emissive"),
                        ("EmissiveMask", "emissive_mask"),
                    ]
                    if mats[n].get(key)
                    and (
                        param != "Opacity"
                        or mats[n]["kind"] in ("masked", "translucent")
                    )
                }
                for n in slots
                if n in mats
            },
            "missing_textures": [
                t["png"]
                for t in data["textures"]
                if not (workspace / t["png"]).exists()
            ],
            "approximations": {
                n: mats[n]["approximations"]
                for n in slots
                if n in mats and mats[n]["approximations"]
            },
        }
    vertices = {}
    shared = []
    for tile in TILES:
        region = workspace / "20_normalized/World/Landscape" / tile
        x, y = json.loads((region / "region.json").read_text())["first_vertex"]
        for i, z in enumerate(
            struct.unpack("<66049H", (region / "heights.r16").read_bytes())
        ):
            key = x + i % 257, y + i // 257
            if key in vertices:
                shared.append(abs(vertices[key] - z))
            vertices[key] = z
    report = {
        "shared_vertices": len(shared),
        "different_heights": sum(v != 0 for v in shared),
        "max_r16_difference": max(shared),
        "tiles": records,
        "seam_max_cm": seams,
        "server_doors": doors,
        "return_landing": landing,
        "spawns": spawns,
        "objects": objects,
        "placements": placements,
    }
    (out / "sources.json").write_text(json.dumps(report, indent=2))
    print(records, seams, len(spawns), len(doors), len(objects))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("workspace", type=Path)
    parser.add_argument("gameserver", type=Path)
    args = parser.parse_args()
    main(args.workspace, args.gameserver)
