import bpy as B,numpy as np,struct,os
from pathlib import Path
os.chdir(Path(B.data.filepath).parents[1])
out=Path('Generated13')
sc=B.context.scene
for k,label,start,stride in [('g','Grandpa',0,3),('b','Grandson',552,1)]:
 obj=B.data.objects['SK_'+label]
 src=np.load(('h' if k=='g' else 'b')+'13.npz')
 n=len(src['p']);indices=src['tri'].size
 norm=src['norm']
 light=np.clip(.49+.44*np.maximum(0,norm@np.array([-.8,.4,.45]))+.15*np.maximum(0,norm[:,1]),.24,1)
 raw=src['uv'].astype('<f').tobytes()+src['tri'].astype('<i').tobytes()+(light*255).astype('uint8').tobytes()
 assert n==len(obj.data.vertices) and n<85000 and indices<510000
 coords=np.empty((n,3),'f')
 frames=range(start,916,stride)
 with (out/(k+'.mesh')).open('wb') as f:
  f.write(struct.pack('iiif',n,indices,len(frames),start/30));f.write(raw)
  for frame in frames:
   sc.frame_set(frame)
   obj.evaluated_get(B.context.evaluated_depsgraph_get()).data.vertices.foreach_get('co',coords.ravel())
   xyz=np.rint((coords[:,[1,0,2]]+[2.32,0,-1.31])*10000)
   assert abs(xyz).max()<32767
   f.write(xyz.astype('<i2').tobytes())
 print('Exported',label,len(frames),flush=True)
