"""Assemble the isolated MO2 data folder after the native, motion and art builds."""
from pathlib import Path
import json,hashlib,struct,sys,shutil,zipfile,subprocess
root=Path(__file__).resolve().parents[4]
sys.path.insert(0,str(root/'ArcaneConduit/tools'))
import nif_collision as nc
import material_links
import workbench
work=root/'Build/Aetherguard-Whip'
stage=work/'Data'
base=root/'Build/Aetherguard-Wear/Stage/Data'
plugin=Path('SFSE/Plugins/MadScience.dll')
archive=Path('ArcaneConduit-Aetherguard - Main.ba2')
assert 'build ok' in (work/'native.log').read_text()
assert (stage/archive).read_bytes()==(work/'Animations/Data'/archive).read_bytes()
for f in base.rglob('*'):
    if f.is_file():
        rel=f.relative_to(base)
        if rel in [plugin,archive]: continue
        (stage/rel).parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(f,stage/rel)
shutil.copyfile(root/'Build/Data'/plugin,stage/plugin)
side=Path('SFSE/Plugins/MadScience/Segments/weap_magitech_whip.flp.json')
(stage/side).parent.mkdir(exist_ok=True,parents=True)
flp=json.loads((root/'Data'/side).read_bytes())
flp['comment']='Segmented whip. The twelve seats drive physics. The flexible braid and ProjectileNode follow the seats.'
for part in flp['segments']:
    part['mat'],part['hardness']={'handle':('leather',.38),'lash':('titanium',.78),'tip':('glass',.63)}[part['group']]
(stage/side).write_text(json.dumps(flp,indent=2))
seats=[a['node'] for a in json.loads((stage/side).read_bytes())['segments']]
assert seats==[f'Seg_{i:02}' for i in range(12)]
nif=nc.NifFile((stage/'Meshes/ArcaneConduit/weap_magitech_whip.nif').read_bytes())
parts=json.loads((work/'surfaces.json').read_text())
names=set()
files=set()
for k,b in nif.blocks:
    if k!='BSGeometry': continue
    name=nif.strings[struct.unpack_from('<I',b)[0]]
    assert name not in names
    names.add(name)
    mesh=Path('Geometries')/(b[145:186].decode()+'.mesh')
    files.add(mesh)
    pts,faces=nc.read_mesh(stage/mesh)
    assert (faces.size,len(pts))==struct.unpack_from('<II',b,129)
    shader=nif.blocks[struct.unpack_from('<I',b,120)[0]][1]
    mat=nif.strings[struct.unpack_from('<I',shader)[0]]
    extra=nif.blocks[struct.unpack_from('<I',b,8)[0]][1]
    assert struct.unpack_from('<I',extra,4)[0]==material_links.material_id(mat)
    data=json.loads((stage/mat).read_text())
    assert data['Filename'].lower()==mat.lower()
    for obj in data['Objects']:
        for comp in obj.get('Components',[]):
            texture=comp.get('Data',{}).get('FileName','')
            if not texture.lower().endswith('.dds'): continue
            path=Path(texture)
            assert path.parts[0].lower()=='data' and path.parts[2].lower()=='arcaneconduit'
            files.add(path.relative_to('Data'))
assert names=={a['name'] for a in parts}
markers=[b for k,b in nif.blocks if k=='NiNode' and struct.unpack_from('<I',b)[0]==nif.strings.index('ProjectileNode')]
assert len(markers)==1 and nc.Node.parse(markers[0]).children==[]
tip=next(row['center'] for row in parts if row['name']=='Seg_11')
assert all(abs(x-y)<1.e-5 for x,y in zip(struct.unpack_from('<3f',markers[0],20),(tip[0],tip[1]+.074,tip[2])))
assert all(f'AW_Link_{i:02}' in names for i in range(1,12))
assert all('ARC_NP_'+n in nif.strings for n in seats[1:])
for rel in files:
    if rel.suffix=='.dds':
        (stage/rel).parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(root/'Data'/rel,stage/rel)
    assert (stage/rel).is_file()
moves='SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets'
subprocess.run([work/'combat/Release/aetherguard_combat_check.exe',root/'ArcaneConduit/docs/Aetherguard-Concepts/Combat/Movesets',stage/moves],check=True)
# Restrict the archive to this version's references even after iterative exports.
paths={p.relative_to(base) for p in base.rglob('*') if p.is_file()} | files | {side,Path(moves)/'whip.aeg',Path('Meshes/ArcaneConduit/weap_magitech_whip.nif')}
paths.update(p.relative_to(stage) for p in (stage/'Materials/ArcaneConduit').glob('aw_whip_*.mat'))
paths.add(Path(workbench.build()))
for rel in paths:
    if rel.suffix.lower() in ('.esm','.esl','.esp'):
        p=workbench.Plugin.load(stage/rel)
        assert p.masters==['Starfield.esm'],(rel,p.masters)
        print(rel,p.kind,p.masters)
script=Path('Scripts/arc_whipdisarm.pex')
scripts=root/'ArcaneConduit/Papyrus/Source'
baseScripts=root/'Data/Scripts/Source'
dest=(stage/script).parent
dest.mkdir(parents=True,exist_ok=True)
subprocess.run([root/'Tools/Papyrus Compiler/PapyrusCompiler.exe',scripts/'arc_whipdisarm.psc',
                f"-import={scripts};{baseScripts/'Base'};{baseScripts}",f"-output={dest}",
                f"-flags={baseScripts/'Starfield_Papyrus_Flags.flg'}","-release","-final","-optimize"],
               cwd=dest,check=True)
assert b'ReleaseGrip' in (stage/script).read_bytes()
paths.add(script)
manifest={p.as_posix():hashlib.sha256((stage/p).read_bytes()).hexdigest() for p in sorted(paths)}
(work/'manifest.json').write_text(json.dumps(manifest,indent=2))
with zipfile.ZipFile(work/'Aetherguard-Whip.zip','w',zipfile.ZIP_DEFLATED,compresslevel=3) as z:
    for p in manifest: z.write(stage/p,p)
with zipfile.ZipFile(work/'Aetherguard-Whip.zip') as z:
    assert all(hashlib.sha256(z.read(p)).hexdigest()==h for p,h in manifest.items())
print(len(manifest),'verified files',len(names),'weapon surfaces',len(seats),'rig parts')
