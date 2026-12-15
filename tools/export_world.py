"""Export the supplied world as a full-detail game cache.

Run with Blender: blender -b --python tools/export_world.py -- world_assets.zip
"""
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
from zipfile import ZipFile

import bpy


root = Path(__file__).resolve().parents[1]
with ZipFile(sys.argv[sys.argv.index("--") + 1]) as archive:
    glb = archive.read("world_assets/models/world_map_120.glb")
    header = archive.read("world_assets/include/world_map_120.h")

originals = root / "assets" / "maps_original"
originals.mkdir(exist_ok=True)
model = originals / "world_map_120.glb"
model.write_bytes(glb)
(originals / "world_map_120.h").write_bytes(header)

document = json.loads(glb[20:20 + struct.unpack_from("<I", glb, 12)[0]])
materials = {material["name"]: material for material in document["materials"]}
tile_nodes = {
    node["extras"]["tile_index"]: node
    for node in document["nodes"] if "tile_index" in node.get("extras", {})
}

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(model))
objects = {obj.name: obj for obj in bpy.context.scene.objects if obj.type == "MESH"}
assert len(objects) == sum("mesh" in node for node in document["nodes"])


def surface(material):
    pbr = material["pbrMetallicRoughness"]
    extensions = material.get("extensions", {})
    coat = extensions.get("KHR_materials_clearcoat", {})
    strength = extensions.get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1)
    return (
        *pbr["baseColorFactor"], pbr.get("metallicFactor", 1), pbr.get("roughnessFactor", 1),
        *(strength * channel for channel in material.get("emissiveFactor", [0, 0, 0])),
        extensions.get("KHR_materials_specular", {}).get("specularFactor", 1),
        coat.get("clearcoatFactor", 0), coat.get("clearcoatRoughnessFactor", 0),
        int(material["doubleSided"]),
    )


surfaces = {name: surface(material) for name, material in materials.items()}
cache = root / "assets" / "world_map_120.map"
faces = struct.Struct("<30fI")
count = 0
with cache.open("wb") as output:
    output.write(struct.pack("<4sI", b"MAP2", 0))
    for obj in objects.values():
        mesh = obj.data
        mesh.calc_loop_triangles()
        transform = obj.matrix_world
        normal_matrix = transform.to_3x3().inverted().transposed()
        material_surfaces = [surfaces[material.name] for material in mesh.materials]
        for triangle in mesh.loop_triangles:
            vertices = [transform @ mesh.vertices[i].co for i in triangle.vertices]
            normals = [(normal_matrix @ mesh.corner_normals[i].vector).normalized() for i in triangle.loops]
            # Convert Blender's basis to the same Y-up, Z-reflected basis used by the game.
            geometry = [part for vector in vertices + normals for part in (vector.x, vector.z, vector.y)]
            output.write(faces.pack(*geometry, *material_surfaces[triangle.material_index]))
            count += 1
    output.seek(4)
    output.write(struct.pack("<I", count))

expected = sum(
    document["accessors"][primitive["indices"]]["count"] // 3
    for node in document["nodes"] if "mesh" in node
    for primitive in document["meshes"][node["mesh"]]["primitives"]
)
assert count == expected

rows = []
counts = Counter()
tile_pattern = re.compile(r"\{\s*(\d+),\s*TILE_(\w+)\s*,\s*(\d+),\s*\{([^{}]+)\}")
for index, kind, area, position in tile_pattern.findall(header.decode()):
    index, area = int(index), int(area)
    node = tile_nodes[index]
    assert index == len(rows) + 1
    assert (kind, area) == (node["extras"]["tile_type"], node["extras"]["area_id"])
    x, y, z = [float(part.strip().removesuffix("f")) for part in position.split(",")]
    assert all(abs(a - b) < .00011 for a, b in zip((x, y, z), node["translation"]))
    obj = objects[node["name"]]
    top = max((obj.matrix_world @ vertex.co).z for vertex in obj.data.vertices)
    rows.append(f"    {{TILE_{kind}, {area - 1}, {{{x:.4f}f, {top:.7f}f, {-z:.4f}f}}}},")
    counts[kind] += 1

assert counts == {"START": 1, "RED": 19, "BLUE": 20, "HAPPENING": 39,
                  "BATTLE": 19, "MINIGAME": 19, "GATEKEEPER": 2, "GOAL": 1}
(root / "src" / "world_tiles.h").write_text(
    "/* Generated from world_map_120.h and the GLB tile surfaces. */\n"
    "static const struct { TileType type; StageType area; float position[3]; } world_tiles[] = {\n"
    + "\n".join(rows) + "\n};\n", encoding="utf-8")

(originals / "integrity.json").write_text(json.dumps({
    "glb_sha256": hashlib.sha256(glb).hexdigest(),
    "header_sha256": hashlib.sha256(header).hexdigest(),
    "cache_sha256": hashlib.sha256(cache.read_bytes()).hexdigest(),
    "objects": len(objects),
    "triangles": count,
    "tile_counts": counts,
}, indent=2) + "\n", encoding="utf-8")
print(f"World map: {len(objects)} objects, {count} triangles, {len(rows)} tiles. Materials: {len(materials)}.")
