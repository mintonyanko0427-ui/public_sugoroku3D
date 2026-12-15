"""Convert ANM1 game meshes to indexed IAN1 without altering any corner data."""
from pathlib import Path
import struct
import sys

import numpy as np

assets = Path(__file__).resolve().parents[1] / "assets"
header = struct.Struct("<4sIIf")
corner_layout = np.dtype([("v", "<u4", (9,)), ("c", "<u4")])
face_layout = np.dtype([("i", "<u4", (3,)), ("c", "<u4")])

for path in sorted(assets.glob("*.anm")) if not sys.argv[1:] else map(Path, sys.argv[1:]):
    with path.open("rb") as stream:
        magic, frames, faces, duration = header.unpack(stream.read(header.size))
    assert magic == b"ANM1" and path.stat().st_size == header.size + frames*faces*40
    source = np.memmap(path, mode="r", offset=header.size, dtype=corner_layout, shape=(frames, faces))
    animated_colors = not np.all(source["c"] == source[0]["c"])
    # Use float bit patterns so even signed zeros preserve the original corner.
    trajectories = np.empty((faces*3, frames*3), dtype="<u4")
    for frame in range(frames):
        trajectories[:, frame*3:frame*3+3] = source[frame]["v"].reshape(-1, 3)
    unique, remap = np.unique(trajectories, axis=0, return_inverse=True)
    indexed = np.empty(faces, dtype=face_layout)
    indexed["i"] = remap.reshape(-1, 3)
    indexed["c"] = source[0]["c"]
    out = path.with_suffix(".ian")
    with out.open("wb") as stream:
        stream.write(struct.pack("<4sIIIf", b"IAC1" if animated_colors else b"IAN1",
                                 frames, len(unique), faces, duration))
        indexed.tofile(stream)
        for frame in range(frames):
            vertices = unique[:, frame*3:frame*3+3]
            assert np.array_equal(vertices[remap], source[frame]["v"].reshape(-1, 3))
            vertices.tofile(stream)
        if animated_colors:
            source["c"].astype("<u4", copy=False).tofile(stream)
    print(f"{path.name} {faces*3:,} -> {len(unique):,} vertices, {out.stat().st_size:,} bytes", flush=True)
