import numpy as np,glob
for k in 'h':
 d=np.load(glob.glob(k+'[0-9]*.npz')[0]);p=d['p'];i=d['i'];uv=d['uv'];tri=d['tri'];n=d['n']
 q=(p*540).round().astype('int64');h=q@np.array([1,2000,4000000]);_,ind,j=np.unique(h,return_index=True,return_inverse=True);j=j.reshape(-1)[i];t=j[tri];tri=tri[(t[:,0]!=t[:,1])&(t[:,0]!=t[:,2])&(t[:,1]!=t[:,2])]
 idx=tri.ravel();v=j[idx];u=uv[idx];a=np.zeros((len(ind),2));a[v]=u
 w=np.linalg.norm(a[v]-u,axis=1)>.009
 orig=ind[v[w]];v[w]=np.arange(w.sum())+len(ind)
 vs=np.r_[ind,orig];print(k,len(vs),len(tri))
 np.savez(k+'.npz',p=p[vs][:,[1,0,2]],n=n[vs][:,[1,0,2]],uv=np.vstack([a,u[w]]),tri=v.astype('i'))



