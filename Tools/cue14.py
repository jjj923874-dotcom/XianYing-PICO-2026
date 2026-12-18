import json,struct,re,sys
from pathlib import Path
timeline=json.loads(Path(__file__).with_name('timeline.json').read_text())
out=[]
for f in sorted((Path(__file__).resolve().parents[1]/'Donor14/XianYing/Content/XianYing/Audio').glob('B0*Final/*.uexp')):
 b=f.read_bytes()
 if not b.startswith(bytes.fromhex('0e040606')):continue
 start,end,offset=timeline[f.stem][0]
 assert not offset
 count=struct.unpack_from('<i',b,18)[0]
 i=22;events=[]
 for j in range(count):
  assert b[i:i+7]==bytes.fromhex('000502000000ff'),(f,i,b[i:i+18])
  flag=struct.unpack_from('<I',b,i+7)[0];i+=11
  text=''
  if flag:
   n=-struct.unpack_from('<i',b,i)[0];i+=4
   assert 0<n<500
   text=b[i:i+n*2].decode('utf-16-le').strip('\0');i+=2*n
  t=struct.unpack_from('<f',b,i)[0];i+=4
  events.append((t+start,text))
 for j,(t,line) in enumerate(events):
  if line:out.append([f.stem[:3],round(t,3),round(min(end,events[j+1][0] if j+1<len(events) else end),3),line])
 print(f.stem,count,events[0],events[-1])
print(len(out))
Path(__file__).with_name('cues14.json').write_text(json.dumps(sorted(out),ensure_ascii=False,indent=1),encoding='utf8')
