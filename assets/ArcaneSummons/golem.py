"""Assemble the golem using a private animation set and the game land graph."""
import json,re,struct,shutil
from pathlib import Path
from dataclasses import replace
import anim_textdata as at, anim_offsets_gen as offsets, creature_scaffold as scaffold
from sfform import arma,armo,ARMA_IS_SKIN,race,npc,kywd
from plugin_doc import PluginDocument

actor='FluxStoneGolem'
race_id='Arc_Race_FluxStoneGolem'
folder='Actors\\'+actor
path=folder+r'\Animations'
template=r'Actors\QuadrupedC\Animations'
rootgraph=r'AnimTextData\Tables\Graphs\FluxStoneGolem_Root.agx'
graph=r'AnimTextData\Tables\Graphs\Creature_NonStrafing.agx'

def records():
    # Take only graph-compatible vanilla attachment and movement fields.
    # Never copy a Conduit-local FormID into the independent small master.
    reference=PluginDocument.load(Path(__file__).resolve().parents[3]/'Data/ArcaneConduit.esm').by_edid()
    base=reference['Arc_Race_ThornquillRat']
    sub=at.pr._sub
    def get(tag):
        raw=base.sub(tag)
        assert raw is not None,tag
        return sub(tag,raw)
    def props(entries):
        return sub(b'PRPS',b''.join(struct.pack('<IfI',k,v,0) for k,v in entries.items()))
    keyword=kywd('Arc_KW_FluxStoneConstruct',0xfe000805,full='Stone Construct')
    rid,aid,sid,nid=range(0xfe000801,0xfe000805)
    skin=arma('Arc_ARMA_FluxStoneGolem',aid,race=rid,flags=ARMA_IS_SKIN,
              model=folder+r'\Mesh\FluxStoneGolem_Body\FluxStoneGolem_Body.nif')
    armor=armo('Arc_ARMO_FluxStoneGolem',sid,race=rid,full='Golem Stone',addons=[(0,aid)])
    species=race(race_id,rid,full='Stone Golem',skin=sid,movement='QuadrupedCRace',
        skeleton=folder+r'\CharacterAssets\skeleton.nif',anim_graph=rootgraph,animations=path,
        keywords=[keyword.form_id],body_part_data=0x002CCAA9,
        attacks=[dict(event=e,weapon=0x0029EAEB) for e in ('MeleeAttack_Claw01','MeleeAttackPower_Claw01')])
    traits={k:0 for k in range(706,713)}
    traits.update({724:20,736:1,732:100})
    body=b''
    for tag,i,j in at.pr._subs(species.payload):
        body+=species.payload[i:j]
        if tag==b'DESC':body+=get(b'SPLO')
        if tag==b'KWDA':body+=props(traits)
    body+=b''.join(get(k) for k in (b'ENAM',b'NAM3',b'NAM4',b'WED0',b'WED1'))
    body+=sub(b'NAME',b'\0')*64+sub(b'RBPC',bytes(256))+get(b'VNAM')
    body+=sub(b'QNAM',struct.pack('<I',0x0029EAEB))+sub(b'ZNAM',b'R_Hand\0')+get(b'UNWP')
    body+=sub(b'MNAM',b'')+sub(b'FNAM',b'')+sub(b'PTOP',struct.pack('<f',3.0))
    body+=sub(b'NTOP',struct.pack('<f',12.0))+sub(b'MNAM',b'')+sub(b'FNAM',b'')
    body,_=at.add_subgraph(body,[(graph,path,1)])
    species=replace(species,payload=body)
    golem=npc('Arc_NPC_FluxStoneGolem',nid,full='Stone Golem',race=rid,level=20,
              aggression=0,confidence=4,health=490,action_points=65,keywords=[keyword.form_id])
    at_ai=next(i for t,i,j in at.pr._subs(golem.payload) if t==b'AIDT')
    golem=replace(golem,payload=golem.payload[:at_ai]+props({**dict.fromkeys(range(706,713),0),
                  724:0,725:0,730:100})+golem.payload[at_ai:])
    result=[keyword,species,skin,armor,golem]
    for material,aid,hp in [('Clay',0xfe000806,390),('Iron',0xfe000809,590),('Treant',0xfe00080c,450)]:
        model='FluxTreant' if material=='Treant' else 'Flux'+material+'Golem'
        title='Treant' if material=='Treant' else material+' Golem'
        result.append(arma('Arc_ARMA_'+model,aid,race=rid,flags=ARMA_IS_SKIN,
                           model=folder+fr'\Mesh\{model}_Body\{model}_Body.nif'))
        result.append(armo('Arc_ARMO_'+model,aid+1,race=rid,full=title,addons=[(0,aid)]))
        unit=npc('Arc_NPC_'+model,aid+2,full=title,race=rid,skin=aid+1,level=20,
                 aggression=0,confidence=4,health=hp,action_points=65,keywords=[keyword.form_id])
        idx=next(i for t,i,j in at.pr._subs(unit.payload) if t==b'AIDT')
        result.append(replace(unit,payload=unit.payload[:idx]+sub(b'PRPS',golem.sub(b'PRPS'))+unit.payload[idx:]))
    return result

