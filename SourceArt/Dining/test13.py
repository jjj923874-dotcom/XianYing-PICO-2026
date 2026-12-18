from mathutils.bvhtree import BVHTree
import numpy as np
a=np.load('contact13.npz')
G,B,T,U=[a[k] for k in 'GBTU']
def tree(v,t):return BVHTree.FromPolygons(v.tolist(),t.tolist(),all_triangles=True)
count=0
for i,b in enumerate(B):
 j,r=divmod(i,3);g=G[j] if not r else (G[j]*(3-r)+G[j+1]*r)/3
 if b[:,0].min()>g[:,0].max():continue
 def select(t,v,other):
  return t[(((v>=other.min(0)-.005)&(v<=other.max(0)+.005)).all(1))[t].any(1)]
 t=select(T,g,b);u=select(U,b,g)
 if not len(t) or not len(u):continue
 pairs=tree(g,t).overlap(tree(b,u))
 if pairs:
  count+=1
  pts=g[t[np.asarray(pairs)[:,0]]].reshape(-1,3)*100
  print('hit',i+552,len(pairs),pts.min(0).round(1),pts.max(0).round(1))
print('frames intersecting',count,flush=True)
