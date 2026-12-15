"""Run with Blender: --python tools/prepare_battle_assets.py -- enemy_assets.zip SE_DIRECTORY."""
import math
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import wave
from zipfile import ZipFile

import aud
import bpy
from mathutils import Vector


ASSETS = Path(__file__).resolve().parents[1] / 'assets'
MODELS = ('slime', 'shinigami', 'iron_golem', 'last_ghost', 'blue_ghost', 'yami_no_ou')
SWIPE_BONES = {'last_ghost': ('Arm.L', 'Arm.R')}


def shade_corner(normal, material):
    base, metal, rough, specular, coat, coat_rough, emission = material
    view = Vector((0, -1, .26)).normalized()
    color = [c * .50 for c in base]
    lights = ((Vector((-.45, -.65, .78)).normalized(), .72),
              (Vector((.78, .28, .45)).normalized(), .38))
    for light, strength in lights:
        diffuse = max(0, normal.dot(light))
        half = (light + view).normalized()
        facing = max(0, normal.dot(half))
        sheen = facing ** min(180, 2 / max(rough, .075) ** 2)
        coating = coat * facing ** min(240, 2 / max(coat_rough, .06) ** 2)
        for i, channel in enumerate(base):
            reflectance = .08 * specular * (1-metal) + channel * metal
            color[i] += strength * diffuse * (
                channel*(1-.52*metal) + 4*reflectance*sheen + .19*coating)
    def srgb(value):
        value = max(0, min(1, value))
        return 12.92*value if value <= .0031308 else 1.055*value**(1/2.4)-.055
    channels = [round(255*srgb(c + .47*e/(1+.33*e))) for c, e in zip(color, emission)]
    return channels[0]<<16 | channels[1]<<8 | channels[2]


