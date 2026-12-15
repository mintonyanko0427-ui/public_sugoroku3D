from pathlib import Path
import bpy, numpy as np, struct
root=Path(__file__).resolve().parents[1];out=root.parent/'timber-animation-sources';out.mkdir(exist_ok=True)
for name in ['hero','thief','mage']:
 p=root/'assets'/('timber_'+name+'.ian')
 with p.open('rb') as f:
  magic,frames,nv,nt,duration=struct.unpack('<4sIIIf',f.read(20));tri=np.frombuffer(f.read(nt*16),dtype=np.dtype([('i','<u4',(3,)),('c','<u4')])).copy();poses=np.frombuffer(f.read(),dtype='<f4').reshape(frames,nv,3).copy()[:,:,[0,2,1]]
 bpy.ops.wm.read_factory_settings(use_empty=True)
 mesh=bpy.data.meshes.new(name+' axe');mesh.from_pydata(poses[0].tolist(),[],tri['i'].tolist());obj=bpy.data.objects.new(name+' axe action',mesh);bpy.context.collection.objects.link(obj)
 colors,indices=np.unique(tri['c'],return_inverse=True)
 for c in colors:
  c=int(c);mat=bpy.data.materials.new(hex(c));rgb=np.array([(c>>16)&255,(c>>8)&255,c&255])/255;rgb=np.where(rgb<=.04045,rgb/12.92,((rgb+.055)/1.055)**2.4);mat.diffuse_color=(*rgb,1);mesh.materials.append(mat)
 mesh.polygons.foreach_set('material_index',indices.astype(np.int32));obj.shape_key_add(name='Basis')
 for i in range(frames):
  key=obj.shape_key_add(name='Swing %02d'%i);key.data.foreach_set('co',poses[i].reshape(-1));frame=1+i*duration*24/(frames-1);step=duration*24/(frames-1)
  key.value=0;key.keyframe_insert('value',frame=frame-step);key.value=1;key.keyframe_insert('value',frame=frame);key.value=0;key.keyframe_insert('value',frame=frame+step)
 action=mesh.shape_keys.animation_data.action
 for layer in action.layers:
  for strip in layer.strips:
   for channelbag in strip.channelbags:
    for fc in channelbag.fcurves:
     for point in fc.keyframe_points:point.interpolation='LINEAR'
 scene=bpy.context.scene;scene.render.fps=24;scene.frame_start=1;scene.frame_end=67;scene.frame_set(1)
 bpy.ops.wm.save_as_mainfile(filepath=str(out/(name+'_axe.blend')),compress=True)
 print(name,'saved',nv,nt,flush=True)
