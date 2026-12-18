import numpy as np,cv2,sys
from scipy.spatial.transform import Rotation
from numba import njit
@njit
def draw(u,v,inv,w,h,c,o,N):
 im=np.zeros((N,N,3),np.float32)
 for i in range(len(u)):
  a,b,d=inv[i,0,0],inv[i,0,1],inv[i,1,1]
  for j in range(max(0,int(v[i]-h[i])),min(N,int(v[i]+h[i])+1)):
   y=j-v[i]
   for k in range(max(0,int(u[i]-w[i])),min(N,int(u[i]+w[i])+1)):
    x=k-u[i];r=a*x*x+2*b*x*y+d*y*y
    if r>12:continue
    f=o[i]*np.exp(-.5*r)
    for l in range(3):im[j,k,l]+=f*(c[i,l]-im[j,k,l])
 return im
p=np.frombuffer(open('../Wall/livingrepaired1.ply','rb').read().split(b'end_header\n')[1],'<f').reshape(-1,14)
p=p[p[:,10]>-2];N=int(sys.argv[1]);D,H,F,A,shift=map(float,sys.argv[2:])
B=np.array([[-np.sin(A),0,np.cos(A)],[0,1,0],[-np.cos(A),0,-np.sin(A)]])
q=(p[:,:3]-[5.55,4.14,-3.6])@B.T+[shift,0,D];i=q[:,2].argsort()[::-1];i=i[q[i,2]>.18];p=p[i];x,y,z=q[i].T;f=N*F;u=N/2+x*f/z;v=N*.5+y*f/z
R=Rotation.from_quat(p[:,[4,5,6,3]]).as_matrix()*np.exp(p[:,None,7:10]);r=B@R;r=(r[:,:2]-q[i,:2,None]/z[:,None,None]*r[:,2:])*f/z[:,None,None];cov=r@r.transpose(0,2,1)+np.eye(2)*.32
im=draw(u,v,np.linalg.inv(cov),*(3.5*np.sqrt(np.diagonal(cov,axis1=1,axis2=2))).T,np.clip(127.5+71.94*p[:,-3:][:,::-1],0,255),1/(1+np.exp(-p[:,10])),N)
cv2.imwrite('testwall.png',im.astype('uint8'));cv2.imwrite('testwall.jpg',cv2.resize(im,(600,600)).astype('uint8'))





