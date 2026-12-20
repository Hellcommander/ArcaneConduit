"""Stage an isolated test overlay on top of the current FluxSummons build."""
from pathlib import Path
import sys,struct,json,numpy as np,re,shutil
from dataclasses import replace
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxConstruct'
base=root/'Build/FluxSummons'
data=out/'Overlay'
data.mkdir(exist_ok=True)
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
from plugin_doc import PluginDocument
from sfplugin import validate_plugin,validate_ck_load_safety
from sfform import arma,armo,npc,ARMA_IS_SKIN
import anim_textdata as at
from roster import models
from wisp_roster import wisps,wisp_names
plugin=data/'FluxSummons.esm'
doc=PluginDocument.load(base/'Data'/plugin.name)
rec=doc.by_edid()
rid=rec['Arc_Race_FluxStoneGolem'].form_id
for name,title,aid,hp in models:
    assert not set(range(aid,aid+3)).intersection(r.form_id for r in doc.iter_records())
    assert 'Arc_NPC_'+name not in rec
    rel=fr'Actors\FluxStoneGolem\Mesh\{name}_Body\{name}_Body.nif'
    addon=arma('Arc_ARMA_'+name,aid,race=rid,flags=ARMA_IS_SKIN,model=rel)
    armor=armo('Arc_ARMO_'+name,aid+1,race=rid,full=title,addons=[(0,aid)])
    unit=npc('Arc_NPC_'+name,aid+2,full=title,race=rid,skin=aid+1,level=20,aggression=0,confidence=4,health=hp,action_points=65,keywords=[rec['Arc_KW_FluxStoneConstruct'].form_id])
    idx=next(i for t,i,j in at.pr._subs(unit.payload) if t==b'AIDT')
    unit=replace(unit,payload=unit.payload[:idx]+at.pr._sub(b'PRPS',rec['Arc_NPC_FluxStoneGolem'].sub(b'PRPS'))+unit.payload[idx:])
    assert doc.inject_records([addon,armor,unit])==3
# Match the installed custom flight graph, attachment data and movement properties.
# Strip all Conduit-local keywords and replace its skin with the new default.
conduit=PluginDocument.load(root/'Data/ArcaneConduit.esm').by_edid()
flight=conduit['Arc_Race_FogWisp']
from sfform import kywd
wk=kywd('Arc_KW_FluxWisp',0xfe00085e,full='Conjured Wisp')
assert doc.inject_records([wk])==1
wrid=0xfe00085f
fields={b'KSIZ':struct.pack('<I',1),b'KWDA':struct.pack('<I',wk.form_id),b'EDID':b'Arc_Race_FluxWisp\0',b'FULL':b'Conjured Wisp\0',
        b'DESC':b'A floating spirit bound to its summoner.\0',b'WNAM':struct.pack('<I',0xfe000861)}
payload=b''.join(at.pr._sub(tag,fields[tag]) if tag in fields else flight.payload[i:j]
                 for tag,i,j in at.pr._subs(flight.payload) )
for raw in conduit.values():
    if raw.form_id>>24==0xfe:assert struct.pack('<I',raw.form_id) not in payload.replace(fields[b'WNAM'],b'').replace(fields[b'KWDA'],b''),raw.form_id
flight=replace(flight,form_id=wrid,payload=payload,_subs=None,_raw=None,_raw_payload=None)
assert doc.inject_records([flight])==1
for spell,stem,title,local,hp,scale in wisps:
    name='Flux'+stem
    aid=0xfe000000+local
    rel=fr'Actors\FogWisp\Mesh\{name}_Body\{name}_Body.nif'
    addon=arma('Arc_ARMA_'+name,aid,race=wrid,flags=ARMA_IS_SKIN,model=rel)
    armor=armo('Arc_ARMO_'+name,aid+1,race=wrid,full=title,addons=[(0,aid)])
    unit=npc('Arc_NPC_'+name,aid+2,full=title,race=wrid,skin=aid+1,level=12,aggression=0,confidence=4,health=hp,action_points=60,keywords=[wk.form_id])
    idx=next(i for t,i,j in at.pr._subs(unit.payload) if t==b'AIDT')
    props=conduit['Arc_NPC_FogWispSporeling'].sub(b'PRPS')
    unit=replace(unit,payload=unit.payload[:idx]+at.pr._sub(b'PRPS',props)+unit.payload[idx:])
    assert doc.inject_records([addon,armor,unit])==3
from beast_roster import beasts,beast_names
flight=conduit['Arc_Race_Burrowback']
from sfform import kywd
wk=kywd('Arc_KW_FluxBeast',0xfe00087b,full='Bound Beast')
assert doc.inject_records([wk])==1
wrid=0xfe00087c
fields={b'KSIZ':struct.pack('<I',1),b'KWDA':struct.pack('<I',wk.form_id),b'EDID':b'Arc_Race_FluxBeast\0',b'FULL':b'Bound Beast\0',
        b'DESC':b'A beast bound to its summoner.\0',b'WNAM':struct.pack('<I',0xfe00087e)}
payload=b''.join(at.pr._sub(tag,fields[tag]) if tag in fields else flight.payload[i:j]
                 for tag,i,j in at.pr._subs(flight.payload) )
