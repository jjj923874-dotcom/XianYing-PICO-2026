import numpy as np,cv2,sys
from pathlib import Path
p=np.frombuffer(Path('../Wall/livingrepaired1.ply').read_bytes().split(b'end_header\n')[1],'<f').reshape(-1,14)
p=p[p[:,10]>-1]
x,y,z=(p[:,:3]-list(map(float,sys.argv[1:4]))).T
a=(np.arctan2(x,z)-float(sys.argv[4])+np.pi)%(2*np.pi)-np.pi
d=np.hypot(x,z)
i=np.argsort(-d)
u=((a/6.283+.5)*1440).astype(int).clip(0,1439);v=(240+245*y/d).astype(int).clip(0,479)
im=np.zeros((480,1440,3),np.uint8)
im[v[i],u[i]]=np.clip(127.5+71.94*p[i,-3:][:,::-1],0,255)
cv2.imwrite('wall13.jpg',im)
