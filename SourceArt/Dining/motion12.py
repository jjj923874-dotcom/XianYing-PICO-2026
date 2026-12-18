# Run after adapt.py in Dining. Reuse v1.1 topology, UV and skin partition.
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
from math import sin,cos,pi
s=Path('pose5.py').read_text()
exec(s[s.index('def S('):s.index('def mesh')]+s[s.index('I=np.eye'):s.index('def upload')])
def capture(ms):
 global bones
 bones=np.array(ms)
def chair(*a):pass
pose=s[s.index('def ease'):s.index(' upload(ms);vao')]+' capture(ms) if g==wanted else None\n'+s[s.index('def blend'):s.index('bg=cv2.resize')]
pose=pose.replace('H+.008*abs(step)','H+.019*abs(step)-(.014*(ease(28.02,28.19)-ease(28.19,28.52)) if not g else 0)').replace('step*39','step*24').replace('abs(step)*20','max(0,s*step)*30').replace('laugh*3*sin(t*17)','laugh*1.55*sin(t*14)').replace('4*hug','2*hug').replace('1.12','1.23').replace('-.105','-.105')
pose=pose.replace('if t<18.4:return','''if t<18.4:return
 bx=key((18.4,1.23),(18.98,.87),(19.64,.501),(20.63,.325),(21.4,.322),(27.15,.245),(28.18,.228),(28.9,.194))
 by=key((18.4,.78),(19.6,.43),(20.62,.41),(21.4,.395),(27.3,.31),(28.16,0))
 ang=key((18.4,122),(19.5,150),(20.7,162),(21.4,137),(27.3,6),(28.44,0))''')
pose=pose.replace('step=sum','step=sum').replace('arms=[]','''step=.87*(ease(18.33,18.57)-ease(19.42,19.74))*sin((t-18.34)*10.4)+.52*(ease(26.38,26.61)-ease(27.25,27.55))*sin((t-26.4)*10)
 arms=[]''').replace('-.157','-.124').replace('-.154','-.14')
pose=pose.replace("[-s*.049,.13,-.124]","[-s*.042,.165,-.065]").replace("[-.022,.149,-.062]","[-.035,.162,-.071]").replace("[.022,.149,-.062]","[.035,.162,-.071]")
exec(pose)
for k in 'hb':
 wanted=k=='h'
 a=np.load('grand12.npz' if wanted else 'child.npz')
 p=a['p'];norm=a['n'];tr=a['tri'];uv=a['uv'].copy();uv[:,1]=1-uv[:,1]
 x,y,z=p.T;x=abs(x);g=wanted
 if g:
  exec('if True:\n'+s[s.index(' arm=S'):s.index(' if not g:W=')])
 else:W=a['W']
 h=1.66 if wanted else 1.25
 # Preserve stage coordinates, convert to right-handed Blender X/-Y/Z
 start=0 if wanted else 552
 keys=[]
 for frame in range(start,916):
  clock=frame/30
  # Continuous transition through the old five-second cut
  t=float(np.interp(clock,[0,21.35,21.92,23.05,24.12,25.3,28.8,30.28,30.5],[0,21.35,26.38,27.38,28.18,29.18,33.3,35.5,35.5]))
  pose()
  keys.append(np.array([D(1,-1,1)@m@D(1/h,-1/h,1/h) for m in bones]))
 np.savez(k+'12.npz',p=p*[h,-h,h],tri=tr,uv=uv,norm=norm,W=W,keys=keys,start=start)
 print(k,len(p),np.max(abs(W.sum(axis=1)-1)))

