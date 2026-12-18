import bpy,numpy as np
for k in 'h':
 bpy.ops.wm.read_factory_settings(use_empty=True)
 bpy.ops.import_scene.fbx(filepath=bpy.path.abspath('//'+k+'.fbx') if False else __import__('os').path.abspath(k+'.fbx'))
 for o in bpy.context.scene.objects:
  print(o.name,o.type,o.dimensions,flush=True)
  if o.type!='MESH':continue
  m=o.data;m.transform(o.matrix_world);m.calc_loop_triangles()
  def arr(c,a,n,t='f'):
   x=np.empty((len(c),n),t);c.foreach_get(a,x.ravel());return x
  p=arr(m.vertices,'co',3);i=arr(m.loops,'vertex_index',1,'i').ravel();uv=arr(m.uv_layers.active.data,'uv',2);tri=arr(m.loop_triangles,'loops',3,'i')
  print(p.min(0),p.max(0),len(tri),flush=True)
  np.savez(k+str(len(tri))+'.npz',p=p,i=i,uv=uv,tri=tri,n=arr(m.vertices,'normal',3))

