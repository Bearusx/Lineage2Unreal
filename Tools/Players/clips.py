"""Resolve each PSA against the imported reference rig and index its original key ranges."""

import json
import math
import re
import struct
from pathlib import Path

out = Path(__file__).resolve().parents[2] / "Saved/Players"
meshes = {
    k.lower(): v for k, v in json.loads((out / "meshes.json").read_text()).items()
}
rigs = {}
for p in (out / "raw").glob("*/SkeletalMesh/*.gltf"):
    pkg = p.parent.parent.name
    k = (pkg + "/" + p.stem).lower()
    if k not in meshes or "gracia_soldier_shield" in k:
        continue
    g = json.loads(p.read_text())
    if not g.get("skins"):
        continue
    rigs[k] = {g["nodes"][i]["name"].lower() for i in g["skins"][0]["joints"]}
rows = []
seen = set()
for psa in sorted((out / "raw").glob("*/MeshAnimation/*.psa")):
    pkg = psa.parent.parent.name
    with psa.open("rb") as f:
        while h := f.read(32):
            chunk, _, size, n = struct.unpack("<20siii", h)
            if chunk.startswith(b"BONENAMES"):
                bones = [
                    f.read(size)[:64].split(b"\0")[0].decode("ascii") for i in range(n)
                ]
            elif chunk.startswith(b"ANIMINFO"):
                clips = [
                    struct.unpack_from("<64s64s4i3f3i", f.read(size)) for i in range(n)
                ]
            elif chunk.startswith(b"ANIMKEYS"):
                offset = f.tell()
                assert size == 32
                break
            else:
                f.seek(size * n, 1)
    body = re.sub("_anim$", "", psa.stem, flags=re.IGNORECASE)
    rig = (pkg + "/" + body + "_m000_u").lower()
    # The second left finger track sits between the right finger and its nub.
    if body == "MFighter" and bones[26:29] == [
        "Bip01_R_Finger0",
        "Bip01_L_Finger01",
        "Bip01_R_Finger0Nub",
    ]:
        assert bones.count("Bip01_L_Finger01") == 2 and "Bip01_R_Finger01" not in bones
        bones[27] = "Bip01_R_Finger01"
    if body == "valakas_buster" and bones == ["body", "eye", "1", "3", "4", "2"]:
        bones = [
            "valakas_buster",
            "eye",
            "eye_sub_01",
            "eye_sub_03",
            "eye_sub_04",
            "eye_sub_02",
        ]
    names = {x.lower() for x in bones}
    if body == "Bow":
        rig = "lineageweapons/draconic_bow_m00_wp"
        assert names == rigs[rig]
    if rig not in rigs:
        candidates = [k for k in rigs if k.startswith(pkg.lower() + "/")]
        if not candidates:
            continue
        rig = max(
            candidates,
            key=lambda k: (len(names & rigs[k]), -len(rigs[k]), body.lower() in k, k),
        )
    match = len(names & rigs[rig])
    print(body, len(clips), match, len(names), rig)
    if match != len(names):
        continue
    bones = [b.replace("$", "_") for b in bones]
    if len(set(bones)) != len(bones):
        # Interchange disambiguates a second identical joint with a stable suffix.
        if body == "Skirt_FMagic":
            rig = "magic/fmagic_m014_l_ad00"
            assert bones[35] == bones[36] == "S_Bone06_03"
            bones[36] = "S_Bone06_03_8e0fcd1d0d2023872122564431a32c8c"
        elif body == "valakas_cutter":
            assert bones[1] == bones[3] == "_"
            bones[3] = "__c1d74eaef19d693ecb2ac9c92284dc8e"
        else:
            raise ValueError(body)
    for c in clips:
        name = c[0].split(b"\0")[0].decode().lower().removesuffix("_" + body.lower())
        name = re.sub("[^a-z0-9_]", "_", name)
        key = body + "/" + name
        if key.lower() in seen:
            key += "_" + str(len(rows))
        seen.add(key.lower())
        rate, first, count = c[-4], c[-2], c[-1]
        assert count > 0 and rate > 0 and (first + count) * len(bones) <= n
        rows.append(
            [
                key,
                psa.relative_to(out),
                meshes[rig],
                "|".join(bones),
                offset + first * len(bones) * 32,
                count,
                rate,
                match,
            ]
        )
# Preserve original valid values. Both damaged variants share the same 38-frame base motion.
base = next(r for r in rows if r[0] == "MFighter/sm_move")
data = bytearray((out / base[1]).read_bytes())
for r in rows:
    if r[0] not in ("MFighter/sm_move_mid", "MFighter/sm_move_low"):
        continue
    assert r[5:] == base[5:] and r[3] == base[3]
    for i in range(0, 32 * r[5] * r[7], 4):
        if not math.isfinite(struct.unpack_from("<f", data, r[4] + i)[0]):
            data[r[4] + i : r[4] + i + 4] = data[base[4] + i : base[4] + i + 4]
for r in rows:
    if r[1] == base[1] or r[0].startswith("MFighter/"):
        r[1] = "MFighter_recovered.psa"
(out / "MFighter_recovered.psa").write_bytes(data)
(out / "clips.tsv").write_text("".join("\t".join(map(str, row)) + "\n" for row in rows))
print(len(rows))
