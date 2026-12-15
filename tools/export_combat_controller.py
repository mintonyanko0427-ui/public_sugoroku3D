"""Export the supplied Joy-Con body and moving stick with Blender.

blender -b --python tools/export_combat_controller.py -- assets/controllers_original/joycon_r.glb
"""
from pathlib import Path
import struct
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from prepare_battle_assets import ASSETS, collect


def write_mesh(path, objects, origin):
    points, faces, colors = collect(objects)
    if not faces:
        raise ValueError(f'No mesh faces for {path.name}')
    with path.open('wb') as out:
        out.write(struct.pack('<4sIIIf', b'IAS1', 1, len(points), len(faces), 1.0))
        out.writelines(struct.pack('<4I', *face) for face in faces)
        out.writelines(struct.pack('<3f', p.x-origin.x, p.z-origin.z, p.y-origin.y) for p in points)
        out.write(struct.pack(f'<{len(colors)}I', *colors))


path = Path(sys.argv[sys.argv.index('--') + 1]).resolve()
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(path))
root = bpy.data.objects['JoyCon_R_Root']
stick = bpy.data.objects['Stick_R']
moving = [obj for obj in stick.children_recursive if obj.type == 'MESH']
rest = [obj for obj in root.children_recursive if obj.type == 'MESH' and obj not in moving]
origin = root.matrix_world.translation
pivot = stick.matrix_world.translation - origin
write_mesh(ASSETS / 'joycon_body.ian', rest, origin)
write_mesh(ASSETS / 'joycon_stick.ian', moving, origin)
print('Stick pivot in engine coordinates:', (pivot.x, pivot.z, pivot.y))
