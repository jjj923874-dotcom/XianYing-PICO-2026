from pathlib import Path
import numpy as np,struct
base=Path('../../Content/Story45')
def cache(k):
 data=(base/(k+'.mesh')).read_bytes()
 n,ind,frames,start=struct.unpack_from('<iiif',data)
 tris=np.frombuffer(data,dtype='<i',offset=16+n*8,count=ind).reshape(-1,3)
 positions=np.frombuffer(data,dtype='<i2',offset=16+n*9+ind*4).reshape(frames,n,3)
 if k=='g':
  w=np.load('h13.npz')['W']
  tris=tris[(w[:,[6,7,10]].sum(1)>.02)[tris].any(axis=1)]
  positions=positions[184:]
 inds,t=np.unique(tris,return_inverse=True)
 xyz=positions[:,inds,:].astype('f')/10000
 xyz=xyz[:,:,[1,0,2]]+[0,-2.32,1.31]
 return xyz.astype('f'),t.reshape(-1,3)
G,T=cache('g');B,U=cache('b')
np.savez('contact13.npz',G=G,T=T,B=B,U=U)
