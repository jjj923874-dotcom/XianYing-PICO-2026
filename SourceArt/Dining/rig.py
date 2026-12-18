import struct,json,numpy as np,cv2
f=open('SK_Grandson_Rig.glb','rb');d=json.loads(f.read(struct.unpack_from('<I',f.read(20),12)[0]));f.read(8);data=f.read()
def attr(i):
 a=d['accessors'][i];b=d['bufferViews'][a['bufferView']]
 return np.frombuffer(data[b.get('byteOffset',0):][:b['byteLength']],{5126:'f',5121:'u1',5123:'u2',5125:'u4'}[a['componentType']]).reshape(a['count'],-1)
p=attr(0);names=[d['nodes'][i]['name'] for i in d['skins'][0]['joints']]
bones=np.linalg.inv(attr(d['skins'][0]['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1))[:,:3,3]
print(p.min(0),p.max(0),len(p),d['nodes'][-2:],[(n,b.round(3).tolist()) for n,b in zip(names,bones) if n in ['Head','Hip','L_Upperarm','L_Forearm','L_Hand','L_Thigh','L_Calf','L_Foot']])

