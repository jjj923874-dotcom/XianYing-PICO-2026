from pathlib import Path
from PIL import Image
import struct
root=Path(__file__).resolve().parents[2]
im=Image.open(root/'Saved/portrait12.png').convert('RGBA')
w,h=im.size
# Camera's square opening spans 0.509 of the horizontal FOV projection at 5:4.
s=min(w/900,h/720)
cx,cy=w/2,h/2-40*s
edge=round(400*s)
x,y=round(cx-edge/2),round(cy-edge/2)
photo=im.crop((x,y,x+edge,y+edge))
photo.save(root/'SourceArt/Dining/Generated13/Portrait.png')
(root/'Content/Story45/print.bin').write_bytes(struct.pack('<ii',edge,edge)+photo.tobytes('raw','BGRA'))
print(im.size,photo.size)

