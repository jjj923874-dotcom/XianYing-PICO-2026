import numpy as np,cv2,sys,subprocess,math,os
sys.path.insert(0,'lib')
import moderngl as gl
from scipy.spatial.transform import Rotation
from scipy.io.wavfile import write
from scipy.ndimage import gaussian_filter1d
from math import sin,cos,pi
N=1750
fps=24;end=43;shot=30.5
ctx=gl.create_standalone_context()
fbo=ctx.simple_framebuffer((N,N),components=4);fbo.use()
prog=ctx.program(vertex_shader="""#version 330
in vec3 p,n;in vec2 uv;in vec4 w;in vec4 id;
uniform mat4 M[16];uniform vec4 face;
out vec2 U;out vec3 norm;out float mouth;out vec3 P;
void main(){
 mat4 A=M[int(id.x)]*w.x+M[int(id.y)]*w.y+M[int(id.z)]*w.z+M[int(id.w)]*w.w;
 vec3 q=p;mouth=0.;
 if(face.x>0.){
 float b=face.w;float x=abs(q.x)/(0.023+0.005*b);
 float y=q.z-face.x;float k=1.-smoothstep(.62,1.15,x);
 float m=smoothstep(.05,.07,q.y)*(1.-smoothstep(.011,.029,abs(y)));
 float open=face.y*.006+face.z*.0045;
 q.z+=m*(face.z*(.006+.004*b)*exp(-pow((x-.83)*2.,2.))+k*open*(smoothstep(-.002,.002,y)-.74));
 mouth=m*k*(1.-smoothstep(.0009,.0027,abs(y)))*min(1.,.35+face.y+face.z);
 q.z+=face.z*.004*exp(-pow((abs(q.x)-.033)*60.,2.)-pow((y-.017)*75.,2.))*smoothstep(.04,.07,q.y);
 }
 vec3 v=(A*vec4(q,1)).xyz;P=v;float d=2.32-v.y;
 gl_Position=vec4(2.24*v.x, .28*d+2.24*(v.z-1.02),d*.99-.2,d);
 U=uv;norm=mat3(A)*n;
}""".replace('pow((x-.83)*2.,2.)','sq((x-.83)*2.)').replace('pow((abs(q.x)-.033)*60.,2.)','sq((abs(q.x)-.033)*60.)').replace('pow((y-.017)*75.,2.)','sq((y-.017)*75.)').replace('void main','float sq(float x){return x*x;} void main'),
fragment_shader="""#version 330
uniform sampler2D tex;uniform vec3 color;
in vec2 U;in vec3 norm;in float mouth;in vec3 P;out vec4 frag;
void main(){
 vec3 n=normalize(norm);float L=dot(n,normalize(vec3(-.84,.38,.65)));
 vec3 base=color.x<0.?texture(tex,U).rgb:color;
 base=mix(base,vec3(.19,.038,.058),mouth);
 vec3 c=base*(vec3(.72,.63,.83)+vec3(.55,.48,.28)*max(0.,L)+vec3(.18,.16,.16)*max(n.y,0.));
 c+=vec3(.12,.045,.016)*pow(max(0.,-n.x),3.)+vec3(.036,.01,.052);
 frag=vec4(c*smoothstep(-.18,.07,P.z),1.);
}""")
def S(x):
 x=np.clip(x,0,1);return x*x*(3-2*x)
def mesh(p,n,uv,w,ids,t):
 return ctx.vertex_array(prog,[(ctx.buffer(np.column_stack([p,n,uv,w,ids]).astype('f')),'3f 3f 2f 4f 4f','p','n','uv','w','id')],ctx.buffer(t.astype('i')))
