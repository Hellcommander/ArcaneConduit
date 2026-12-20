from pathlib import Path
import sys,json,zipfile,struct
D=Path(__file__).resolve().parent
o=D.parents[2]/'Build/FluxMotion'
qa={}
for name in ['FluxClayGolem','FluxIronGolem','FluxStoneGolem']:
    raw=(o/(name+'.glb')).read_bytes()
    magic,version,size,n,kind=struct.unpack_from('<4s4I',raw)
    assert magic==b'glTF' and size==len(raw) and version==2
    doc=json.loads(raw[20:20+n])
    assert len(doc['meshes'])==len(doc['skins'])==1
    assert len(doc['skins'][0]['joints'])==20 and len(doc['images'])==3
    assert all('bufferView' in a for a in doc['images'])
    triangles=sum(doc['accessors'][p['indices']]['count']//3 for p in doc['meshes'][0]['primitives'])
    assert triangles==len(json.loads((o/(name+'.json')).read_text())[1])
    qa[name]=dict(triangles=triangles,joints=20,embedded_images=3)
if '--release' in sys.argv:
    with zipfile.ZipFile(o/'FluxMotion-v6-MO2.zip') as prev,zipfile.ZipFile(o/'FluxMotion-v7-MO2.zip') as current:
        before=set(prev.namelist());after=set(current.namelist())
        assert len(before)==len(after)==230
        assert len(before-after)==len(after-before)==3
        assert all(k.endswith('.mesh') for k in before^after)
        changed=[k for k in before&after if prev.read(k)!=current.read(k)]
        bodies=[k for k in changed if k.endswith('.nif')]
        assert len(bodies)==3 and all(any(x in Path(k).stem.lower() for x in ['claygolem','irongolem','stonegolem']) for k in bodies)
        assert all(k.endswith(('.nif','.af')) for k in changed)
        print('Changed animation files',len(changed)-3,'bodies',len(bodies))
print(qa)
(o/'kiln_check.json').write_text(json.dumps(qa,indent=2))
