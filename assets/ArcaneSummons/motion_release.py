"""Build a loose MO2 override for either the older unmanaged installation or Fliers."""
from pathlib import Path
import sys,zipfile,struct,re,json,numpy as np
from PIL import Image
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxMotion'
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
import ba2_pack as ba,sf_mesh_weights as sw
def bank(p):return {k.lower():v for k,v in ba.read(p)}
current=bank(out/'input.ba2')
installed=bank(root/'Data/FluxSummons - Main.ba2')
files={}
edits=json.loads((out/'verification.json').read_text())
for k,v in current.items():
    if k.startswith('meshes\\actors\\fluxstonegolem\\animations\\') and k.endswith(('.af','.afx')):
        assert k in installed
        if k.endswith('.af') and Path(k).stem in edits:v=(out/'Data'/k).read_bytes()
        files[k]=v
    if k.endswith('animationoffsets\\17616021199263532571.txt'):files[k]=v
    if 'fluxstonegolem' in k and k.endswith('.rig'):assert installed[k]==v==(out/'skeleton.rig').read_bytes()
assert len(files)==205 and len(edits)==52
stats={}
for name in json.loads((out/'motion_check.json').read_text()):
    base=out if name.endswith('Golem') else out.parent/'FluxOssuary'
    k,=[k for k in current if k.endswith('\\'+name.lower()+'_body.nif')]
    assert k in installed
    raw=(base/k).read_bytes()
    ref,=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',raw)
    geom='geometries\\'+ref.decode()+'.mesh'
    mesh=(base/geom).read_bytes()
    s=sw.check(mesh)
    nv=s['n_verts']
    ni=struct.unpack_from('<I',mesh,4)[0]
    assert ni%3==0 and np.frombuffer(mesh,'<u2',ni,8).max()<nv<65536
    weights=np.frombuffer(mesh,'<u2',s['n_weights']*2,s['weights_at']+4).reshape(nv,-1,2)[:,:,1]
    assert np.max(abs(weights.sum(1,dtype=int)-65535))<=3
    stats[name]=dict(vertices=nv,triangles=ni//3)
    files[k]=raw;files[geom]=mesh
    mat='materials\\fluxgolembake\\'+(name+'_'+name+'Surface.mat').lower()
    assert mat.encode() in raw.lower() and installed[mat]==current[mat]
    for tag in ['rough','normal','color']:
        tex='textures\\fluxgolembake\\'+(name+'_'+name+'Surface_'+tag+'.dds').lower()
        rawtex=(base/tex).read_bytes()
        assert tex.split('\\')[-1].encode() in current[mat].lower()
        width=2048 if base==out else 1024
        assert rawtex[:4]==b'DDS ' and struct.unpack_from('<II',rawtex,12)==(width,width)
        assert struct.unpack_from('<I',rawtex,28)[0]==width.bit_length()
        files[tex]=rawtex
print(stats,flush=True)
(out/'mesh_qa.json').write_text(json.dumps(stats,indent=2))
def archive(tag,items):
    p=out/('FluxMotion-v7-'+tag+'.zip')
    with zipfile.ZipFile(p,'w',zipfile.ZIP_DEFLATED) as z:
        for k,v in items.items():z.writestr(Path(k).as_posix(),v)
    with zipfile.ZipFile(p) as z:
        assert len(z.namelist())==len(items)
        for k,v in items.items():assert z.read(Path(k).as_posix())==v
    print(p.name,len(items),p.stat().st_size,flush=True)
archive('MO2',files)
feet=[Image.open(out/'footwork'/('%03d.png'%j)).convert('RGB') for j in range(24)]
feet[0].save(out/'ToeOff.webp',save_all=True,append_images=feet[1:],duration=[33,33,34]*8,loop=0,quality=92)
assert Image.open(out/'ToeOff.webp').n_frames==24
duo=[Image.open(out/'grip'/('%03d.png'%j)).convert('RGB') for j in [*range(24),*range(68)]]
duo[0].save(out/'Grip.webp',save_all=True,append_images=duo[1:],duration=[33,33,34]*30+[33,34],loop=0,quality=88)
assert Image.open(out/'Grip.webp').n_frames==92
paths=[D/n for n in ['wrist_check.py','fist_preview.py','shoulder_check.py','kiln_check.py','kiln.py','kiln_maps.py','kiln_preview.py','toe_check.py','punch_check.py','motion_library.py','elbow_check.py','geometry.json','motion.py','motion_pack.py','sample_motion.py','stone.py','stone_export.py','stone_maps.py','stone_preview.py','motion_skin_check.py','motion_release.py','compare_downloads.py','Motion.md']]
paths.extend(out/n for n in ['contact.json','ToeOff.webp','Claws.png','impact_qa.json','elbows.json','verification.json','mesh_qa.json','motion_check.json','FluxStoneGolem-Motion.blend','FluxStoneGolem.blend','FluxStoneGolem.glb','FluxStoneGolem.json'])
paths.extend(out.glob('Flux*.png'))
for model in ['FluxClayGolem','FluxIronGolem']:
    paths.extend(out/(model+suffix) for suffix in ['.glb','.blend','.json','-Motion.blend'])
paths.extend(out/n for n in ['Hands.png','kiln_check.json','Grip.png','GripCoil.png','GripDrive.png','Grip.webp'])
paths.extend((root/'ArcaneConduit/tools/summon_ossuary').glob('*.py'))
for ext in ('*.blend','*.glb','Flux*.json','Flux*.png'):paths.extend((out.parent/'FluxOssuary').glob(ext))
paths.extend((out/'Reference').glob('*'))
paths.append(out/'source_comparison.json')
archive('Source',{p.relative_to(root).as_posix():p.read_bytes() for p in paths})