def actor(k):
 a=np.load(k+'.npz');p=a['p'];x,y,z=p.T;x=abs(x);g=k=='h'
 arm=S((x-(.108+(.721-z)*.65 if g else .094+(.66-z)*.026))/.022+.5)*S(((.834 if g else .76)-z)/.063)
 if g:arm=np.maximum(arm,S((x-.11)/.03)*S((.744-z)/.04)*S((z-.41)/.03))
 else:
  edge=np.interp(z,[.349,.39,.43,.47,.51,.57,.625,.69,.76],[.108,.099,.095,.098,.094,.085,.08,.072,.078])-.19*y
  arm=S((x-edge)/.002+.5)*(z>.336)*S((.755-z)/.077)
  arm=np.where(z<.62,(arm>.5).astype(float),arm)
  tr=a['tri'].reshape(-1,3);tr=tr[np.ptp(arm[tr],axis=1)<.65]
 head=S((z-(.816 if g else .753))/.044);leg=S(((.52 if g else .459)-z)/.103)
 elbow=S(((.694 if g else .61)-z)/.072);knee=S(((.301 if g else .255)-z)/.082)
 side=S((p[:,0]+.018)/.036)
 if g:side=np.where(z<.325,(p[:,0]>.0006).astype(float),S((p[:,0]-.0006)/(.0001+.036*S((z-.325)/.073))+.5))
 W=np.array([(1-arm)*(1-leg)*(1-head),(1-arm)*head]+[h*j for h in (1-side,side) for j in (arm*(1-elbow),arm*elbow,(1-arm)*leg*(1-knee),(1-arm)*leg*knee)]).T
 if not g:W=a["W"];tr=a["tri"]
 ids=W.argsort(axis=1)[:,-4:];w=np.take_along_axis(W,ids,1);w/=w.sum(1)[:,None]
 im=cv2.imread(k+'.jpg' if g else 'T_Grandson_BaseColor.jpg');tex=ctx.texture(im.shape[:2][::-1],3,cv2.cvtColor(im[::-1],cv2.COLOR_BGR2RGB).tobytes());tex.build_mipmaps()
 return mesh(p,a['n'],a['uv'],w,ids,a['tri'] if g else tr),tex
G=actor('h');B=actor('child')
I=np.eye(4)
def T(x=0,y=0,z=0):
 a=I.copy();a[:3,3]=x,y,z;return a
def R(x=0,y=0,z=0):
 a=I.copy();a[:3,:3]=Rotation.from_euler('xyz',[x,y,z],degrees=True).as_matrix();return a
def D(x,y=None,z=None):return np.diag([x,y if y!=None else x,z if z!=None else x,1])
def pivot(pos,r):return T(*pos)@r@T(*(-np.array(pos)))
def upload(ms):
 prog['M'].write(np.array(ms+[I]*(16-len(ms)),'f').transpose(0,2,1).tobytes())
def ellipsoid():
 p=[];idx=[]
 for j in range(15):
  v=pi*(j/14-.5)
  for i in range(25):
   u=pi*i/12;p.append([cos(u)*cos(v),sin(u)*cos(v),sin(v)])
   if i*j:
    a=len(p)-1;idx.extend([a-26,a-25,a,a-26,a,a-1])
 return mesh(p,p,np.zeros((len(p),2)),np.tile([1,0,0,0],(len(p),1)),np.zeros((len(p),4)),np.array(idx))
ball=ellipsoid()
def solid(cyl=False):
 p=[];n=[];idx=[]
 def quad(a,b,c,d,normal):
  i=len(p);p.extend([a,b,c,d]);n.extend([normal]*4);idx.extend([i,i+1,i+2,i,i+2,i+3])
 if cyl:
  for i in range(32):
   a=i*pi/16;b=a+pi/16;u,v=cos(a)/2,sin(a)/2;r,s=cos(b)/2,sin(b)/2
   quad((u,v,-.5),(r,s,-.5),(r,s,.5),(u,v,.5),(u+r,v+s,0))
   for l in [-.5,.5]:quad((0,0,l),(u,v,l),(r,s,l),(0,0,l),(0,0,l))
 else:
  for j in range(3):
   for h in [-1,1]:
    quad(*[np.roll([h*.5,a*.5,b*.5],j) for a,b in [(-1,-1),(-1,1),(1,1),(1,-1)]],np.roll([h,0,0],j))
 return mesh(p,n,np.zeros((len(p),2)),np.tile([1,0,0,0],(len(p),1)),np.zeros((len(p),4)),np.array(idx))
