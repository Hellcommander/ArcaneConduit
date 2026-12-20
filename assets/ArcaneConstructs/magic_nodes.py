"""Build the bound-summon update from the validated Beasts package."""
import sys,struct,json,zipfile
from pathlib import Path
import numpy as np
D=Path(__file__).resolve().parent
root=D.parents[2]
w=root/'Build/FluxConstruct'
out=w/'Magic'
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
from nif_collision import NifFile,Node,IDENTITY_NODE
from plugin_doc import PluginDocument
from sfplugin import validate_plugin,validate_ck_load_safety
import ba2_pack as ba

# Bind-space offsets in metres relative to each joint, forward +Y.
points={
'FluxStoneGolem': [('Spine',0,0,.24),('Head',0,.10,.12),('L_Hand',0,.11,0),('R_Hand',0,.11,0),('R_Hand',0,.26,0)],
'FogWisp': [('Bell_Root',0,0,0),('Bell_Dome',0,.12,.08),('Vent_D_01',-.12,0,0),('Vent_C_01',.12,0,0),('Bell_Dome',0,.44,0)],
'Burrowback': [('Spine_02',0,0,.14),('Head',0,.52,.34),('Leg_FL_03',0,.18,.12),('Leg_FR_03',0,.18,.12),('Head',0,1.81,.18)]}
names=['MagicCore','MagicHead','MagicLeft','MagicRight','MagicCast','ProjectileNode','MagicGround']
names+=['C_Head','C_Spine2','C_Spine','C_Hips']
for rig,items in points.items():
    # StreamToward's first match is C_Head. Keep its fallback spine and hip
    # lookups on anatomical parents, separate from the animated skin bones.
    hips={'Burrowback':'Spine_01','FluxStoneGolem':'Pelvis','FogWisp':'Bell_Root'}[rig]
    aim=('Head',0,.38,.025) if rig=='FluxStoneGolem' else items[-1]
    items.extend([items[-1],('Root',0,0,.025),aim,items[0],(items[0][0],0,0,0),(hips,0,0,0)])
seal=w/'Seal'
tags={'Seed':'swell=0.35;shrink=0.12;hp=75','Band':'expand=0.18;hp=50','Crown':'compress=0.24;axis=z;hp=30'}
def add_seal(n,kind):
    # Rig-relative floating sigil just above the upper back.
    origin,size={'FluxStoneGolem':((0,-.43,1.95),.19),'FogWisp':((0,-.28,1.30),.16),
                 'Burrowback':((0,.54,3.80),.47)}[kind]
    lookup,_,pose=index(n)
    host=lookup['MagicCore']
    matrix=pose(host)
    parent=Node.parse(n.blocks[host][1])
    for part,fields in tags.items():
        shape=NifFile((seal/'Meshes'/(part+'.nif')).read_bytes())
        assert [t for t,_ in shape.blocks]==['NiNode','BSGeometry','BSXFlags','BSLightingShaderProperty','NiIntegerExtraData']
        geom,shader,extra=[bytearray(shape.blocks[i][1]) for i in (1,3,4)]
        assert len(geom)==189 and struct.unpack_from('<i',geom,120)[0]==3
        label='FLP:id='+part.lower()+';group=fluxseal;absorb=water,plasma,ember;'+fields+';break=hide;collide=0'
        idx=len(n.blocks)
        struct.pack_into('<III',geom,0,n.string(label),1,idx+2)
        inv=np.linalg.inv(matrix)
        struct.pack_into('<3f9ff',geom,20,*(inv@np.array([*origin,1]))[:3],*inv[:3,:3].flat,size)
        struct.pack_into('<I',geom,120,idx+1)
        for block in [shader,extra]:
            struct.pack_into('<I',block,0,n.string(shape.strings[struct.unpack_from('<I',block)[0]]))
        n.blocks.extend([('BSGeometry',geom),('BSLightingShaderProperty',shader),('NiIntegerExtraData',extra)])
        parent.children.append(idx)
        geo='geometries'+chr(92)+geom[145:186].decode()+'.mesh'
        bank[geo]=(seal/geo).read_bytes()
    n.blocks[host]=('NiNode',parent.encode())

