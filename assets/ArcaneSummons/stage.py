"""Build the optional FluxSummons companion and verify its model and clip references."""
import json,struct,sys,numpy as np
from pathlib import Path
D=Path(__file__).resolve().parent
root=D.parents[2]
sys.path.insert(0,str(root/'ArcaneConduit/tools'))
sys.path.insert(0,str(root/'Tools/unity2sf'))
from sfplugin import write_flat_plugin, validate_plugin, validate_ck_load_safety
from sfform import hazd
import unity2sf,ba2_pack
import golem
from conduit_aster import co
data=root/'Build/FluxSummons/Data'
def clips(p):
    raw=p.read_bytes()
    length=struct.unpack_from('<I',raw,12)[0]
    g=json.loads(raw[20:20+length])
    binary=raw[28+length:]
    def read(i):
        acc=g['accessors'][i]
        view=g['bufferViews'][acc['bufferView']]
        width={'VEC3':3,'VEC4':4,'SCALAR':1}[acc['type']]
        return np.frombuffer(binary,'<f4',acc['count']*width,view.get('byteOffset',0)+acc.get('byteOffset',0)).reshape(-1,width)
    assert len(g['skins'])==1 and len(g['animations'])==5
    for clip in g['animations']:
        changes=0
        for sampler in clip['samplers']:
            v=read(sampler['output'])
            assert np.isfinite(v).all()
            if np.ptp(v,axis=0).max()>.001:changes+=1
        assert changes,clip['name']
        print(clip['name'],changes,'moving channels')
for p in D.glob('Arcane*.glb'):clips(p)
nif=data/'Meshes/FluxSummons/FluxTurret.nif'
seen={}
for _,name,g in co.cs.geometry_blocks(co.cs.NifFile(nif.read_bytes())):
    a=co.cs.mesh_slots_at(g)
    path=data/'geometries'/(g[a+17:a+58].decode()+'.mesh')
    b=path.read_bytes()
    off=8+struct.unpack_from('<I',b,4)[0]*2
    scale,_,n=struct.unpack_from('<fII',b,off)
    verts=np.frombuffer(b,'<i2',n*3,off+12).reshape(-1,3)*scale/32767
    seen[name]=verts
assert set(seen)=={'FluxTurret_0','FluxTurret_1','FluxTurret_2'}
assert abs(seen['FluxTurret_0'][:,2].min())<.001
assert seen['FluxTurret_1'][:,2].max()>.84
assert seen['FluxTurret_2'][:,1].min()>.10
plugin=data/'FluxSummons.esm'
record=hazd('Arc_Hazd_FluxSentryBody',0xFE000800,model=r'FluxSummons\FluxTurret.nif',
            full='Flux Sentry',lifetime=300.,target_interval=1.,interval=1.,flags=74,gravity=0.)
write_flat_plugin(plugin,masters=['Starfield.esm'],records=[record,*golem.records()],author='Arendeth',
    description='Flux Sentry, golems and Treant for Arcane Conduit.',
    next_object_id=0x80f,is_esm=True,small=True)
errors=validate_plugin(plugin)[1:]
safety=validate_ck_load_safety(plugin)
assert not errors and safety[0].startswith('[ck-load-safety OK'),(errors,safety)
manifest=json.loads((unity2sf.WORK_ROOT/'FluxSummons/manifest.json').read_text())
manifest['models']['Golem']={'ok':True,'staged':golem.assemble(data)}
unity2sf.WORK_ROOT=data.parent/'Combined'
job=unity2sf.WORK_ROOT/'FluxSummons'
job.mkdir(parents=True,exist_ok=True)
(job/'manifest.json').write_text(json.dumps(manifest,indent=1))
assert unity2sf.main(['pack','--mod','FluxSummons','--plugin',plugin.name])==0
for name,b in ba2_pack.read(data/'FluxSummons - Main.ba2'):
    assert (data/name).read_bytes()==b
with (data/'FluxSummons - Textures.ba2').open('rb') as f:
    magic,ver,kind,n,offset=struct.unpack('<4sI4sIQ',f.read(24))
    assert (magic,kind,n)==(b'BTDX',b'DX10',15)
    f.seek(offset)
    for i in range(n):
        assert (data/f.read(int.from_bytes(f.read(2),'little')).decode()).is_file()
print('Staged and verified',plugin)