cube=solid();cyl=solid(True)
def box(m,pos,size,c,shape=cube):
 upload([m@T(*pos)@D(*size)]);prog['color'].value=c;prog['face'].value=(0,0,0,0);shape.render()
wood=(.48,.23,.17);edge=(.72,.39,.22);dark=(.29,.12,.13)
def chair(m):
 for x in [-.19,.19]:
  for y in [-.17,.17]:
   h=.88 if y<0 else .44
   box(m,(x,y,h/2),(.039,.044,h),wood)
 for z in [.75,.865]:box(m,(0,-.175,z),(.42,.043,.075),wood);box(m,(0,-.18,z+.037),(.42,.047,.009),edge)
 for y in [-.17,.17]:box(m,(0,y,.36),(.4,.034,.058),dark)
 box(m,(0,0,.41),(.445,.42,.041),wood)
 for j in range(5):box(m,(0,.083*(j-2),.435),(.445,.081,.012),edge)

rate=48000
audio=np.zeros(rate*end)
def mix(t,a):
 i=round(t*rate);audio[i:i+len(a)]+=a
for name,t in [('B03_01',0),('B04_01',24.95),('B04_02',31.55)]:
 a=np.frombuffer(subprocess.check_output(['ffmpeg','-loglevel','error','-i',name+'.mp3','-ar',str(rate),'-ac','1','-f','f32le','-']),'f')
 mix(t,a)
env=gaussian_filter1d(abs(audio.reshape(-1,480)).mean(1),1.4)
env=np.minimum(1,env/np.percentile(env,96))
rng=np.random.default_rng(4)
from scipy.signal import butter,sosfilt
def fx(t,d,hz,vol):
 x=np.arange(round(rate*d))/rate
 a=sosfilt(butter(2,hz,fs=rate,output='sos'),rng.normal(size=len(x)))*np.exp(-6*x/d)
 mix(t,a/max(abs(a))*vol)
for t in [4.7,5.13,20.05,20.49]:fx(t,.45,600,.042)
for t in [18.66,18.91,19.16,19.42,21.55,21.89,22.35,23.09]:fx(t,.16,310,.073);fx(t,.13,2400,.018)
for t in [1.45,16.78,17.35,18.28,30.5,30.53,30.64,30.68]:
 fx(t,.12,5300,.24 if t>30 else .08);fx(t,.2,670,.15)
for t in np.arange(18.5,30.5,1):
 x=np.arange(3600)/rate;mix(t,.035*np.sin(2*pi*1500*x)*np.sin(pi*x/.075)**2)
x=np.arange(len(audio))/rate
for hz in [4200,5600]:
 a=sosfilt(butter(3,[hz-380,hz+380],btype='bandpass',fs=rate,output='sos'),rng.normal(size=len(x)))
 audio+=.005*a*(.55+.45*np.sin(2*pi*x*.78))*(.55+.45*np.sin(2*pi*x*58))*np.clip(x,0,1)*np.clip(37-x,0,1)
write('test5.wav',rate,(np.clip(audio,-1,1)*32760).astype('int16'))
def ease(a,b):return float(S((t-a)/(b-a)))
def key(*pts):
 for (a,x),(b,y) in zip(pts,pts[1:]):
  if t<b:return x+(y-x)*ease(a,b)
 return pts[-1][1]
def aim(a,b):
 u=np.array(a);v=np.array(b);u=u/np.linalg.norm(u);v=v/np.linalg.norm(v);c=np.cross(u,v);m=I.copy();m[:3,:3]=Rotation.from_rotvec(c*np.arccos(np.clip(u@v,-1,1))/(np.linalg.norm(c)+1e-9)).as_matrix();return m
