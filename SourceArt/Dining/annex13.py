from pathlib import Path
import numpy as np
base=Path('../Wall')
header,raw=(base/'livingrepaired1.ply').read_bytes().split(b'end_header\n',1)
p=np.frombuffer(raw,'<f').reshape(-1,14)
a=1.895
c,s=np.cos(a),np.sin(a)
x,y,z=(p[:,:3]-[5.55,4.312,-3.6]).T
fw=-c*x-s*z-.63
side=-s*x+c*z+.178
# Use only the side window alcove, beyond the original opening.
mask=(fw>-.94)&(fw<.66)&(side>1.31)&(side<1.85)&(p[:,10]>-1.4)
q=p[mask].copy()
f=-fw[mask]*1.61-1.85
r=-side[mask]*1.61+.5
q[:,0]=5.55-c*(f+.63)-s*(r-.178)
q[:,2]=-3.6-s*(f+.63)+c*(r-.178)
q[:,1]=4.312+1.61*y[mask]
q[:,3:7]=q[:,[5,6,3,4]]*[-1,1,1,-1]
q[:,7:10]+=np.log(1.61)
q[:,11:14]=q[:,11:14]*.70+[.38,.23,.10]
print('alcove',len(q))
(base/'living13.ply').write_bytes(header.replace(b'1574177',str(len(p)+len(q)).encode())+b'end_header\n'+raw+q.tobytes())