def surface(material):
    node = next((n for n in material.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None) if material and material.node_tree else None
    if not node:
        return (.55,.55,.55), 0, .5, .5, 0, .3, (0,0,0)
    def value(key):
        return node.inputs[key].default_value
    return (tuple(value('Base Color')[:3]), value('Metallic'), value('Roughness'),
            value('Specular IOR Level'), value('Coat Weight'), value('Coat Roughness'),
            tuple(c*value('Emission Strength') for c in value('Emission Color')[:3]))


def collect(objects, claw_group=None):
    vertices, faces, colors = [], [], []
    graph = bpy.context.evaluated_depsgraph_get()
    for obj in objects:
        evaluated = obj.evaluated_get(graph)
        mesh = evaluated.to_mesh()
        mesh.calc_loop_triangles()
        offset = len(vertices)
        points = [evaluated.matrix_world @ v.co for v in mesh.vertices]
        vertices.extend(points)
        normal_transform = evaluated.matrix_world.to_3x3().inverted().transposed()
        materials = [(surface(m), bool(m and not m.use_backface_culling)) for m in mesh.materials]
        claw = obj.vertex_groups.get(claw_group) if claw_group else None
        if claw_group:
            claw_vertices = {v.index for v in mesh.vertices if claw and
                             any(g.group == claw.index and g.weight > .5 for g in v.groups)}
        for tri in mesh.loop_triangles:
            a, b, c = tri.vertices
            if claw_group and not {a,b,c} <= claw_vertices:
                continue
            material, two_sided = materials[tri.material_index] if tri.material_index < len(materials) else (surface(None), True)
            # Changing from Blender's Z-up basis to Y-up reverses winding.
            faces.append((offset+c, offset+b, offset+a, two_sided))
            for loop in reversed(tri.loops):
                normal = (normal_transform @ mesh.corner_normals[loop].vector).normalized()
                colors.append(shade_corner(normal, material))
        evaluated.to_mesh_clear()
    if claw_group:
        indices=sorted({index for face in faces for index in face[:3]})
        remap={old:new for new,old in enumerate(indices)}
        vertices=[vertices[i] for i in indices]
        faces=[(remap[a],remap[b],remap[c],sided) for a,b,c,sided in faces]
    return vertices, faces, colors


def write_model(name, frames, centered=False):
    points, faces, _ = frames[0]
    lo = [min(p[i] for p in points) for i in range(3)]
    hi = [max(p[i] for p in points) for i in range(3)]
    scale = 1.35/max(hi[i]-lo[i] for i in range(3)) if centered else min(
        1.85 / (hi[2]-lo[2]), 2.8 / max(hi[0]-lo[0], hi[1]-lo[1]))
    cx, cy = (lo[0]+hi[0])/2, (lo[1]+hi[1])/2
    z_origin=(lo[2]+hi[2])/2 if centered else lo[2]
    with (ASSETS / f'enemy_{name}.ian').open('wb') as out:
        out.write(struct.pack('<4sIIIf', b'IAS1', len(frames), len(points), len(faces), .5))
        out.writelines(struct.pack('<4I', *face) for face in faces)
        for points, posed_faces, _ in frames:
            assert posed_faces == faces
            out.writelines(struct.pack('<3f', (x-cx)*scale, (z-z_origin)*scale, (y-cy)*scale)
                           for x, y, z in points)
        for _, _, colors in frames:
            out.write(struct.pack(f'<{len(colors)}I',*colors))
    print(name, len(points), len(faces), len(frames), flush=True)


def export(model, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    objects = [o for o in bpy.context.scene.objects if o.type == 'MESH' and o.name.startswith('Mesh_')]
    assert objects, path
    armature = next(o for o in bpy.context.scene.objects if o.type == 'ARMATURE')
    bones = [armature.pose.bones[name] for name in SWIPE_BONES.get(model, ())]
    for bone in bones:
        bone.rotation_mode = 'XYZ'
    frames=[collect(objects)]
    if bones:
        write_model('last_ghost_claw',[collect(objects,'Claw.L')],centered=True)
        for i in range(1,9):
            reach = math.sin(math.pi*i/8)
            for side,bone in enumerate(bones):
                bone.rotation_euler.x=-.33*reach
                bone.rotation_euler.z=(.18 if side else -.18)*reach
            bpy.context.view_layer.update()
            frames.append(collect(objects))
    write_model(model,frames)


def prepare_effect(path, onset_level, normalize):
    with wave.open(str(path), 'rb') as audio:
        params = audio.getparams()
        samples = list(struct.unpack(f'<{params.nframes}h', audio.readframes(params.nframes)))
    block = params.framerate // 200  # Inspect the first audible attack in 5 ms blocks.
    levels = [sum(value * value for value in samples[i:i+block])
              for i in range(0, len(samples), block)]
    threshold = max(levels) * onset_level ** 2
    onset = next(i * block for i, level in enumerate(levels) if level >= threshold)
    fade = params.framerate // 1500  # Soften the cut without adding silence before it.
    samples = samples[onset:]
    peak = max(abs(value) for value in samples)
    if not peak:
        return
    gain = 0.70 * 32767 / peak if normalize else 1
    for i, value in enumerate(samples):
        samples[i] = round(value * gain * min(i / fade, 1))
    with wave.open(str(path), 'wb') as audio:
        audio.setparams(params)
        audio.writeframes(struct.pack(f'<{len(samples)}h', *samples))


def export_sounds(sounds):
    effects=(('StartSE1.mp3','se_start.wav',.30,True),('ChooseButton1.mp3','se_focus.wav',.10,True),
             ('SerectButton1.mp3','se_mode.wav',.10,True),('Moving_Character.mp3','se_step.wav',.10,False))
    for source, output, onset_level, normalize in effects:
        path = ASSETS / output
        sound=aud.Sound.file(str(sounds/source))
        sound.write(str(path),22050,1,aud.FORMAT_S16,aud.CONTAINER_WAV,aud.CODEC_PCM,0,4096)
        prepare_effect(path, onset_level, normalize)
        print(output,flush=True)


def main():
    archive, sounds = map(Path, sys.argv[sys.argv.index('--')+1:])
    with ZipFile(archive) as source, TemporaryDirectory(dir=ASSETS.parent) as folder:
        for i, model in enumerate(MODELS, 1):
            name = f'{i:02d}_{model}.glb'
            path = Path(folder) / name
            path.write_bytes(source.read(f'enemy_assets/models/{name}'))
            export(model, path)
    export_sounds(sounds)


if __name__ == '__main__':
    main()
