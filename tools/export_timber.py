"""Bake the supplied axe action and transfer its body/arm movement to other pawns.
No polygon decimation. Original files remain unchanged. Run with Blender.
"""
import sys, argparse
import bpy, numpy as np, struct, json, shutil, math
from pathlib import Path
from mathutils import Matrix,Vector
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'assets'
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--axe',type=Path,required=True)
parser.add_argument('--trees',type=Path,required=True)
parser.add_argument('--arms',type=Path,required=True)
parser.add_argument('--tank-only',action='store_true')
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
INPUT=args.trees;ARMS=args.arms
FRAMES=32;DURATION=2.75
original=args.axe
originals=OUT/'timber_original';originals.mkdir(exist_ok=True)
shutil.copy2(original,originals/original.name)
for p in INPUT.glob('*.glb'):shutil.copy2(p,originals/p.name)
def meshes():return [o for o in bpy.context.scene.objects if o.type=='MESH' and not o.hide_render and 'floor' not in o.name.lower()]
def geometry(o):
 ev=o.evaluated_get(bpy.context.evaluated_depsgraph_get());m=ev.to_mesh();m.calc_loop_triangles()
 v=np.empty(len(m.vertices)*3,dtype=np.float32);m.vertices.foreach_get('co',v);v=v.reshape(-1,3)
 mat=np.array(ev.matrix_world);v=v@mat[:3,:3].T+mat[:3,3]
 ind=np.empty(len(m.loop_triangles)*3,dtype=np.int32);m.loop_triangles.foreach_get('vertices',ind);ind=ind.reshape(-1,3)
 mids=np.empty(len(m.loop_triangles),dtype=np.int32);m.loop_triangles.foreach_get('material_index',mids)
 palette=[]
 for material in m.materials:
  c=material.diffuse_color[:3] if material else (.5,.5,.5)
  if material and material.use_nodes:
   n=next((n for n in material.node_tree.nodes if n.type=='BSDF_PRINCIPLED'),None)
   if n:c=n.inputs['Base Color'].default_value[:3]
  rgb=np.clip(np.array(c)**(1/2.2)*255,0,255).astype(np.uint32);palette.append(int(rgb[0]<<16|rgb[1]<<8|rgb[2]))
 colors=np.array(palette or [0x888888],dtype=np.uint32)[np.minimum(mids,max(0,len(palette)-1))]
 if m.color_attributes:
  attr=m.color_attributes.active_color or m.color_attributes[0]
  values=np.array([item.color[:3] for item in attr.data])
  loops=np.empty(len(m.loop_triangles)*3,dtype=np.int32);m.loop_triangles.foreach_get('loops',loops)
  vi=ind if attr.domain=='POINT' else loops.reshape(-1,3)
  vertex_rgb=np.clip(values[vi].mean(axis=1)**(1/2.2)*255,0,255).astype(np.uint32)
  for material_index,material in enumerate(m.materials):
   if material and material.use_nodes and any(n.type=='VERTEX_COLOR' for n in material.node_tree.nodes):
    use=mids==material_index;colors[use]=(vertex_rgb[use,0]<<16)|(vertex_rgb[use,1]<<8)|vertex_rgb[use,2]
 ev.to_mesh_clear();return v,ind,colors
DT=np.dtype([('v','<f4',(9,)),('c','<u4')])
def write_animation(name,frames,colors):
 n=len(colors)
 with (OUT/(name+'.anm')).open('wb') as f:
  f.write(struct.pack('<4sIIf',b'ANM1',len(frames),n,DURATION))
  data=np.empty(n,dtype=DT);data['c']=colors
  for vertices in frames:data['v']=vertices.reshape(n,9);f.write(data.tobytes())
 print('ANIMATION',name,len(frames),n,flush=True)
def norm(v,lo,hi):
 scale=1.8/(hi[2]-lo[2]);return (v-np.array([(lo[0]+hi[0])/2,(lo[1]+hi[1])/2,lo[2]]))*scale
