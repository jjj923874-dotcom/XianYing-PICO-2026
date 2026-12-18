from rig import *
from pathlib import Path
side=lambda n: 4 if n.startswith('L_') else 0
def idx(n):
 if n.startswith(('Head','Neck')):return 1
 for keys,k in [(('Upperarm',),2),(('Forearm','Hand'),3),(('Thigh',),4),(('Calf','Foot','Toe'),5)]:
  if any(key in n for key in keys):return k+side(n)
 return 0
weights=np.zeros((len(p),10),'f')
for j,w in zip(attr(3).T,attr(4).T):weights[np.arange(len(p)),np.array(list(map(idx,names)))[j]]+=w
_,sel,ref=np.unique(np.c_[p,attr(2)],axis=0,return_index=True,return_inverse=True)
tri=ref.ravel()[attr(5).ravel()].reshape(-1,3)
np.savez('child.npz',p=p[sel][:,[0,2,1]]/1.25,n=attr(1)[sel][:,[0,2,1]],uv=attr(2)[sel]*[1,-1]+[0,1],tri=tri,W=weights[sel])
