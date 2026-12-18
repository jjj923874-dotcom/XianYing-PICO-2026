import bpy as B,numpy as np,struct,os
from pathlib import Path
from mathutils import Matrix
os.chdir(Path(__file__).parent)
B.ops.wm.read_factory_settings(use_empty=True)
sc=B.context.scene
sc.render.fps=30
sc.frame_start=0;sc.frame_end=915
sc.tool_settings.use_keyframe_insert_auto=False
names='Body Head Arm.R Forearm.R Thigh.R Shin.R Arm.L Forearm.L Thigh.L Shin.L'.split()
out=Path('Generated12');out.mkdir(exist_ok=True)
for k,label in [('h','Grandpa'),('b','Grandson')]:
 a=np.load(k+'12.npz');p=a['p'];W=a['W'];tri=a['tri'];uv=a['uv'];start=int(a['start'])
 me=B.data.meshes.new(label);me.from_pydata(p.tolist(),[],tri.tolist());me.update()
 obj=B.data.objects.new('SK_'+label,me);sc.collection.objects.link(obj)
 uv[:,1]=1-uv[:,1]
 me.uv_layers.new().data.foreach_set('uv',uv[tri.ravel()].astype('f').ravel())
 mat=B.data.materials.new(label);mat.use_nodes=True;tree=mat.node_tree
 tex=tree.nodes.new('ShaderNodeTexImage');tex.image=B.data.images.load(str(Path('h.jpg' if k=='h' else 'T_Grandson_BaseColor.jpg').absolute()));tex.image.pack()
 tree.links.new(tex.outputs[0],tree.nodes.get('Principled BSDF').inputs[0]);me.materials.append(mat)
 arm=B.data.armatures.new(label);rig=B.data.objects.new('Rig_'+label,arm);sc.collection.objects.link(rig);B.context.view_layer.objects.active=rig
 B.ops.object.mode_set(mode='EDIT')
 h=1.66 if k=='h' else 1.25
 hip=.485 if k=='h' else .476
 anchors=[(0,0,hip),(0,0,.835 if k=='h' else .785)]
 for side in [-1,1]:
  anchors+=([(side*.09,.017,.771),(side*.159,.014,.658)] if k=='h' else [(side*.115,-.022,.739),(side*.20,-.019,.739)])+[(side*.05,0,hip),(side*.05,0,.258 if k=='h' else .2696)]
 for j,n in enumerate(names):
  bone=arm.edit_bones.new(n);bone.head=np.array(anchors[j])*h;bone.tail=bone.head+__import__('mathutils').Vector((0,0,.09))
  if j:bone.parent=arm.edit_bones[names[j-1 if j in [3,5,7,9] else 0]]
 B.ops.object.mode_set(mode='OBJECT')
 for j,n in enumerate(names):
  vg=obj.vertex_groups.new(name=n)
  for i in np.flatnonzero(W[:,j]>0):vg.add([int(i)],float(W[i,j]),'REPLACE')
 obj.modifiers.new('Skin','ARMATURE').object=rig
 rest=[b.matrix_local.copy() for b in [arm.bones[n] for n in names]]
 last={}
 for frame,ms in enumerate(a['keys'],start):
  poses=[Matrix(m.tolist())@r for m,r in zip(ms,rest)]
  for j,n in enumerate(names):
   pb=rig.pose.bones[n];parent=pb.parent
   idx=names.index(parent.name) if parent else -1
   local=rest[j].inverted()@(rest[idx]@poses[idx].inverted() if parent else Matrix.Identity(4))@poses[j]
   q=local.to_quaternion()
   if n in last:q.make_compatible(last[n])
   last[n]=q;pb.rotation_quaternion=q;pb.location=local.translation
   for prop in ['location','rotation_quaternion']:pb.keyframe_insert(data_path=prop,frame=frame,group=n)
 if start:
  for f,v in [(start-1,True),(start,False)]:
   obj.hide_render=v;obj.keyframe_insert('hide_render',frame=f)
 print('Rig built',label,flush=True)
sc.frame_set(906)
B.ops.wm.save_as_mainfile(filepath=str((out/'XY12.blend').absolute()))
exec(Path('export12.py').read_text())
