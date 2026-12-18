import bpy,numpy as np
for k in 'h':
 bpy.ops.wm.read_factory_settings(use_empty=True)
 bpy.ops.import_scene.fbx(filepath=bpy.path.abspath('//'+k+'.fbx') if False else __import__('os').path.abspath(k+'.fbx'))
 for o in bpy.context.scene.objects:
  print(o.name,o.type,o.dimensions,flush=True)
  if o.type!='MESH':continue
  bpy.context.view_layer.objects.active=o
  print('original',len(o.data.polygons),flush=True)
  mod=o.modifiers.new('Preserve contours','DECIMATE')
  mod.ratio=min(1,74000/len(o.data.polygons))
  mod.use_collapse_triangulate=True
  bpy.ops.object.modifier_apply(modifier=mod.name)
  m=o.data;m.transform(o.matrix_world);m.calc_loop_triangles()
  def arr(c,a,n,t='f'):
   x=np.empty((len(c),n),t);c.foreach_get(a,x.ravel());return x
  p=arr(m.vertices,'co',3);i=arr(m.loops,'vertex_index',1,'i').ravel();uv=arr(m.uv_layers.active.data,'uv',2);tri=arr(m.loop_triangles,'loops',3,'i')
  print(p.min(0),p.max(0),len(tri),flush=True)
  # Retain per-corner seams, split UV islands even at identical positions.
  pairs,idx,ref=np.unique(np.column_stack([i,uv]),axis=0,return_index=True,return_inverse=True)
  v=i[idx]
  n=arr(m.vertices,'normal',3)
  print('split',len(v),flush=True)
  np.savez('grand12.npz',p=p[v][:,[1,0,2]],n=n[v][:,[1,0,2]],uv=uv[idx],tri=ref.ravel()[tri])
