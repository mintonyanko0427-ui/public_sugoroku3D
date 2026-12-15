# Run: blender -b hero.blend --python tools/export_hero.py -- assets/hero.mesh
import bpy, sys, math
from mathutils import Vector
from pathlib import Path
output=Path(sys.argv[sys.argv.index('--')+1])
triangles=[]
graph=bpy.context.evaluated_depsgraph_get()
for obj in list(bpy.context.scene.objects):
 if obj.type not in {'MESH','CURVE'} or obj.name=='Studio floor' or obj.hide_render: continue
 evaluated=obj.evaluated_get(graph)
 mesh=bpy.data.meshes.new_from_object(evaluated)
 temp=bpy.data.objects.new('Export temporary',mesh);bpy.context.collection.objects.link(temp)
 temp.matrix_world=obj.matrix_world
 mesh.calc_loop_triangles()
 if len(mesh.loop_triangles)>1600:
  mod=temp.modifiers.new('Game simplification','DECIMATE');mod.ratio=1600/len(mesh.loop_triangles)
 graph=bpy.context.evaluated_depsgraph_get(); ev=temp.evaluated_get(graph); m=ev.to_mesh();m.calc_loop_triangles()
 for tri in m.loop_triangles:
  vs=[temp.matrix_world@m.vertices[i].co for i in tri.vertices]
  normal=(vs[1]-vs[0]).cross(vs[2]-vs[0]).normalized()
  shade=0.65+0.35*max(0,normal.dot(Vector((-0.4,-0.6,0.8)).normalized()))
  mat=m.materials[tri.material_index] if len(m.materials)>tri.material_index else None
  c=mat.diffuse_color[:3] if mat else (0.5,0.5,0.5)
  rgb=[min(255,round((max(0,v)**(1/2.2))*255*shade)) for v in c]
  triangles.append((vs,(rgb[0]<<16)|(rgb[1]<<8)|rgb[2]))
 ev.to_mesh_clear();bpy.data.objects.remove(temp,do_unlink=True);bpy.data.meshes.remove(mesh)
points=[p for vs,c in triangles for p in vs]
lo=[min(p[i] for p in points) for i in range(3)];hi=[max(p[i] for p in points) for i in range(3)]
scale=1.8/(hi[2]-lo[2]); cx=(lo[0]+hi[0])/2; cy=(lo[1]+hi[1])/2
with output.open('w') as f:
 f.write(str(len(triangles))+'\n')
 for vs,c in triangles:
  # Blender X/Y ground, Z up -> game X/Z ground, Y up. Front faces -Z.
  values=[v for p in vs for v in ((p.x-cx)*scale,(p.z-lo[2])*scale,(p.y-cy)*scale)]
  f.write(' '.join(f'{v:.6f}' for v in values)+f' {c}\n')
print('EXPORTED',len(triangles),'triangles',lo,hi)