def index(n):
    ids={};parents={}
    for i,(t,b) in enumerate(n.blocks):
        if t!='NiNode':continue
        key=n.strings[struct.unpack_from('<i',b)[0]]
        ids[key]=i
        for c in Node.parse(b).children:
            assert c not in parents
            parents[c]=i
    def world(i):
        mid=Node.parse(n.blocks[i][1]).middle
        m=np.eye(4)
        m[:3,:3]=np.array(struct.unpack_from('<9f',mid,20)).reshape(3,3)*struct.unpack_from('<f',mid,56)[0]
        m[:3,3]=struct.unpack_from('<3f',mid,8)
        return world(parents[i])@m if i in parents else m
    return ids,parents,world

def sockets(raw,kind):
    n=NifFile(raw)
    assert n.encode()==raw
    ids,_,world=index(n)
    assert not set(names).intersection(ids)
    report={}
    for key,(joint,x,y,z) in zip(names,points[kind],strict=True):
        parent=ids[joint]
        m=world(parent)
        delta=np.linalg.solve(m[:3,:3],[x,y,z])
        mid=bytearray(IDENTITY_NODE)
        struct.pack_into('<3f',mid,8,*delta)
        keep=len(n.blocks)
        n.blocks.append(('NiStringExtraData',bytearray(struct.pack('<II',*[n.string('sgoKeep')]*2))))
        node=Node(struct.pack('<i',n.string(key)),[keep],bytes(mid),-1,[])
        host=Node.parse(n.blocks[parent][1])
        host.children.append(len(n.blocks))
        n.blocks[parent]=('NiNode',host.encode())
        n.blocks.append(('NiNode',node.encode()))
        report[key]=dict(parent=joint,position=(m[:3,3]+[x,y,z]).tolist())
    add_seal(n,kind)
    data=n.encode()
    reread=NifFile(data)
    lookup,parents,pose=index(reread)
    for key,row in report.items():
        i=lookup[key]
        assert parents[i]==lookup[row['parent']]
        assert np.allclose(pose(i)[:3,3],row['position'],atol=.00001)
    for i,(t,b) in enumerate(NifFile(raw).blocks):
        current=reread.blocks[i][1]
        if current!=b:
            assert t=='NiNode'
            host=Node.parse(current)
            host.children=[c for c in host.children if c not in {lookup[k] for k in names}]
            assert host.encode()==b
    return data,report

main='FluxSummons - Main.ba2'
esm='FluxSummons.esm'
dll='SFSE/Plugins/MadScience.dll'
pex='Scripts/arc_summonactor.pex'
with zipfile.ZipFile(w/'FluxBeasts-MO2.zip') as old:
    files={k:old.read(k) for k in old.namelist()}
(out/main).write_bytes(files[main])
(out/esm).write_bytes(files[esm])
before=PluginDocument.load(out/esm).by_edid()
bank=dict(ba.read(out/main))
original=bank.copy()
report={}
for race,source,target in [('FluxStoneGolem','FluxStoneGolem','FluxStoneGolem'),('FluxWisp','FogWisp','FluxAir'),('FluxBeast','Burrowback','FluxGround')]:
    rec=before['Arc_Race_'+race]
    path=rec.sub(b'ANAM')
    new=path.replace(source.encode(),target.encode())
    assert len(path)==len(new) and files[esm].count(path)==1
    files[esm]=files[esm].replace(path,new)
    rel='Meshes/'+path[:-1].decode().replace(chr(92),'/')
    if source==target:
        key,=[k for k in bank if k.lower().replace(chr(92),'/')==rel.lower()]
        raw=bank[key]
    else:
        raw=(root/'Data'/rel).read_bytes()
        key=rel.replace(source,target).replace('/',chr(92))
    bank[key],report[race]=sockets(raw,source)
(out/esm).write_bytes(files[esm])
after=PluginDocument.load(out/esm).by_edid()
assert set(before)==set(after)
for k,v in after.items():
    old=before[k]
    assert v.form_id==old.form_id
    assert v.payload==(old.payload.replace(old.sub(b'ANAM'),v.sub(b'ANAM')) if v.signature==b'RACE' else old.payload)
assert not validate_plugin(out/esm)[1:]
assert validate_ck_load_safety(out/esm)[0].startswith('[ck-load-safety OK')
ba.write(list(bank.items()),out/main)
loaded={k.lower().replace(chr(92),'/'):v for k,v in ba.read(out/main)}
assert loaded=={k.lower().replace(chr(92),'/'):v for k,v in bank.items()}
assert all(v==bank[k] for k,v in original.items() if not k.lower().endswith('skeleton.nif'))
races={r.form_id:r for r in after.values() if r.signature==b'RACE'}
actors={}
for key,u in after.items():
    if u.signature!=b'NPC_':continue
    race=races[int.from_bytes(u.sub(b'RNAM'),'little')]
    path='meshes/'+race.sub(b'ANAM')[:-1].decode().lower().replace(chr(92),'/')
    assert all(k in NifFile(loaded[path]).strings for k in names)
    actors[key]=path
