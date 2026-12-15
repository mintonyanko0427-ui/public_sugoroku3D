import bpy,sys,struct,math
from pathlib import Path
from mathutils import Vector
# blender -b --python tools/export_rope_assets.py -- extracted_character_directory rope_game_model.glb
root=Path(__file__).resolve().parents[1];args=sys.argv[sys.argv.index('--')+1:];arms_dir=Path(args[0]);rope_file=Path(args[1]);out=root/'assets'
def write(name,objects,transform):
 tris=[]
 for o in objects:
  if o.type!='MESH':continue
  ev=o.evaluated_get(bpy.context.evaluated_depsgraph_get());m=ev.to_mesh();m.calc_loop_triangles()
  for t in m.loop_triangles:
   vs=[transform(ev.matrix_world@m.vertices[i].co) for i in t.vertices];mat=m.materials[t.material_index] if t.material_index<len(m.materials) else None;c=mat.diffuse_color[:3] if mat else (.5,.5,.5)
   if mat and mat.use_nodes:
    node=next((n for n in mat.node_tree.nodes if n.type=='BSDF_PRINCIPLED'),None)
    if node:c=node.inputs['Base Color'].default_value[:3]
   normal=(Vector(vs[1])-Vector(vs[0])).cross(Vector(vs[2])-Vector(vs[0])).normalized();shade=.7+.3*abs(normal.dot(Vector((-.4,.8,-.6)).normalized()));rgb=[round(max(0,v)**(1/2.2)*255*shade) for v in c];tris.append(struct.pack('<9fI',*[a for v in vs for a in v],(rgb[0]<<16)|(rgb[1]<<8)|rgb[2]))
  ev.to_mesh_clear()
 (out/name).write_bytes(struct.pack('<4sIIf',b'ANM1',1,len(tris),4)+b''.join(tris));print(name,len(tris),flush=True)
def load(p):
 bpy.ops.wm.read_factory_settings(use_empty=True);bpy.ops.import_scene.gltf(filepath=str(p))
 for o in bpy.context.scene.objects:
  if o.type=='MESH':
   count=sum(len(p.vertices)-2 for p in o.data.polygons)
   limit=3000 if o.name=='Rope_Body' else 300
   if count>limit:
    m=o.modifiers.new('Game LOD','DECIMATE');m.ratio=limit/count
pivots=[]
for prefix,pattern in [('hero','勇者*'),('thief','シーフ*'),('tank','タフネス*'),('mage','魔法使い*')]:
 load(next(arms_dir.glob(pattern+'.glb')));objects=[o for o in bpy.context.scene.objects if o.type=='MESH'];points=[o.matrix_world@Vector(v) for o in objects for v in o.bound_box];lo=[min(v[i] for v in points) for i in range(3)];hi=[max(v[i] for v in points) for i in range(3)];scale=1.8/(hi[2]-lo[2]);cx=(lo[0]+hi[0])/2;cy=(lo[1]+hi[1])/2
 pivot=bpy.data.objects['RightArmPivot'];pv=pivot.matrix_world.translation;arms=set(pivot.children_recursive);pivots.append(((pv.x-cx)*scale,(pv.z-lo[2])*scale,(pv.y-cy)*scale))
 write('rope_'+prefix+'_body.anm',[o for o in objects if o not in arms],lambda v:((v.x-cx)*scale,(v.z-lo[2])*scale,(v.y-cy)*scale))
 write('rope_'+prefix+'_arm.anm',[o for o in objects if o in arms],lambda v:((v.x-pv.x)*scale,(v.z-pv.z)*scale,(v.y-pv.y)*scale))
load(rope_file);write('rope_mesh.anm',list(bpy.context.scene.objects),lambda v:(v.x,v.z,v.y))
(root/'src/rope_pivots.h').write_text('/* From supplied RightArmPivot nodes, in normalized model coordinates. */\nstatic const Vec3 arm_pivots[4]={'+','.join('{'+','.join(str(x)+'f' for x in v)+'}' for v in pivots)+'};\n')
