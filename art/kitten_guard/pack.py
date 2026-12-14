"""Build an MO2 loose-file option against the installed TRELLIS gear release."""
from pathlib import Path
import re,sys,struct,shutil,zipfile
here=Path(__file__).resolve().parent
root=here.parents[2]
sys.path.insert(0,str(root/'ArcaneConduit/tools'))
import kitten_gear_art as gear
nc=gear.nif_collision
job=root/'Build/RoboKitten-OpenGuard'
out=job/'Mod'
part,geo=gear.read_part(job)
def guard(n):
    matches=[i for i,(kind,b) in enumerate(n.blocks) if kind=='BSGeometry' and n.strings[struct.unpack_from('<i',b)[0]]=='RKG_09']
    assert len(matches)==1
    return matches[0]
def children(n,ids):
    node=nc.Node.parse(n.blocks[0][1])
    node.children=ids
    n.blocks[0]=('NiNode',node.encode())
s=nc.NifFile(part)
idx=guard(s)
children(s,[idx])
ref=re.search(gear.PATTERN,s.blocks[idx][1]).group().decode().replace(chr(92),'/')
key='geometries/'+ref+'.mesh'
(out/key).parent.mkdir(parents=True,exist_ok=True)
(out/key).write_bytes(geo[key])
def patch(data):
    original=nc.NifFile(data)
    i=guard(original)
    # Remap the guard through the standard merger at its existing six block indices.
    prefix=nc.NifFile(data)
    prefix.blocks=prefix.blocks[:i-5]
    children(prefix,[])
    merged,names=gear.merge(prefix.encode(),s.encode())
    assert names==['RKG_09']
    temp=nc.NifFile(merged)
    assert temp.strings==original.strings and len(temp.blocks)==i+1
    assert [t for t,b in original.blocks[i-5:i+1]]==[t for t,b in temp.blocks[-6:]]
    assert original.blocks[i-5:i-3]==temp.blocks[-6:-4]
    original.blocks[i-3:i+1]=temp.blocks[-4:]
    result=original.encode()
    check=nc.NifFile(result)
    assert guard(check)==i and result.count(b'RKG_')==98
    assert check.blocks[i][1][20]&1
    assert all(a==b for j,(a,b) in enumerate(zip(nc.NifFile(data).blocks,check.blocks)) if not i-3<=j<=i)
    return result
count=0
for path,data in gear.ba2_pack.read(next((root/'Data').glob('ArcaneConduit_RoboKitten*Main.ba2'))):
    if path.startswith(gear.BODY_DIR+'robokitten_body') and path.endswith('.nif'):
        dest=out/path
        dest.parent.mkdir(parents=True,exist_ok=True)
        dest.write_bytes(patch(data))
        count+=1
assert count==8
print('Verified',count,'bodies')
stage=job/'materials_stage'
(stage/gear.MAT).mkdir(parents=True,exist_ok=True)
shutil.copy2(root/'Data'/gear.MAT/'RoboKitten_Body.mat',stage/gear.MAT)
gear.surfaces(job,stage)
shutil.copytree(stage/gear.TEX,out/gear.TEX,dirs_exist_ok=True)
files=[p for p in out.rglob('*') if p.is_file()]
assert len(files)==12
with zipfile.ZipFile(job/'RoboKitten-OpenGuard.zip','w',zipfile.ZIP_DEFLATED) as z:
    for p in files:z.write(p,p.relative_to(out))
with zipfile.ZipFile(job/'RoboKitten-OpenGuard.zip') as z: assert z.testzip() is None

