"""Replace only the three beast skins and the validated animation deltas."""
from motion import *
from summon_gaits import pack as writezip
import sf_mesh_weights as sw
import struct

def geometry(nif):
    key,=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',nif)
    return 'geometries\\'+key.decode()+'.mesh'

def archive(path,entries):
    with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
        for name,data in entries.items(): z.writestr(name,data)
    with zipfile.ZipFile(path) as z:
        assert len(z.namelist())==len(entries)
        assert all(z.read(name)==data for name,data in entries.items())
    print(path.name,path.stat().st_size)

def build():
    with zipfile.ZipFile(base/'FluxMounts-MO2.zip') as z:
        files={k:z.read(k) for k in z.namelist()}
    assert files[main]==(out/'input.ba2').read_bytes()
    bank=dict(ba.read(out/'input.ba2'))
    report=json.loads((out/'jaw_qa.json').read_text())
    assert len(report)==426
    for k in report:
        assert k+'x' in bank
        bank[k]=(out/k).read_bytes()
    result={}
    for name,folder in zip(species,folders):
        key,=[k for k in bank if k.endswith('\\'+name.lower()+'_body.nif')]
        old=geometry(bank[key])
        raw=(out/key).read_bytes()
        dst=geometry(raw)
        assert b'BSSkin::Instance' in raw and b'Jaw' in raw and dst not in bank
        mesh=(out/dst).read_bytes()
        layout=sw.check(mesh)
        nv=layout['n_verts']
        ni=struct.unpack_from('<I',mesh,4)[0]
        assert ni%3==0 and np.frombuffer(mesh,'<u2',ni,8).max()<nv<65536
        ww=np.frombuffer(mesh,'<u2',layout['n_weights']*2,layout['weights_at']+4).reshape(nv,-1,2)[:,:,1]
        assert np.max(abs(ww.sum(1,dtype=int)-65535))<=3
        bank[key]=raw
        assert not any(old[11:-5].encode() in v for k,v in bank.items() if k.endswith('.nif'))
        del bank[old]
        bank[dst]=mesh
        clips=[v for k,v in report.items() if '\\'+folder+'\\' in k]
        assert len(clips)==142
        result[name]=dict(vertices=nv,triangles=ni//3,blended=int(((ww>0).sum(1)>1).sum()),clips=len(clips),peak_hinge_error_mm=max(c['hinge_error_mm'] for c in clips))
    print(result)
    ba.write(list(bank.items()),out/main)
    assert not ba.check(out/main) and dict(ba.read(out/main))==bank
    files[main]=(out/main).read_bytes()
    archive(out/'FluxAnatomy-MO2.zip',files)
    (out/'AnatomyQA.json').write_text(json.dumps(result,indent=2))
    with zipfile.ZipFile(base/'FluxMounts-Source.zip') as z:
        source={k:z.read(k) for k in z.namelist()}
    for p in [*Path(__file__).resolve().parent.glob('*.py'),*out.glob('*.json'),*out.glob('*.png'),
              *out.glob('Flux*.blend'),*out.glob('Flux*.glb'),base/'FluxMounts-MO2.zip']:
        source[p.relative_to(root).as_posix()]=p.read_bytes()
    source['ANATOMY.md']=b"""Flux Anatomy replaces FluxMounts-MO2. Keep ArcaneConduit enabled.
The MO2 archive carries the previous mount build's shared MadScience DLL. Check local DLL conflicts before enabling.
New editable bodies are under Build/FluxAnatomy. Older Sculpt and Wisps models are inputs.
The GLBs and Blender files contain the rigged bodies. The animation source is motion.py and the input AF bank in FluxMounts-MO2.zip.
Extract at Starfield project root. In ArcaneConduit/tools/summon_anatomy, run detail.py then motion.py in project Python.
Use Blender with BLENDER_USER_SCRIPTS pointing to Build/FluxBases/scripts and the installed Starfield tools.
Run export.py, preview.py, then bites.py separately with -b --factory-startup -t 4 --python-exit-code 1 -P.
Run package.py with project Python. Bites.png isolates decoded peak jaw positions relative to the head in bind pose.
Motion QA checks the jaw hinge after decoding. It does not measure in-game collision or tooth contact.
"""
    archive(out/'FluxAnatomy-Source.zip',source)
if __name__=='__main__':
    if not __debug__:raise RuntimeError('Run with assertions on')
    build()