for raw in conduit.values():
    if raw.form_id>>24==0xfe:assert struct.pack('<I',raw.form_id) not in payload.replace(fields[b'WNAM'],b'').replace(fields[b'KWDA'],b''),raw.form_id
flight=replace(flight,form_id=wrid,payload=payload,_subs=None,_raw=None,_raw_payload=None)
assert doc.inject_records([flight])==1
for spell,stem,title,local,hp,scale,_,_ in beasts:
    name='Flux'+stem
    aid=0xfe000000+local
    rel=fr'Actors\Burrowback\Mesh\{name}_Body\{name}_Body.nif'
    addon=arma('Arc_ARMA_'+name,aid,race=wrid,flags=ARMA_IS_SKIN,model=rel)
    armor=armo('Arc_ARMO_'+name,aid+1,race=wrid,full=title,addons=[(0,aid)])
    unit=npc('Arc_NPC_'+name,aid+2,full=title,race=wrid,skin=aid+1,level=12,aggression=0,confidence=4,health=hp,action_points=60,keywords=[wk.form_id])
    idx=next(i for t,i,j in at.pr._subs(unit.payload) if t==b'AIDT')
    props=conduit['Arc_NPC_BurrowbackIronfeeder'].sub(b'PRPS')
    unit=replace(unit,payload=unit.payload[:idx]+at.pr._sub(b'PRPS',props)+unit.payload[idx:])
    assert doc.inject_records([addon,armor,unit])==3
doc.sync_hedr()
doc.save(plugin)
errors=validate_plugin(plugin)[1:]
safe=validate_ck_load_safety(plugin)
assert not errors and safe[0].startswith('[ck-load-safety OK'),(errors,safe)
print(safe[0])
loaded=PluginDocument.load(plugin).by_edid()
assert len(loaded)==len(rec)+3*len(models)+4+3*(len(wisps)+len(beasts))
for key,r in rec.items():
    assert loaded[key].form_id==r.form_id and loaded[key].payload==r.payload
staged=[]
def stage(folder,p):
    dest=data/p.relative_to(folder)
    dest.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(p,dest)
    assert dest.read_bytes()==p.read_bytes()
    staged.append(str(dest.relative_to(data)))
for name,title,aid,hp in models:
    rel=fr'Actors\FluxStoneGolem\Mesh\{name}_Body\{name}_Body.nif'
    for tag,field,target in [('NPC','WNAM',aid+1),('ARMO','MODL',aid),('NPC','RNAM',rid),('ARMA','RNAM',rid)]:
        assert int.from_bytes(loaded['Arc_'+tag+'_'+name].sub(field.encode()),'little')==target
    assert loaded['Arc_ARMA_'+name].sub(b'MOD2').rstrip(b'\0').decode()==rel
    actor=out/name
    body=actor/'Meshes'/rel
    raw=body.read_bytes()
    assert b'BSSkin::Instance' in raw and (name+'Surface.mat').lower().encode() in raw.lower()
    stage(actor,body)
    geom,=re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',raw)
    stage(actor,actor/'geometries'/(geom.decode()+'.mesh'))
    assets=list((out/'Bake').rglob('*'+name+'Surface*'))
    assert sorted(p.suffix for p in assets)==['.dds']*3+['.mat']
    for p in assets:stage(out/'Bake',p)
    rig=Path('Meshes/Actors/FluxStoneGolem/CharacterAssets/skeleton.rig')
    assert (actor/rig).read_bytes()==(base/'Data'/rig).read_bytes()
    joints=['Spine','Head','Pelvis']+[s+'_'+b for s in 'LR' for b in ['Thigh','Shin','Foot','Arm','Forearm','Hand']]
    assert all(j.encode() in raw for j in joints)
    print('Verified all 15 weighted joints and identical rig, preserved',len(rec),'records')
actor=out/'Wisps'
for name in wisp_names+beast_names:
    raw=loaded['Arc_ARMA_'+name].sub(b'MOD2').rstrip(b'\0').decode()
    body=actor/'Meshes'/raw
    stage(actor,body)
    data_bytes=body.read_bytes()
    assert b'BSSkin::Instance' in data_bytes and (name+'Surface.mat').lower().encode() in data_bytes.lower()
    if name in beast_names:
        joints={part[0] for part in json.loads((actor/(name+'.json')).read_text())}
        assert len(joints)>=19 and all(k.encode() in data_bytes for k in joints)
    else:
        assert all(k.encode() in data_bytes for k in ['Bell_Root','Bell_Dome']+
            ['Tendril_%02d_'%j+suffix for j in range(8) for suffix in ('Root','Mid','Tip')]+
            ['Vent_'+j+'_'+suffix for j in 'ABCD' for suffix in ('01','02')])
    geom,=re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',data_bytes)
    stage(actor,actor/'geometries'/(geom.decode()+'.mesh'))
    assets=list((actor/'Bake').rglob('*'+name+'Surface*'))
    assert sorted(p.suffix for p in assets)==['.dds']*3+['.mat']
    for p in assets:stage(actor/'Bake',p)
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

(out/'actors.json').write_text(json.dumps(staged,indent=2))
