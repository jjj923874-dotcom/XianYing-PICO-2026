from pathlib import Path
from PIL import Image,ImageFont,ImageDraw
import struct,sys,json
g=Path(sys.argv[1]);out=g/'Content/Story45'
for level in ('B01','B02'):
 cues=[x for x in json.load(open(Path(__file__).with_name('cues14.json'),encoding='utf8')) if x[0]==level]
 times=sorted(set(t for _,a,b,_ in cues for t in [a,b]))
 events=[]
 for a,b in zip(times,times[1:]):
  lines=[s for _,c,d,s in cues if c<=a<d]
  if lines:events.append((a,b,lines))
 w=960;y=0;im=Image.new('RGBA',(w,4096),(0,0,0,0));draw=ImageDraw.Draw(im)
 entries=[]
 events.append((-2.,-1.,['按右扳机或右手捏合拍照']))
 for a,b,lines in events:
  top=y
  widths=[]
  for line in lines:
   for sz in range(42,15,-1):
    font=ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc',sz)
    width=draw.textlength(line,font)
    if width<925:break
   draw.text((480,y+32),line,font=font,anchor='mm',fill=(255,249,234,255),stroke_width=3,stroke_fill=(23,12,25,232))
   widths.append(width);y+=64
  entries.append(struct.pack('<ffiii',a,b,top,y,int(max(widths))+32));y+=4
 assert y<=4096
 (out/(level+'_Cues.bin')).write_bytes(struct.pack('<ii',len(entries),y)+b''.join(entries)+im.crop((0,0,960,y)).convert('RGBA').tobytes('raw','BGRA'))
 print(level,len(cues),len(entries),y)