def person(g,X,Y,angle,nod,look,lean,sit,step,armL,armR,smile,roll):
 h=1.66 if g else 1.25;hip=.485 if g else .476
 H=hip*h*(1-sit)+(.536 if g else .526)*sit
 root=T(X,Y,H+.008*abs(step))@R(0,0,angle)@D(h)@T(0,0,-hip)
 torso=root@pivot((0,0,hip),R(-lean+sin(t*3)*.65,roll))
 face=torso@pivot((0,0,.835 if g else .785),R(-nod+sin(t*3.7)*.8,roll*.48,look))
 ms=[torso,face]
 for s,(el,hand) in [(-1,armL),(1,armR)]:
  shoulder=np.array([s*.09,-.017,.771] if g else [s*.115,.022,.739])
  elbow=np.array([s*.159,-.014,.658] if g else [s*.20,.019,.739])
  wrist=np.array([s*.247,.018,.54] if g else [s*.294,.03,.739])
  up=aim(elbow-shoulder,el);lo=aim(wrist-elbow,hand)
  ms.extend([torso@pivot(shoulder,up),torso@pivot(shoulder,up)@pivot(elbow,up.T@lo)])
  hook=(ease(3.6,4.54)-ease(5.16,6.23)) if g and s==1 else 0
  thigh=root@pivot((s*.05,0,hip),R(sit*88+s*step*39+hook*7,0,-s*(sit*6+hook*59)))
  ms.extend([thigh,thigh@pivot((s*.05,0,.258 if g else .2696),R(-sit*90-abs(step)*20+hook*4))])
 upload(ms);vao,tex=G if g else B;tex.use()
 talk=(t<3 or 5.35<t<12.3 or 29.9<t<32.08) if g else (3<=t<=5.35 or 12.3<=t<16.1)
 prog['face'].value=(.883 if g else 0.0,float(env[int(clock*100)]) if talk else 0,smile,0 if g else 1)
 prog['color'].value=(-1.,0.,0.);vao.render()
