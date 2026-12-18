from pathlib import Path
import numpy as np,cv2,struct
base=Path(__file__).resolve().parent
src=base/'Chair13'
out=base.parents[1]/'Content/Story45'
raw=next(src.glob('*.bin')).read_bytes()
def attr(i,c):return np.frombuffer(raw,'<f',986*c,i).reshape(-1,c)
p=attr(0,3);norm=attr(11832,3);uv=attr(23664,2)
tri=np.frombuffer(raw,'<u2',3738,31552).reshape(-1,3)
shade=.45+.43*np.maximum(norm@[.36,.75,.55],0)+.1*np.maximum(norm[:,1],0)
for k,height in [('Chair_G',.402),('Chair_B',.423)]:
 # glTF X points towards camera; match sitting height and keep back clear of elbows
 pos=np.c_[.067-.753*p[:,0],-.643*(p[:,2]-.015),p[:,1]*height/.598-1.31]
 with (out/(k+'.mesh')).open('wb') as f:
  f.write(struct.pack('<iiif',len(pos),tri.size,1,0.))
  f.write(uv.tobytes());f.write(tri.astype('<i').tobytes());f.write(np.uint8(255*shade).tobytes());f.write(np.rint(pos*10000).astype('<i2').tobytes())
diff=cv2.imread(str(next(src.glob('textures/*diff*'))))
ao=cv2.imread(str(next(src.glob('textures/*arm*'))))[:,:,2]/255
lum=cv2.cvtColor(diff,cv2.COLOR_BGR2GRAY).astype(float)
tone=np.clip((lum-42)/122,0,1)
rgb=(np.array([64,23,46])+tone[:,:,None]*[148,92,29])*(.36+.64*ao[:,:,None])
tex=cv2.cvtColor(rgb.astype('uint8'),cv2.COLOR_RGB2BGRA)
(out/'Chair_Walnut.bin').write_bytes(struct.pack('<ii',1024,1024)+tex.tobytes())