bpy.ops.wm.open_mainfile(filepath=str(original));scene=bpy.context.scene;scene.frame_set(1)
rig=next(o for o in scene.objects if o.type=='ARMATURE');objects=meshes();axe=next(o for o in objects if 'axe' in o.name.lower())
base={o.name:geometry(o) for o in objects};allv=np.concatenate([v for name,(v,ix,c) in base.items() if name!=axe.name]);lo=allv.min(0);hi=allv.max(0);scale=1.8/(hi[2]-lo[2]);offset=np.array([(lo[0]+hi[0])/2,(lo[1]+hi[1])/2,lo[2]])
C=Matrix.Diagonal((scale,scale,scale,1));C.translation=Vector(-offset*scale)
bones=['Chest','Head','UpperArm.R','Forearm.R','Palm.R','UpperArm.L','Forearm.L','Palm.L']
initial={n:(rig.matrix_world@rig.pose.bones[n].matrix).copy() for n in bones};deltas=[];tankframes=[];axeframes=[]
colors=np.concatenate([base[o.name][2] for o in objects]);axecolors=base[axe.name][2]
first_geometry=None;last_geometry=None
for i in range(FRAMES):
 t=i*DURATION/(FRAMES-1);frame=1+59*min(t/(59/24),1);scene.frame_set(int(frame),subframe=frame-int(frame));bpy.context.view_layer.update()
 current={o.name:geometry(o)[0] for o in objects}
 if i==0:first_geometry={n:v.copy() for n,v in current.items()}
 back=max(0,(t-59/24)/(DURATION-59/24))
 if back:current={n:v*(1-back)+first_geometry[n]*back for n,v in current.items()}
 tankframes.append(np.concatenate([norm(current[o.name],lo,hi)[base[o.name][1]][:,:,[0,2,1]] for o in objects]))
 axeframes.append(norm(current[axe.name],lo,hi)[base[axe.name][1]][:,:,[0,2,1]])
 matrices={}
 for n in bones:
  m=C@(rig.matrix_world@rig.pose.bones[n].matrix)@initial[n].inverted()@C.inverted();m=np.array(m);matrices[n]=m*(1-back)+np.eye(4)*back
 deltas.append(matrices)
write_animation('timber_tank',tankframes,colors)
if args.tank_only:raise SystemExit(0)
# The other supplied figures are rigid toy meshes. Transfer the action's
# shoulder/forearm/palm, chest and head transforms, preserving their geometry.
for prefix,pattern in [('hero','勇者*'),('thief','シーフ*'),('mage','魔法使い*')]:
 bpy.ops.wm.read_factory_settings(use_empty=True);bpy.ops.import_scene.gltf(filepath=str(next(ARMS.glob(pattern+'.glb'))))
 objs=meshes();right=set(bpy.data.objects['RightArmPivot'].children_recursive)
 def weapon(o):return any(s in o.name for s in ['剣','杖','shaft','cap','collar','frame','segment','gem','crystal','Head neck','rune','ornament','connector'])
 objs=[o for o in objs if not weapon(o)]
 source={o.name:geometry(o) for o in objs};points=np.concatenate([v for v,ix,c in source.values()]);l=points.min(0);h=points.max(0)
 triangles=[];groups=[];palette=[]
 for o in objs:
  v,ind,col=source[o.name];v=norm(v,l,h);tri=v[ind];center=v.mean(0);name=o.name
  side='R' if o in right or center[0]<0 else 'L'
  is_arm=o in right or any(s in name for s in ['袖','前腕','手 /','肩','腕','手袋'])
  if is_arm:
   b='Palm.'+side if '手' in name else ('Forearm.'+side if center[2]<1.12 else 'UpperArm.'+side)
  elif any(s in name for s in ['頭','髪','顔','帽子','バンダナ','ハイライト','瞳','目']):b='Head'
  else:b='Chest' if center[2]>.6 else None
  triangles.append(tri);groups += [b]*len(tri);palette.append(col)
 rest=np.concatenate(triangles);palette=np.concatenate(palette);generated=[]
 for frame in range(FRAMES):
  transformed=rest.copy()
  for bone in set(groups):
   if bone is None:continue
   indices=np.array([i for i,b in enumerate(groups) if b==bone]);m=deltas[frame][bone];transformed[indices]=rest[indices]@m[:3,:3].T+m[:3,3]
  generated.append(np.concatenate([transformed[:,:,[0,2,1]],axeframes[frame]]))
 combined_colors=np.concatenate([palette,axecolors]);write_animation('timber_'+prefix,generated,combined_colors)
for name in ['timber_tree','timber_tree_stump','timber_tree_upper']:
 bpy.ops.wm.read_factory_settings(use_empty=True);bpy.ops.import_scene.gltf(filepath=str(INPUT/(name+'.glb')));parts=[];colors=[]
 for o in meshes():
  v,ind,c=geometry(o);parts.append((v[ind]*.3)[:,:,[0,2,1]]);colors.append(c)
 write_animation(name,[np.concatenate(parts)],np.concatenate(colors))
print('All timber assets exported without polygon reduction.',flush=True)
