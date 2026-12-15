# blender -b source.blend --disable-autoexec --python tools/export_animation.py -- output.anm hero|dice
import bpy,sys,struct,math
from pathlib import Path
from mathutils import Vector
args=sys.argv[sys.argv.index('--')+1:];out=Path(args[0]);kind=args[1]
scene=bpy.context.scene
# Asset-library blend files may contain meshes without a linked scene.
if not any(o.type=='MESH' for o in scene.objects):
 for o in list(bpy.data.objects):
  if o.type=='MESH':scene.collection.objects.link(o)
bpy.context.view_layer.update();scene.frame_set(1)
objects=[o for o in scene.objects if o.type=='MESH' and not o.hide_render and 'floor' not in o.name.lower() and max(o.dimensions)<50]
if kind!='dice':
 for o in objects:
  count=sum(len(p.vertices)-2 for p in o.data.polygons)
  if kind=='character':
   ev=o.evaluated_get(bpy.context.evaluated_depsgraph_get());mesh=ev.to_mesh();mesh.calc_loop_triangles();count=len(mesh.loop_triangles);ev.to_mesh_clear()
  if count>400:
   mod=o.modifiers.new('Runtime LOD','DECIMATE');mod.ratio=400/count
   # Reduce the rest mesh before skinning, preserving stable topology across frames.
   if kind=='hero':
    with bpy.context.temp_override(object=o,active_object=o):
     bpy.ops.object.modifier_move_to_index(modifier=mod.name,index=0)
def collect():
 graph=bpy.context.evaluated_depsgraph_get();result=[]
 for o in objects:
  ev=o.evaluated_get(graph);m=ev.to_mesh();m.calc_loop_triangles()
  for t in m.loop_triangles:
   vs=[ev.matrix_world@m.vertices[i].co for i in t.vertices]
   mat=m.materials[t.material_index] if t.material_index<len(m.materials) else None
   c=mat.diffuse_color[:3] if mat else (.5,.5,.5)
   if mat and mat.use_nodes:
    node=next((n for n in mat.node_tree.nodes if n.type=='BSDF_PRINCIPLED'),None)
    if node:c=node.inputs['Base Color'].default_value[:3]
   normal=(vs[1]-vs[0]).cross(vs[2]-vs[0]).normalized()
   shade=.7+.3*max(0,normal.dot(Vector((-.4,-.6,.8)).normalized()))
   rgb=[min(255,round(max(0,v)**(1/2.2)*255*shade)) for v in c]
   result.append((vs,(rgb[0]<<16)|(rgb[1]<<8)|rgb[2]))
  ev.to_mesh_clear()
 return result
base=collect();points=[v for vs,c in base for v in vs];lo=[min(v[i] for v in points) for i in range(3)];hi=[max(v[i] for v in points) for i in range(3)]
scale=(.65/max(hi[i]-lo[i] for i in range(3))) if kind=='item' else (1.8 if kind!='dice' else .8)/(hi[2]-lo[2]);cx=(lo[0]+hi[0])/2;cy=(lo[1]+hi[1])/2;cz=lo[2] if kind!='dice' else (lo[2]+hi[2])/2
frames=32 if kind=='hero' else 1
with out.open('wb') as f:
 f.write(struct.pack('<4sIIf',b'ANM1',frames,len(base),4.0))
 for frame in range(frames):
  value=1+frame*120/frames;scene.frame_set(int(value),subframe=value-int(value));tris=collect();assert len(tris)==len(base)
  for vs,c in tris:
   xyz=[a for v in vs for a in ((v.x-cx)*scale,(v.z-cz)*scale,(v.y-cy)*scale)]
   f.write(struct.pack('<9fI',*xyz,c))
  print('FRAME',frame,len(tris),flush=True)
print('EXPORTED',out,frames,len(base),lo,hi)
