from pathlib import Path
import json,sys,shutil,zipfile,subprocess,tempfile,hashlib
from PIL import Image
D=Path(__file__).resolve().parent
E=Path(sys.argv[1]).resolve()
w=D.parents[2]/'Build/FluxConstruct'
root=w/'Backport'
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else None
def copy(a,b):
    b.parent.mkdir(exist_ok=True,parents=True)
    shutil.copyfile(a,b)
actors=json.loads((root/'actors.json').read_text())
fx=json.loads((root/'effects.json').read_text())
orig=json.loads((D.parent/'ImportedSpellSources/UnityBases/actors.json').read_text())
assert {v['key'] for v in actors.values() if not v['folder'].startswith('Variants/')}==set(orig)
assert len(actors)==112
checks=set()
for key,v in actors.items():
    p=root/v['folder']/'Paperdolls/Eight'/(v['key']+'.png')
    if v['folder'].startswith('Variants/'):
        copy(p,root/'Overlay/Paperdolls/Eight'/('summon-'+key.removeprefix('Flux')+'.png'))
    assert digest(p) not in checks,key
    checks.add(digest(p))
    im=Image.open(p).convert('RGBA')
    colors=im.getcolors(41)
    assert colors and len(colors)<=41 and {c[3] for _,c in colors}=={0,255},key
    width,h=v['atlas']
    assert im.size==(width*15,h*8)
    cells=[];heights=[]
    for row in range(8):
        images=[]
        for col in range(15):
            cell=im.crop((col*width,row*h,(col+1)*width,(row+1)*h))
            assert cell.getbbox(),(key,row,col)
            l,t,r,b=cell.getbbox()
            assert l>0 and t>0 and r<width and b<h,(key,row,col,l,t,r,b)
            if col==14 and row<4:heights.append(b-t)
            images.append(cell.tobytes())
        for i,j in [(0,4),(4,8),(8,12),(12,14)]:assert len(set(images[i:j]))==j-i,(key,row,i)
        cells.append(images)
    v['measuredHeight']=max(heights)
    ppu=round(100*max(heights)/v['targetHeight'],4) if abs(max(heights)-v['targetHeight'])>2 else 100
    assert 50<=ppu<=150 and abs(100*max(heights)/ppu-v['targetHeight'])<=2
    v['ppu']=ppu
    if v['folder'].startswith('Variants/'):
        p=root/'Overlay/Paperdolls/Eight'/('summon-'+key.removeprefix('Flux')+'.png')
    if ppu!=100 or p.with_suffix('.ppu').exists():p.with_suffix('.ppu').write_text(str(ppu))
    for col in range(15):assert len(set(r[col] for r in cells))==8,(key,col)
assert len(list((root/'Overlay/Paperdolls/Eight').glob('summon-*.png')))==7
print(len(checks),'unique actor atlases with 8 directions and 15 frames')
for key,val in fx.items():
    p=root/'Overlay/Texture'/(key+'.png')
    assert digest(p)==val['sha256']==digest(root/'Overlay/Assets/WorkshopFX/Sprites'/p.name)
    assert p.with_suffix('.alpha').is_file()
    assert Image.open(p).size==(512,64)
(root/'actors.json').write_text(json.dumps(actors,indent=2))
copy(w/'FieldStudy.png',root/'FieldStudy.png')
for preview in ['PixelStudy.png','EightViews.png','Arms.png','ArmReview.png']:
    if (w/preview).exists():copy(w/preview,root/preview)
copy(D/'install_crcc.py',root/'install_crcc.py')
copy(w/'Bestiary.png',root/'Bestiary.png')
copy(D/'BACKPORT.md',root/'README.md')
copy(w/'motion-audit.json',root/'original-motion.json')
(root/'Preview.html').write_text((D/'viewer.html').read_text(encoding='utf-8-sig').replace('ACTORS',json.dumps(actors)).replace('EFFECTS',json.dumps(fx)),encoding='utf-8')
for action,flags in [('Check',''),('Install','--apply')]:
    (root/(action+'.cmd')).write_text('@echo off\ncd /d "%~dp0"\npython -B install_crcc.py '+flags+'\npause\n',encoding='ascii')
