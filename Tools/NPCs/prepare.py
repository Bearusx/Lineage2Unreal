"""Combine client mesh, ordered skins and an original idle clip for UE Interchange."""

import json
import math
import shutil
import struct
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/NPC"


def add_clip(m, buf, path):
    chunks = {}
    with path.open("rb") as f:
        while h := f.read(32):
            name, _, size, n = struct.unpack("<20siii", h)
            chunks[name.rstrip(b"\0")] = (f.read(size * n), size, n)

    def label(b):
        return b.split(b"\0")[0].decode("ascii").lower()

    bones, size, n = chunks[b"BONENAMES"]
    byname = {label(bones[i * size : i * size + 64]): i for i in range(n)}
    info, stride, num = chunks[b"ANIMINFO"]
    clips = {
        label(info[i * stride : i * stride + 64]): struct.unpack_from(
            "<64s64s4i3f3i", info, i * stride
        )
        for i in range(num)
    }
    key = next(
        (
            k
            for k in ("wait", "wait_hand", "wait_1hs", "idle", "spwait01")
            if k in clips
        ),
        None,
    )
    if not key:
        return "no idle"
    clip = clips[key]
    rate, first, count = clip[-4], clip[-2], clip[-1]
    tracks = chunks[b"ANIMKEYS"][0]
    if count < 2 or rate <= 0:
        return "static"

    def store(fmt, values):
        offset = len(buf)
        for v in values:
            buf.extend(struct.pack("<" + "f" * len(v), *v))
        m["bufferViews"].append(
            {"buffer": 0, "byteOffset": offset, "byteLength": len(buf) - offset}
        )
        a = {
            "bufferView": len(m["bufferViews"]) - 1,
            "componentType": 5126,
            "count": count,
            "type": fmt,
        }
        if fmt == "SCALAR":
            a.update(min=[0], max=[(count - 1) / rate])
        m["accessors"].append(a)
        return len(m["accessors"]) - 1

    t = store("SCALAR", [(i / rate,) for i in range(count)])
    anim = {"name": "Wait", "channels": [], "samplers": []}
    missing = []
    for node in m["skins"][0]["joints"]:
        name = m["nodes"][node]["name"].lower()
        if name not in byname:
            missing.append(name)
            continue
        bone = byname[name]
        pos = []
        rot = []
        for f in range(first, first + count):
            x, y, z, a, b, c, d, _ = struct.unpack_from(
                "<8f", tracks, 32 * (f * n + bone)
            )
            pos.append((x * 0.01, z * 0.01, -y * 0.01))
            q = (a, c, -b, d if node == m["skins"][0]["joints"][0] else -d)
            length = math.hypot(*q)
            if length < 1e-6:
                raise ValueError(name)
            rot.append(tuple(x / length for x in q))
        for attr, fmt, values in [
            ("translation", "VEC3", pos),
            ("rotation", "VEC4", rot),
        ]:
            anim["channels"].append(
                {
                    "sampler": len(anim["samplers"]),
                    "target": {"node": node, "path": attr},
                }
            )
            anim["samplers"].append(
                {"input": t, "output": store(fmt, values), "interpolation": "LINEAR"}
            )
    if len(missing) > len(m["skins"][0]["joints"]) / 3:
        return f"unmatched {len(missing)}"
    m["animations"] = [anim]
    return key


def prepare(key, item):
    src = out / item["model"]
    m = json.loads(src.read_text())
    dest = out / "prepared" / key
    dest.mkdir(parents=True, exist_ok=True)
    buf = bytearray((src.parent / m["buffers"][0]["uri"]).read_bytes())
    if len(m["materials"]) != len(item["maps"]):
        raise ValueError((key, len(m["materials"]), len(item["maps"])))
    m["images"] = []
    m["textures"] = []
    for i, tex in enumerate(item["maps"]):
        name = f"T_{key}_{i}"
        shutil.copyfile(out / tex, dest / (name + ".png"))
        m["images"].append({"name": name, "uri": name + ".png"})
        m["textures"].append({"source": i, "name": name})
        m["materials"][i] = {
            "name": f"M_{key}_{i}",
            "alphaMode": "MASK",
            "alphaCutoff": 0.35,
            "doubleSided": True,
            "pbrMetallicRoughness": {
                "baseColorTexture": {"index": i},
                "metallicFactor": 0,
                "roughnessFactor": 0.72,
            },
        }
    clip = add_clip(m, buf, out / item["psa"]) if item["psa"] else "static"
    m["buffers"][0].update(uri="mesh.bin", byteLength=len(buf))
    (dest / "mesh.bin").write_bytes(buf)
    (dest / (key + ".gltf")).write_text(json.dumps(m))
    return clip


clips = {}
for k, item in json.loads((out / "assets.json").read_text()).items():
    clips[k] = prepare(k, item)
print(len(clips), clips)
(out / "clips.json").write_text(json.dumps(clips, indent=2))
