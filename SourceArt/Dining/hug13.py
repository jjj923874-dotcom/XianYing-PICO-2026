from pathlib import Path
from scipy.spatial.transform import Rotation as Rot
import numpy as np
def ease(t,a,b):
 u=np.clip((t-a)/(b-a),0,1)
 return u*u*(3-2*u)
def turn(v,d):
 u=v/np.linalg.norm(v);w=np.array(d)/np.linalg.norm(d)
 cross=np.cross(u,w)
 return Rot.from_rotvec(cross*np.arccos(np.clip(u@w,-1,1))/(1e-12+np.linalg.norm(cross))).as_matrix()
def blend(A,B,u):
 return Rot.from_rotvec(Rot.from_matrix(B@A.T).as_rotvec()*u).as_matrix()@A
def matrix(R,p,target):
 M=np.eye(4);M[:3,:3]=R;M[:3,3]=target-R@p;return M
def at(m,p):return m[:3,:3]@p+m[:3,3]
a=dict(np.load('h12.npz'));p=a['p'];w=a['W']
S=np.array([.1494,.02822,1.27986]);E=np.array([.26394,.02324,1.09228])
W=np.array([.406,-.047,.882]);F=np.array([.489,-.085,.755])
# Transfer the distal portion of the original forearm to the wrist.
f=ease((p-W)@(F-W)/np.linalg.norm(F-W),-.028,.029)*w[:,7]
w[:,7]-=f;a['W']=np.c_[w,f]
K=[]
for i,m in enumerate(a['keys']):
 t=i/30
 # Raise the supporting arm before the boy turns. Settle the hand after seating.
 reach=ease(t,18.6,20.1);settle=ease(t,24.26,25.48)
 m=np.concatenate([m,m[7:8]])
 if reach:
  shoulder=at(m[0],S)
  r=blend(m[6,:3,:3],turn(E-S,[.115,.18,.03-.07*settle]),reach)
  m[6]=matrix(r,S,shoulder)
  elbow=at(m[6],E)
  r=blend(m[7,:3,:3],turn(W-E,[.239,-.012-.037*settle,-.01-.018*settle]),reach)
  m[7]=matrix(r,E,elbow)
  wrist=at(m[7],W)
  r=blend(r,turn(F-W,[.054,-.14,-.014-.018*settle]),reach)
  m[10]=matrix(r,W,wrist)
 K.append(m)
a['keys']=np.array(K)
np.savez('h13.npz',**a)
b=dict(np.load('b12.npz'))
b['keys'][:,:,:3,3]+=np.c_[.046*ease(np.arange(552,916)/30,22,24.4),-.057*ease(np.arange(552,916)/30,22,24.4),np.zeros(364)][:,None,:]
np.savez('b13.npz',**b)
# Generate exactly the same interpolation samples as the UE player for contact testing.
def sample(a,start,step):
 tri=a['tri'].reshape(-1,3)
 W=a['W'];p=a['p']
 keep=(W[:,[6,7,10]].sum(1)>.15) if step==3 else (p[:,2]>.45)
 tri=tri[keep[tri].any(axis=1)]
 ind,tri=np.unique(tri,return_inverse=True)
 tri=tri.reshape(-1,3)
 w=W[ind];p=np.c_[p[ind],np.ones(len(ind))]
 def frame(ms):
  return sum((p@M[:3].T)*w[:,j,None] for j,M in enumerate(ms))
 keys=a['keys'][start::step]
 return np.array([frame(m) for m in keys],dtype='f'),tri
G,T=sample(a,552,3);B,U=sample(b,0,1)
np.savez('contact13.npz',G=G,T=T,B=B,U=U)