def action(stem):
    s=stem.lower()
    if 'death' in s or 'knockdown' in s:return 'Death'
    if 'getup' in s:return 'Rise'
    if 'melee' in s:return 'Cast' if 'power' in s else 'Attack'
    if 'firesingle' in s or 'intimidate' in s:return 'Cast'
    if 'turninplace' in s or 'departure' in s:
        return ('Left' if 'left' in s else 'Right')+('180' if '180' in s else '30' if '30' in s else '')
    if any(x in s for x in ('crit','stagger','flinch','evade','dodge')):return 'Hit'
    if 'backward' in s:return 'Back'
    if 'run' in s or 'sprint' in s or 'jog' in s:return 'Run'
    if 'walk' in s:return 'Walk'
    return 'Idle'

def event_data(src,key,n,old):
    text=src.read_text(encoding='utf8')
    # Preserve graph tags, flags and payloads but adapt timings to this rig.
    def time(m):
        tag,value=m.groups()
        f=int(value)
        if f>=0:f=min(n,round(n*f/max(old,1)))
        return f'<{tag}>{f}</{tag}>'
    text=re.sub(r'<(frame|start|end)>(-?\d+)</\1>',time,text)
    if key in ('Walk','Run','Back'):
        steps=[(0,'SyncRightFoot'),(round(.25*n),'FootLeft'),(round(.75*n),'FootRight')]
        ev=''.join(f'<event><frame>{i}</frame><name>{s}</name><payload></payload></event>' for i,s in steps)
        text=re.sub(r'<events>.*?</events>','<events>'+ev+'</events>',text,flags=re.S)
        text=re.sub(r'<audios>.*?</audios>','',text,flags=re.S)
    if key in ('Attack','Cast'):
        for event,t in [('HitFrame',.5),('PreHitFrame',.33),('WeaponSwing',.33)]:
            text=re.sub(r'<frame>\d+</frame>(?=<name>'+event+'</name>)',f'<frame>{round(n*t)}</frame>',text)
    return text.replace('\n','\r\n').encode('utf8')

def assemble(data):
    base=data.parent/'Actor'
    root=Path(__file__).resolve().parents[3]
    source=root/'Data/Meshes/Actors/Burrowback'
    dest=data/'Meshes'/folder
    files=[]
    def put(p,b):
        p.parent.mkdir(parents=True,exist_ok=True)
        p.write_bytes(b)
        files.append(str(p))
    def copy(p):put(data/p.relative_to(base),p.read_bytes())
    rig=base/'Meshes'/folder/'CharacterAssets/skeleton.rig'
    copy(rig)
    skel,info=scaffold.build((base/'skeleton_bones.nif').read_bytes(),head='Head',van=scaffold.vanilla_skeleton())
    put(dest/'CharacterAssets/skeleton.nif',skel)
    bake=data.parent/'Bake'
    for model in [actor,'FluxClayGolem','FluxIronGolem','FluxTreant']:
        source_dir=base if model==actor else data.parent/model
        rel=Path('Meshes')/folder/'Mesh'/(model+'_Body')/(model+'_Body.nif')
        raw=(source_dir/rel).read_bytes()
        put(data/rel,raw)
        geom=re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',raw)
        assert len(geom)==1
        rel=Path('geometries')/(geom[0].decode()+'.mesh')
        put(data/rel,(source_dir/rel).read_bytes())
        for p in bake.rglob('*'+model+'Surface*'):
            if p.suffix in ('.mat','.dds'):put(data/p.relative_to(bake),p.read_bytes())
        assert any(p.endswith(model+'Surface.mat') for p in files),model
    van=at.Vanilla()
    old,=van.keys_for(template)
    key=at.data_key(path,graph)
    def table(k):return van.read(f'{at.ATD}{k}/{old}.txt')
    def write_table(k,b):put(data/'Meshes/AnimTextData'/at.KEYED_OUT[k]/f'{key}.txt',b)
    root=van.read(at.ROOT_GRAPH)
    assert root.count(template.encode())==2
    put(data/'Meshes'/rootgraph,root.replace(template.encode(),path.encode()).replace(b'Creature_Root',b'FluxStoneGolem_Root'))
    bank=base/'Bank'
    frames={p.stem:offsets.root_track(rig,p)[0] for p in bank.glob('*.af')}
    mapping={}
    rows=table('animationfiledata').decode('latin1').splitlines()
    assert int(rows[3])==len(rows)-4
    for line in rows[4:]:
        rel=Path(line).relative_to(template)
        src=source/'Animations'/rel
        # Absolute poses in an additive layer would distort the whole body.
        if 'Additive' in src.with_suffix('.afx').read_text():continue
        move=action(src.stem)
        old_n=offsets.root_track(source/'CharacterAssets/skeleton.rig',src)[0]
        dst=dest/'Animations'/rel
        put(dst,(bank/(move+'.af')).read_bytes())
        put(dst.with_suffix('.afx'),event_data(src.with_suffix('.afx'),move,frames[move],old_n))
        mapping[str(rel)]=move
    for k in ['animationfiledata','dynamicidledata']:
        blob=at.rewrite_text(table(k),template,path,old,key)
        if k=='animationfiledata':
            valid=[path+'\\'+rel for rel in mapping]
            blob=('\n'.join([*rows[:2],str(key),str(len(valid)),*valid])+'\n').encode('latin1')
        write_table(k,blob)
    blob,stats=offsets.build_from_template(table('animationoffsets'),graph,[(template,path)],offsets.LooseResolver(data/'Meshes'))
    assert not stats['dropped'],stats
    write_table('animationoffsets',blob)
    put(data/'Meshes/AnimTextData/GeneratedSubgraphData'/(race_id+'.txt'),at.SUBGRAPH_HEADER)
    (base/'mapping.json').write_text(json.dumps(mapping,indent=2))
    print('Golem',len(mapping),'clip slots',stats,info)
    return files
