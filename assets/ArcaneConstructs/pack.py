"""Repack the verified baseline and the new bodies in an isolated staging tree."""
from beast_roster import beast_names,beast_routes
from pathlib import Path
from roster import names
from wisp_roster import wisp_names
names=names+wisp_names+beast_names
import sys, json, shutil, struct
from zipfile import ZipFile, ZIP_DEFLATED
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxConstruct'
stage=out/'Combined/Data'
overlay=out/'Overlay'
base=root/'Build/FluxSummons'
sys.path[:0]=[str(root/'Tools/unity2sf'),str(root/'ArcaneConduit/tools')]
import unity2sf,ba2_pack
from plugin_doc import PluginDocument
source=json.loads((base/'Combined/FluxSummons/manifest.json').read_text())
plugin='FluxSummons.esm'
original=PluginDocument.load(base/'Data'/plugin).by_edid()
records=PluginDocument.load(overlay/plugin).by_edid()
assert len(records)==len(original)+3*len(names)+4
for key,r in original.items():
    assert records[key].payload==r.payload and records[key].form_id==r.form_id
for name in names:
    assert 'Arc_NPC_'+name in records
files={}
def copy(p,folder):
    dest=stage/p.relative_to(folder)
    dest.parent.mkdir(parents=True,exist_ok=True)
    if dest in files:
        assert dest.read_bytes()==p.read_bytes()
    else:
        shutil.copyfile(p,dest)
        files[dest]=p
for model in source['models'].values():
    for f in model['staged']:copy(Path(f),base/'Data')
extra=[overlay/f for f in json.loads((out/'actors.json').read_text())]
assert len(extra)==6*len(names)
for p in extra:copy(p,overlay)
shutil.copyfile(overlay/plugin,stage/plugin)
unity2sf.WORK_ROOT=stage.parent
job=stage.parent/'FluxSummons'
job.mkdir(exist_ok=True)
(job/'manifest.json').write_text(json.dumps(dict(stage=str(stage),models={'combined':dict(ok=True,staged=list(map(str,files)))}),indent=2))
assert unity2sf.main(['pack','--mod','FluxSummons','--plugin',plugin])==0
main=stage/'FluxSummons - Main.ba2'
tex=stage/'FluxSummons - Textures.ba2'
seen=set()
for name,blob in ba2_pack.read(main):
    p=stage/name
    assert p in files and files[p].read_bytes()==blob
    seen.add(p)
with tex.open('rb') as f:
    magic,version,kind,n,offset=struct.unpack('<4sI4sIQ',f.read(24))
    assert magic==b'BTDX' and kind==b'DX10' and n==sum(p.suffix=='.dds' for p in files)
    f.seek(offset)
    for _ in range(n):
        p=stage/f.read(int.from_bytes(f.read(2),'little')).decode()
        assert p in files and p.suffix=='.dds'
        seen.add(p)
assert seen==set(files)
print('Verified',len(records),'records,',len(seen)-n,'main files and',n,'textures')
dest=out/'FluxSummons-Actors-Test.zip'
with ZipFile(dest,'w',ZIP_DEFLATED) as z:
    for p in (stage/plugin,main,tex):z.write(p,p.name)
with ZipFile(dest) as z:assert z.testzip() is None
