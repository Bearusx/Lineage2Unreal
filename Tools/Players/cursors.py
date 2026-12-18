"""Decode the client's embedded Windows cursor resources and their original hot spots."""

import io
import struct
import sys
from pathlib import Path

import pefile
from PIL import Image

out = Path(__file__).resolve().parents[2] / "Saved/Players/cursors"
out.mkdir(exist_ok=True)
for mod in ["WinDrv", "NWindow"]:
    p = pefile.PE(str(Path(sys.argv[1]) / (mod + ".dll")), fast_load=True)
    p.parse_data_directories(directories=[2])
    res = {}
    for group in p.DIRECTORY_ENTRY_RESOURCE.entries:
        if group.id not in (1, 12):
            continue
        for e in group.directory.entries:
            d = e.directory.entries[0].data.struct
            res[group.id, e.id] = p.get_data(d.OffsetToData, d.Size)
    for (kind, num), group in res.items():
        if kind != 12:
            continue
        data = res[1, struct.unpack_from("<H", group, 18)[0]]
        x, y, _, w, h, planes, bits = struct.unpack_from("<HHIIIHH", data)
        h //= 2
        print(mod, num, x, y, w, h, bits)
        ico = (
            struct.pack("<HHHBBBBHHII", 0, 1, 1, w, h, 0, 0, 1, bits, len(data) - 4, 22)
            + data[4:]
        )
        Image.open(io.BytesIO(ico)).save(out / f"{mod}_{num}.png")
