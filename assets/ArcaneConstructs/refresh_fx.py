"""Convert the revised CRCC library to DDS without changing the original Unity extraction."""
from pathlib import Path
import hashlib,sys,json,zipfile,subprocess
from PIL import Image
D=Path(__file__).resolve().parent
root=D.parents[2]
w=root/'Build/FluxConstruct'
src=w/'Backport'
sys.path[:0]=[str(root),str(root/'Tools/unity2sf')]
import sfpaths
from sf_textures import FORMATS
fx=json.loads((src/'effects.json').read_text())
orig=json.loads((D.parent/'ImportedSpellSources/UnityBases/clips.json').read_text())
assert set(orig)<=set(fx) and len(fx)==111
out=w/'Refresh/FX'
folder=out/'Textures/FluxBases/FX'
folder.mkdir(parents=True,exist_ok=True)
inputs=[]
for key,row in fx.items():
    p=src/'Overlay/Texture'/(key+'.png')
    assert hashlib.sha256(p.read_bytes()).hexdigest()==row['sha256']
    inputs.append(str(p))
fmt,srgb=FORMATS['color']
for i in range(0,len(inputs),24):
    subprocess.run([str(sfpaths.location('texconv')),'-y','-nologo','-f',fmt,'-dx10','-m','0','-o',str(folder)]+(['-srgb'] if srgb else [])+inputs[i:i+24],check=True,stdout=subprocess.DEVNULL)
with zipfile.ZipFile(w/'FluxFX-Refresh.zip','w',zipfile.ZIP_DEFLATED) as z:
    for key,row in fx.items():
        p=folder/(key+'.dds')
        with Image.open(p) as im:
            assert im.size==(512,64)
            alpha=im.getchannel('A')
            assert all(alpha.crop((j*64,0,(j+1)*64,64)).getbbox() for j in range(8)),key
        rel=p.relative_to(out).as_posix()
        if key in orig:assert rel==orig[key]['texture']
        row.update(texture=rel,frames=8,seconds=.7,side=64,dds_sha256=hashlib.sha256(p.read_bytes()).hexdigest())
        z.write(p,rel)
        z.write(src/'Overlay/Texture'/(key+'.png'),'strips/'+key+'.png')
    assert len({v['dds_sha256'] for v in fx.values()})==len(fx)
    z.writestr('clips.json',json.dumps(fx,indent=2))
    z.writestr('README.txt','Starfield authoring assets only. The 53 existing paths match FluxBases. The other 58 need effect bindings. Each strip has eight horizontal frames. No game records are included.')
print(len(fx),'unique DDS flipbooks,',len(orig),'existing texture paths')
