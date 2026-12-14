from pathlib import Path
import hashlib,json,sys,struct,csv,re,collections
import numpy as np
root=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(root/'SFMAG/tools'))
from starfield_mesh import read_mesh
out=root/'Build/SpellVisuals'
data=out/'Data'
jobs=json.loads((out/'jobs.json').read_text())
def rows(folder):
    d={}
    for line in (folder/'SFSE/Plugins/ArcaneConduit_BoltLooks.ini').read_text(encoding='utf-8-sig').splitlines():
        if line.startswith('Arc_Spell_'):
            k,value=line.split('=',1)
            if folder==data:assert k.lower() not in d
            d.setdefault(k.lower(),value.split('|'))
    return d
old,now=rows(root/'Data'),rows(data)
assert old.keys()<=now.keys()
assert len(now)==sum(not j.get('hazard') for j in jobs)
assert all(now[k][1:]==old[k][1:] for k in old)
print('Flight retained',len(old),'added',len(now)-len(old))
seen=collections.defaultdict(set)
def unique(kind,blob):
    digest=hashlib.sha256(blob).hexdigest()
    assert digest not in seen[kind],(kind,tag)
    seen[kind].add(digest)
    return digest
report=[]
for j in jobs:
    tag=j['tag']
    name=fr'ArcaneConduit\Runes\{tag}'
    if not j.get('hazard'):
        row=now['arc_spell_'+j['id'].lower()]
        assert row[0]==name+'.nif' and len(row)==8 and np.isfinite(list(map(float,row[1:]))).all()
    nif=(data/'Meshes'/(name+'.nif')).read_bytes()
    assert ('Materials\\'+name+'.mat').encode() in nif
    geom,=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',nif)
    mesh=data/'geometries'/(geom.decode()+'.mesh')
    info=read_mesh(mesh)
    assert info.ok,(tag,info.issues)
    m=mesh.read_bytes()
    n=struct.unpack_from('<I',m,4)[0]
    assert np.frombuffer(m,'<u2',n,8).max()<info.vertex_count
    offset=8+n*2+12
    digest=unique('positions',m[offset:offset+6*info.vertex_count])
    raw=(data/'Materials'/(name+'.mat')).read_text()
    mat=json.loads(raw)
    assert mat['Filename']=='MATERIALS\\'+name+'.mat'
    for obj in mat['Objects']:
        if 'ID' in obj: unique('materialIDs',obj['ID'].encode())
    if '--quick' not in sys.argv:
        for suffix,fmt in [('c',99),('r',80),('n',83),('e',80)]:
            filename='Textures\\'+name+'_'+suffix+'.dds'
            assert json.dumps('Data\\'+filename) in raw
            b=(data/filename).read_bytes()
            assert b[:4]==b'DDS ' and struct.unpack_from('<I',b,148-20)[0]==fmt and struct.unpack_from('<I',b,28)[0]==8
            unique(suffix,b[148:])
    report.append([j['id'],j['group'],j['school'],tag,info.vertex_count,info.triangle_count,digest])
print({k:len(v) for k,v in seen.items()})
if '--quick' not in sys.argv:
    with (out/'verified.csv').open('w',newline='') as f:
        w=csv.writer(f)
        w.writerow(['ID','Theme','School','Asset','Vertices','Triangles','Position SHA256'])
        w.writerows(report)