for p in ['CreaturePaperdolls.cs','ModSpriteFx.cs','Eight.cs','MagicPlus/Schools/SchoolSpells.cs']:
    copy(w/'Compile'/p,root/'Source'/p)
dll='CustomRaceClassCreator.dll'
copy(w/'Compile/bin'/dll,root/'Plugin'/dll)
for p in ['CheckFacing.cs','study.py','compare.py','bestiary.py','sample.py','effects.py','raster.cpp','dolls.py','port.py','atlas.py','viewer.html','audit_el.py','bundle.py','install_crcc.py','BACKPORT.md','Eight.cs','spirits.py','metal.py']:
    copy(D/p,root/'Generators'/p)
files={}
for folder in ['Overlay','Bestiary','Source','Plugin']:
    for p in sorted((root/folder).rglob('*')):
        if not p.is_file():continue
        rel=p.relative_to(root/folder)
        target=E/rel if folder!='Plugin' else E.parents[2]/'BepInEx/plugins'/dll
        name=target.relative_to(E.parents[2]).as_posix()
        assert name not in files
        files[name]=[p.relative_to(root).as_posix(),digest(target),digest(p)]
(root/'files.json').write_text(json.dumps(files,indent=1))
cmd=[sys.executable,'-B',str(root/'install_crcc.py')]
subprocess.run(cmd+['--mod',str(E)],check=True)
with tempfile.TemporaryDirectory(dir=w) as td:
    t=Path(td)
    mod=t/'Package/Mod/CustomRaceClassCreator'
    copy(E/'CustomRaceClassCreator.csproj',mod/'CustomRaceClassCreator.csproj')
    for n,(_,before,after) in files.items():
        if before:copy(E.parents[2]/n,t/n)
    # Exercise the same installer outside the deliverable, with its backups confined to the test.
    package=t/'Test'
    for p in ['files.json','install_crcc.py']+[r[0] for r in files.values()]:copy(root/p,package/p)
    test=cmd[:2]+[str(package/'install_crcc.py'),'--mod',str(mod)]
    subprocess.run(test+['--apply'],check=True)
    assert all(digest(t/n)==a for n,(_,b,a) in files.items())
    backup=next((package/'Backups').iterdir())
    subprocess.run(test+['--restore',str(backup)],check=True)
    assert all(digest(t/n)==b for n,(_,b,a) in files.items())
    subprocess.run(['git','apply','--check',str(root/'CRCC.patch')],cwd=mod,check=True)
    subprocess.run(['git','apply',str(root/'CRCC.patch')],cwd=mod,check=True)
    for p in (root/'Source').rglob('*.cs'):
        assert p.read_text(encoding='utf-8-sig')==(mod/p.relative_to(root/'Source')).read_text(encoding='utf-8-sig')
for path,folder in [(w/'CRCC-EightDirections.zip',root),(w/'FluxPact-Source.zip',D)]:
    with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED,compresslevel=3) as z:
        for p in sorted(folder.rglob('*')):
            if not p.is_file() or p.suffix=='.gif' or '__pycache__' in p.parts or 'Backups' in p.parts:continue
            z.write(p,p.relative_to(folder) if folder==root else p.relative_to(D.parents[2]))
        if folder==D:
            for p in (D.parent/'ArcaneSummons').iterdir():
                if p.suffix in ('.blend','.json','.py') or p.name.endswith('Atlas.png') or p.name=='Minerals.png':
                    z.write(p,p.relative_to(D.parents[2]))
            for name in ('actors.json','clips.json'):
                p=D.parent/'ImportedSpellSources/UnityBases'/name
                z.write(p,p.relative_to(D.parents[2]))
            for p in [D.parent/'ArcaneSummons/route_test.cpp',D.parents[2]/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src/SummonActors.h',*list((D.parent/'ArcaneTraversal').glob('*.py')),D.parent/'ArcaneTraversal/pact_probe.json']:
                z.write(p,p.relative_to(D.parents[2]))
    with zipfile.ZipFile(path) as z:assert z.testzip() is None
    print(path,path.stat().st_size)

