from pathlib import Path
import hashlib,sys,shutil
def sha(f):return hashlib.sha256(f.read_bytes()).hexdigest()
src=Path(sys.argv[1])/'XianYing/Content/XianYing'
dst=Path(sys.argv[2])/'XianYing/Content/XianYing'
expected=('Audio/B01Final/','Audio/B02Final/','Maps/Production/living_room.','Environments/OldHouse/GS_LivingRoom.','Environments/OldHouse/B01/','Characters/Grandfather/B0','Cinematics/LS_B0')
files=[f.relative_to(src) for f in src.rglob('*') if f.is_file() and f.relative_to(src).as_posix().startswith(expected) and not f.name.startswith('Grandfather_BaseColor.') and '/Materials/' not in f.as_posix() and not f.name.startswith('M_')]
assert len(files)>=80 and sum(f.suffix=='.umap' for f in files)==1
for f in files:
 if not (dst/f).is_file():raise FileNotFoundError(dst/f)
 if f.suffix in ('.umap','.uasset') and (src/f).stat().st_size!=(dst/f).stat().st_size:print('Header size',f,(src/f).stat().st_size,(dst/f).stat().st_size)
log=[]
for f in sorted(files):
 a,b=src/f,dst/f
 if sha(a)!=sha(b):
  if sys.argv[3]=='install':shutil.copyfile(a,b)
  elif sys.argv[3]=='verify':raise ValueError(f)
  else:print('different',f)
 log.append(sha(a)+'  '+f.as_posix())
if sys.argv[3]=='install':Path(sys.argv[4]).write_text('\n'.join(log),encoding='utf8')
print('XY14',sys.argv[3],len(files),'files',sum((src/f).stat().st_size for f in files))