def blend(a,b,u):return np.array(a)*(1-u)+np.array(b)*u
def pose():
 global bx,by,chairX,chairY
 pull=ease(4.44,5.28);move=ease(19.83,20.6)
 chairX=.556-.101*pull-.207*move;chairY=-.105+.08*pull+.025*move
 chair(T(-.203,0,0));chair(T(chairX,chairY,0)@R(0,0,-15+pull*9+move*6))
 gx=-.203;hug=ease(27.4,28.6)
 gl=key((0,-3),(1.8,2),(3.38,-2),(4.25,-28),(5.7,-5),(9,3),(11.8,-2),(16,1),(17.5,-5),(19.7,-50),(26.4,-48),(27.9,-55),(32.6,-49),(34.52,0))
 gn=key((0,5),(1.9,-1),(2.58,5),(3,0),(4.2,38),(5.65,1),(8.9,10),(9.5,2),(12,4),(13,0),(15,7),(16,0),(20,16),(23,1),(26,-2),(28.6,18),(29.95,28),(30.6,12),(31.5,19),(33,12),(34.4,-1))
 lap=([.028,.042,-.16],[-.022,.149,-.062])
 gesture=(ease(5.22,6.25)-ease(7.3,8.25))+.62*(ease(10,10.75)-ease(11.45,12.3))
 r=blend(lap,([.1,.086,-.09],[-.02,.12,.054+sin(t*7)*.022]),gesture)
 r=blend(r,([.136,-.085,-.042],[.074,.135,-.022]),hug)
 laugh=ease(32.7,33.4)-ease(34,34.6)
 person(True,gx,0,-9+9*ease(27,29),gn,gl,4+7*(ease(3.8,4.54)-ease(5.1,6))+laugh*3*sin(t*17),1,0,([- .024,.038,-.16],[.022,.149,-.062]),r,.18+.27*ease(12.5,14)+.55*ease(32,33.6),4*hug)
 bx=key((18.4,1.12),(19.67,.526),(20.62,.395),(21.35,.399),(27.2,.263),(28.1,.24),(28.63,.194))
 by=key((18.4,.88),(19.66,.35),(20.9,.32),(21.35,.33),(27.25,.26),(28.16,0))
 ang=key((18.4,125),(19.63,146),(20.66,151),(21.35,142),(27.32,4),(28.3,0))
 if t<18.4:return
 bn=key((0,11),(1.62,33),(2.28,30),(3.12,1),(3.67,9),(4.3,1),(6,15),(7.26,0),(12.7,-2),(13.12,7),(13.55,0),(15.34,6),(16,14),(17.4,3),(18.42,3),(19.8,13),(21,7),(23,2),(25.4,4),(27.62,18),(28.4,1),(29.37,-3),(31.65,1),(32.37,32),(33.29,0),(34.55,-9))
 bl=key((0,-9),(2,0),(3.5,37),(4.4,23),(6,10),(7.6,40),(14.9,35),(16.3,0),(17.8,10),(19.7,1),(21.1,-18),(22.65,0),(24,10),(26.5,-18),(27.75,20),(29,0),(31.2,3),(32,0),(33.39,47),(33.88,43),(34.68,0))
 sit=ease(27.38,28.16);lean=4+24*(ease(19.27,19.94)-ease(20.65,21.36))+18*(ease(27.1,27.75)-ease(27.75,28.27))+9*(ease(23.7,24.78)-ease(25,25.35))-4*ease(28.4,29.27)+4*sin(t*18)*(ease(32.45,32.93)-ease(33.7,34.29))
 step=sum((ease(a,a+.26)-ease(b-.23,b))*sin((t-a)*v) for a,b,v in [(15.91,17.2,10),(18.31,19.64,10),(26.34,27.36,11)])
 arms=[]
 for s in [-1,1]:
  idle=([s*.024,-s*step*.085,-.14],[-s*.014,.04-s*step*.085,-.135])
  arm=idle
  arm=blend(arm,([s*.02,.09,-.08],[-s*.045,.11,-.068]),ease(19.18,19.82)-ease(20.66,21.27))
  arm=blend(arm,([-s*.012,.028,-.154],[-s*.049,.13,-.157]),ease(27.63,29.24))
  arms.append(arm)
 person(False,bx,by,ang,bn,bl,lean,sit,step,*arms,.1+.24*ease(12.3,13)+.66*ease(32.3,33.1),-5*ease(28,29))

bg=cv2.resize(cv2.imread('kitchen.png'),(N,N),interpolation=cv2.INTER_AREA)
bg=cv2.convertScaleAbs(bg,alpha=1.035,beta=-4)
def frame(time):
 global t,clock
 clock=time;t=time if time<21.35 else time+5;fbo.clear(0,0,0,0);ctx.enable(gl.DEPTH_TEST);pose()
 im=np.frombuffer(fbo.read(components=4),np.uint8).reshape(N,N,4)[::-1]
 out=bg.copy()
 sh=np.zeros((N,N),np.uint8)
 for x,y,w,d,v in [(-.21,.04,.37,.31,106),(chairX,chairY,.32,.29,97),(bx,by,.24,.18,95),(-.14,.43,.26,.12,72)]:
  scale=N*1.12/(2.32-y)
  cv2.ellipse(sh,(round(N*.5+x*scale),round(.36*N+1.02*scale)),(int(w*scale),int(d*scale*.36)),0,0,360,v,-1)
 sh=cv2.resize(cv2.GaussianBlur(cv2.resize(sh,(180,180)),(19,19),4),(N,N))
 out=cv2.multiply(out,cv2.cvtColor(255-sh,cv2.COLOR_GRAY2BGR),scale=1/255)
 cv2.copyTo(cv2.cvtColor(im,cv2.COLOR_RGBA2BGR),im[:,:,3].copy(),out)
 return out

for m in [19.6,22.9,26,30.5]:
 raw=frame(m)
 cv2.imwrite('rig'+str(m)+'.jpg',cv2.resize(raw,(460,460),interpolation=cv2.INTER_AREA))
cv2.imwrite('print5.png',cv2.resize(raw[182:1140,392:1349],(822,837),interpolation=cv2.INTER_AREA))
