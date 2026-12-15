"""Convert the four full-pose IAN1 assets to compact IAT1 using the original rig.

Run with Blender: blender -b --python tools/pack_timber.py -- --axe PATH
The input directory must contain the four indexed pawn animations (IAN1).
The tree models can stay in IAN1 format.
"""

import argparse
from pathlib import Path
import struct
import sys

import bpy
from mathutils import Matrix, Vector
import numpy as np

FILES = ("timber_hero", "timber_thief", "timber_tank", "timber_mage")
HEADER = struct.Struct("<4sIIIf")
POSITION_DENOMINATOR = 16384
RIGID_TOLERANCE = 2e-6


def rig_samples(source):
    bpy.ops.wm.open_mainfile(filepath=str(source))
    scene = bpy.context.scene
    scene.frame_set(1)
    rig = next(o for o in scene.objects if o.type == 'ARMATURE')
    depsgraph = bpy.context.evaluated_depsgraph_get()
    objects = [o for o in scene.objects if o.type == 'MESH'
               and not o.hide_render and 'floor' not in o.name.lower()]
    axe = next(o for o in objects if 'axe' in o.name.lower())
    bounds = []
    for obj in objects:
        if obj == axe:
            continue
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        coords = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
        mesh.vertices.foreach_get('co', coords)
        world = np.array(evaluated.matrix_world, dtype=np.float64)
        bounds.append(coords.reshape(-1, 3) @ world[:3, :3].T + world[:3, 3])
        evaluated.to_mesh_clear()
    vertices = np.concatenate(bounds)
    low, high = vertices.min(axis=0), vertices.max(axis=0)
    scale = 1.8 / (high[2] - low[2])
    offset = np.array([(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, low[2]])
    normalize = Matrix.Diagonal((scale, scale, scale, 1))
    normalize.translation = Vector(-offset * scale)
    inverse = normalize.inverted()
    bones = [bone.name for bone in rig.pose.bones]
    initial = {name: (rig.matrix_world @ rig.pose.bones[name].matrix).inverted()
               for name in bones}
    axe_initial = axe.evaluated_get(depsgraph).matrix_world.inverted()
    tables = []
    for sample in range(32):
        age = sample * 2.75 / 31
        f = 1 + 59 * min(age / (59 / 24), 1)
        scene.frame_set(int(f), subframe=f-int(f))
        bpy.context.view_layer.update()
        return_weight = max(0, (age - 59 / 24) / (2.75 - 59 / 24))
        transforms = [np.eye(4)]
        for name in bones:
            transforms.append(np.array(normalize @ (rig.matrix_world @ rig.pose.bones[name].matrix)
                                       @ initial[name] @ inverse))
        current_axe = axe.evaluated_get(bpy.context.evaluated_depsgraph_get()).matrix_world
        transforms.append(np.array(normalize @ current_axe @ axe_initial @ inverse))
        matrices = np.array(transforms) * (1-return_weight) + np.eye(4) * return_weight
        matrices = matrices[:, [0, 2, 1]][:, :, [0, 2, 1, 3]]
        tables.append(matrices)
    tables = np.array(tables, dtype='<f4')
    tables[0] = tables[-1] = np.eye(4, dtype=np.float32)[:3]
    return tables


def find_groups(poses, matrices):
    """Assign a vertex only when a rig transform matches every frame."""
    group_count = matrices.shape[1]
    assignments = np.full(poses.shape[1], group_count, dtype=np.int32)
    # Widely separated frames reject most wrong candidates quickly.
    probe = [8, 16, 24, 3, 29]
    order = probe + [i for i in range(len(poses)) if i not in probe]
    for group in range(group_count):
        candidate = np.flatnonzero(assignments == group_count)
        for frame in order:
            if not len(candidate):
                break
            transform = matrices[frame, group]
            predicted = poses[0, candidate] @ transform[:, :3].T + transform[:, 3]
            error = np.abs(predicted - poses[frame, candidate])
            candidate = candidate[np.all(error <= RIGID_TOLERANCE, axis=1)]
        assignments[candidate] = group
    return assignments


def pack(source, output, matrices):
    with source.open("rb") as stream:
        magic, frames, vertices, faces, duration = HEADER.unpack(stream.read(HEADER.size))
    if (magic != b"IAN1" or frames != len(matrices) or abs(duration - 2.75) > 1e-6
            or source.stat().st_size != HEADER.size + faces*16 + frames*vertices*12):
        raise ValueError(f"Unexpected IAN1 layout or action duration: {source}")
    indices = np.memmap(source, dtype="<u4", mode="r", offset=HEADER.size, shape=(faces, 4))
    poses = np.memmap(source, dtype="<f4", mode="r", offset=HEADER.size+faces*16,
                      shape=(frames, vertices, 3))
    assignments = find_groups(poses, matrices)
    order = np.argsort(assignments, kind="stable")
    remap = np.empty(vertices, dtype=np.uint32)
    remap[order] = np.arange(vertices, dtype=np.uint32)
    output_faces = indices.copy()
    output_faces[:, :3] = remap[indices[:, :3]]
    assert np.array_equal(order[output_faces[:, :3]], indices[:, :3])

    group_sizes = np.bincount(assignments, minlength=matrices.shape[1]+1)
    rigid_groups = np.flatnonzero(group_sizes[:-1])
    ends = np.cumsum(group_sizes[rigid_groups])
    rigid = int(ends[-1])
    rest = poses[0, order[:rigid]]
    sampled = poses[:, order[rigid:]]
    fixed = np.rint(sampled * POSITION_DENOMINATOR).astype(np.int32)
    if fixed.size:
        fixed[-1] = fixed[0]
    deltas = np.diff(fixed, axis=0, prepend=np.zeros_like(fixed[:1]))
    if any(np.any((part < -32768) | (part > 32767)) for part in (fixed, deltas)):
        raise ValueError("16-bit positions or deltas out of range")
    assert np.array_equal(np.cumsum(deltas, axis=0), fixed)

    max_error = float(np.max(np.abs(sampled-fixed/POSITION_DENOMINATOR), initial=0))
    for group, begin, end in zip(rigid_groups, [0, *ends[:-1]], ends):
        transform = matrices[:, group]
        predicted = rest[begin:end] @ transform[:, :, :3].transpose(0, 2, 1)
        predicted += transform[:, None, :, 3]
        error = np.abs(predicted-poses[:, order[begin:end]])
        max_error = max(max_error, float(np.max(error)))
    assert max_error < 3.2e-5, max_error

    with output.open("wb") as stream:
        stream.write(HEADER.pack(b"IAT1", frames, vertices, faces, duration))
        output_faces.astype("<u4", copy=False).tofile(stream)
        stream.write(struct.pack("<I", len(rigid_groups)))
        ends.astype("<u4").tofile(stream)
        matrices[:, rigid_groups].astype("<f4").tofile(stream)
        rest.astype("<f4", copy=False).tofile(stream)
        deltas.astype("<i2").tofile(stream)
    print(f"{source.stem}: {source.stat().st_size:,} -> {output.stat().st_size:,} bytes, "
          f"{rigid:,}/{vertices:,} vertices driven by transforms, "
          f"max position error {max_error:.8f}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    assets = Path(__file__).resolve().parents[1] / "assets"
    parser.add_argument("--axe", type=Path, required=True)
    parser.add_argument("--input", type=Path, default=assets)
    parser.add_argument("--output", type=Path, default=assets)
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    matrices = rig_samples(args.axe)
    for name in FILES:
        pack(args.input / f"{name}.ian", args.output / f"{name}.iat", matrices)


if __name__ == "__main__":
    main()