assert len(actors)==31
labels=[]
for path in sorted(set(actors.values())):
    n=NifFile(loaded[path])
    ids,parents,world=index(n)
    for i,(t,b) in enumerate(n.blocks):
        if t!='BSGeometry' or parents.get(i)!=ids['MagicCore']:continue
        labels.append(n.strings[struct.unpack_from('<I',b)[0]])
        assert 'geometries/'+b[145:186].decode().lower().replace(chr(92),'/')+'.mesh' in loaded
        shader=n.blocks[struct.unpack_from('<I',b,120)[0]][1]
        assert n.strings[struct.unpack_from('<I',shader)[0]].lower().replace(chr(92),'/') in loaded
assert len(labels)==9 and len(set(labels))==3
(seal/'tags.txt').write_text(chr(10).join(labels)+chr(10))
import subprocess
subprocess.run([str(D/'madscience_test.cmd')],cwd=root,check=True)
files[main]=(out/main).read_bytes()
files[dll]=(out/dll).read_bytes()
files[pex]=(w/'MagicScripts/arc_summonactor.pex').read_bytes()
assert all(k in files[pex] for k in [b'Starfield.esm',b'Is3DLoaded',b'Play',b'Stop'])
assert all(k.encode() in files[dll] for k in names[:5]+names[7:]+['FLP:','absorb','swell','shrink','compress','expand','break','collide'])
with zipfile.ZipFile(w/'FluxBound-MO2.zip') as previous:
    assert set(previous.namelist())==set(files)
    assert all(previous.read(k)==v for k,v in files.items() if k!=main)
    prior=seal/'prior.ba2'
    prior.write_bytes(previous.read(main))
    oldbank={k.lower().replace(chr(92),'/'):v for k,v in ba.read(prior)}
    assert {k for k,v in oldbank.items() if loaded[k]!=v}==set(actors.values())
    assert len(loaded)==len(oldbank)+3
assert all(k.encode() in files[dll] for k in actors)
(out/'MagicNodes.json').write_text(json.dumps(dict(actors=actors,sockets=report),indent=2))
with zipfile.ZipFile(w/'FluxGrouped-MO2.zip','w',zipfile.ZIP_DEFLATED) as z:
    for k,v in files.items():z.writestr(k,v)
with zipfile.ZipFile(w/'FluxGrouped-MO2.zip') as z:
    assert z.testzip() is None and all(z.read(k)==v for k,v in files.items())
print(len(actors),'actors,',len(names),'nodes per skeleton,',len(loaded),'main archive entries')

# Ship the changed sources alongside the body build inputs.
native=root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src'
psc=root/'ArcaneConduit/Papyrus/Source/arc_summonactor.psc'
assert psc.read_bytes()==(w/'MagicSource'/psc.name).read_bytes()
updates={p.relative_to(root).as_posix():p for p in [
    native/'ImportedSpellRuntime.cpp',psc,D/'magic_nodes.py',D/'link_magic.py',native/'SummonSeal.h',D/'compile_magic.ps1',D/'README.md']}
for p in [D/'spell_seal.py',D/'madscience_test.cpp',D/'madscience_test.cmd',seal/'SpellSeal.blend',seal/'tags.txt']:
    updates[p.relative_to(root).as_posix()]=p
updates['MagicNodes.json']=out/'MagicNodes.json'
source=w/'FluxGrouped-Source.zip'
with zipfile.ZipFile(w/'FluxBeasts-Source.zip') as old, zipfile.ZipFile(source,'w',zipfile.ZIP_DEFLATED) as dest:
    for k in old.namelist():
        if k not in updates:dest.writestr(k,old.read(k))
    for k,path in updates.items():dest.write(path,k)
with zipfile.ZipFile(source) as z:
    assert z.testzip() is None and len(z.namelist())==len(set(z.namelist()))
    assert all(z.read(k)==p.read_bytes() for k,p in updates.items())
    routes=[a for a in json.loads(z.read('SummonCoverage.json')) if not a.get('command')]
    assert len(routes)==40 and {'Arc_NPC_'+a['companion'] for a in routes}==set(actors)
    print('Checked all 40 routes and matching editable sources')
