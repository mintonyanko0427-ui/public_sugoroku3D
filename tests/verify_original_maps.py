"""Verify the supplied world model and its runtime cache against world_assets.zip."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
from zipfile import ZipFile


root = Path(__file__).resolve().parents[1]
originals = root / "assets" / "maps_original"
report = json.loads((originals / "integrity.json").read_text(encoding="utf-8"))
with ZipFile(sys.argv[1]) as archive:
    glb = archive.read("world_assets/models/world_map_120.glb")
    header = archive.read("world_assets/include/world_map_120.h")

assert glb == (originals / "world_map_120.glb").read_bytes()
assert header == (originals / "world_map_120.h").read_bytes()
assert hashlib.sha256(glb).hexdigest() == report["glb_sha256"]
assert hashlib.sha256(header).hexdigest() == report["header_sha256"]

document = json.loads(glb[20:20 + struct.unpack_from("<I", glb, 12)[0]])
nodes = [node for node in document["nodes"] if "mesh" in node]
triangles = sum(
    document["accessors"][primitive["indices"]]["count"] // 3
    for node in nodes for primitive in document["meshes"][node["mesh"]]["primitives"]
)
assert len(nodes) == report["objects"] and triangles == report["triangles"]

cache = (root / "assets" / "world_map_120.map").read_bytes()
assert struct.unpack_from("<4sI", cache) == (b"MAP2", triangles)
assert len(cache) == 8 + 124 * triangles
assert hashlib.sha256(cache).hexdigest() == report["cache_sha256"]

materials = set()
for material in document["materials"]:
    pbr = material["pbrMetallicRoughness"]
    extensions = material.get("extensions", {})
    coat = extensions.get("KHR_materials_clearcoat", {})
    strength = extensions.get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1)
    materials.add(struct.pack(
        "<12fI", *pbr["baseColorFactor"], pbr.get("metallicFactor", 1), pbr["roughnessFactor"],
        *(strength * channel for channel in material.get("emissiveFactor", [0, 0, 0])),
        extensions.get("KHR_materials_specular", {}).get("specularFactor", 1),
        coat.get("clearcoatFactor", 0), coat.get("clearcoatRoughnessFactor", 0),
        int(material["doubleSided"]),
    ))
assert {cache[offset + 72:offset + 124] for offset in range(8, len(cache), 124)} == materials

supplied_tiles = re.findall(r"\{\s*\d+,\s*TILE_(\w+)\s*,", header.decode())
game_tiles = re.findall(r"\{TILE_(\w+)\s*,", (root / "src" / "world_tiles.h").read_text(encoding="utf-8"))
assert game_tiles == supplied_tiles
assert dict(Counter(supplied_tiles)) == report["tile_counts"]
print(f"Original GLB and header match exactly. {len(nodes)} objects, {triangles} triangles, "
      f"{len(game_tiles)} tiles, and all material settings verified.")
