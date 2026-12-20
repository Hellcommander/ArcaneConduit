"""Assemble a staged Thornblight build. Never writes to live Data."""
from creature_sf import BUILD, ROOT, HERE, PROFILES, export, assemble
from pathlib import Path
import argparse, json, re, struct, sys, shutil, hashlib
sys.path.insert(0,str(HERE.parent))
import summon_creature_stage as stage
from plugin_doc import PluginDocument

WORK = BUILD/'GraphBuild'
OUT = WORK/'Release/Data'
PLUGIN = 'ArcaneConduit.esm'
TEMPLATE = dict(actor='Burrowback',race='Arc_Race_Burrowback',arma='Arc_ARMA_BurrowbackBody',
                armo='Arc_ARMO_Skin_Burrowback',npc='Arc_NPC_BurrowbackIronfeeder')
IDS = {'ACThornbear':0xFE000FD0,'ACSpikecoat':0xFE000FD4}


def slot(stem):
    s = stem.lower()
    if 'jump' in s:
        return ('leap_land' if 'land' in s else 'leap_air'), 'Walk'
    if 'knockdown' in s: return 'knockback','Hit'
    if 'meleeattackpower_head' in s: return 'charge','Attack'
    if 'meleeattackpower' in s or 'firesingle' in s: return 'attack2','Cast'
    if 'taunt' in s: return 'cast','Cast'
    action = stage.action(stem)
    return {'Idle':'neutral','Attack':'attack1','Hit':'gethit','Left':'left90',
            'Right':'right90'}.get(action,action.lower()),action


def graph(actor):
    at = stage.at
    folder = WORK/actor
    report = json.loads((folder/'verified.json').read_text())
    meshes = folder/'Data/Meshes'
    dst = meshes/'Actors'/actor/'Animations'
    path = str(dst.relative_to(meshes))
    template = stage.TEMPLATE
    vanilla = at.Vanilla()
    old, = vanilla.keys_for(template)
    key = at.data_key(path,stage.GRAPH)
    def table(k):
        return vanilla.read(f'{at.ATD}{k}/{old}.txt')
    def put(rel,raw):
        target = meshes/'AnimTextData'/rel
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes(raw)
    def write(k,raw):
        put(Path(at.KEYED_OUT[k])/f'{key}.txt',raw)
    root = vanilla.read(at.ROOT_GRAPH)
    assert root.count(template.encode())==2
    put(f'Tables/Graphs/{actor}_Root.agx',root.replace(template.encode(),path.encode()).replace(
        b'Creature_Root',(actor+'_Root').encode()))
    put(f'GeneratedSubgraphData/Arc_Race_{actor}.txt',at.SUBGRAPH_HEADER)
    donor = ROOT/'Data/Meshes/Actors/Burrowback'
    rows = table('animationfiledata').decode('latin1').splitlines()
    assert int(rows[3])==len(rows)-4
    mapping,missing,skipped = {},{},[]
    for line in rows[4:]:
        rel = Path(line).relative_to(template)
        src = donor/'Animations'/rel
        if 'Additive' in src.with_suffix('.afx').read_text():
            skipped.append(str(rel))
            continue
        clip,event = slot(src.stem)
        if clip not in report['clips']:
            fallback = {'charge':'attack2','leap_air':'run','leap_land':'gethit',
                        'knockback':'gethit','cast':'attack2'}[clip]
            missing[clip] = fallback
            clip = fallback
        old_frames = stage.offsets.root_track(donor/'CharacterAssets/skeleton.rig',src)[0]
        frames = report['clips'][clip][0]
        afx = stage.event_data(src.with_suffix('.afx'),event,frames,old_frames)
        target = dst/rel
        target.parent.mkdir(parents=True,exist_ok=True)
        payload = (folder/'Bank'/(clip+'.af')).read_bytes()
        if target.exists() and target.name.lower() in {k.lower()+'.af' for k in report['clips']}:
            assert target.read_bytes()==payload, target
        target.write_bytes(payload)
        target.with_suffix('.afx').write_bytes(afx)
        mapping[str(rel)] = clip
    valid = [str(Path(path)/r) for r in mapping]
    assert len(valid)==len(set(x.lower() for x in valid))
    write('animationfiledata',('\n'.join([*rows[:2],str(key),str(len(valid)),*valid])+'\n').encode('latin1'))
    write('dynamicidledata',at.rewrite_text(table('dynamicidledata'),template,path,old,key))
    raw,stats = stage.offsets.build_from_template(table('animationoffsets'),stage.GRAPH,
                       [(template,path)],stage.offsets.LooseResolver(meshes))
    assert not stats['dropped'],stats
    write('animationoffsets',raw)
    result = dict(key=key,slots=len(mapping),fallbacks=missing,derived=json.loads(
        (folder/'export.json').read_text())['derived'],offsets=stats,excludedAdditive=skipped,mapping=mapping)
    (folder/'bindings.json').write_text(json.dumps(result,indent=2))
    print(actor,len(mapping),missing,stats['computed'],flush=True)
    return result



def records():
    src = ROOT/'Data'/PLUGIN
    doc = PluginDocument.load(src)
    original = {r.form_id:r.encode() for r in doc.iter_records()}
    spec = dict(template=TEMPLATE,creatures={})
    for actor,base in IDS.items():
        ids = {tag:f'{base+i:08X}' for i,tag in enumerate(('race','arma','armo','npc'))}
        if any(int(x,16) in original for x in ids.values()):
            raise ValueError('FormID collision, reserve another range before building')
        spec['creatures'][actor] = dict(mode='new',title=actor[2:],ids=ids)
    new,_ = stage.build_records(doc,spec)
    for rec in new:
        # Remove donor-specific species, loot, combat style and furniture subgraph.
        remove = {b'KWDA',b'KSIZ'}
        if rec.signature==b'NPC_':
            remove.update([b'INAM',b'ZNAM'])
            for tag in (b'NAM4',b'NAM6'):
                rec.set_sub(tag,struct.pack('<f',1.))
        if rec.signature==b'RACE':
            rec.set_sub(b'DESC',stage._zs('Thornblight creature'))
            for i,sub in enumerate(rec.subs):
                if sub.tag==b'SGNM' and b'furniture' in sub.data.lower():
                    assert [s.tag for s in rec.subs[i:i+3]]==[b'SGNM',b'SAPT',b'SRAF']
                    del rec.subs[i:i+3]
                    break
        rec.subs[:] = [s for s in rec.subs if s.tag not in remove]
        rec.sync()
    assert doc.inject_records(new)==8
    doc.sync_hedr()
    target = OUT/PLUGIN
    doc.save(target)  # PluginDocument runs the PluginForge gate for staged builds.
    checked = PluginDocument.load(target)
    saved = {r.form_id:r for r in checked.iter_records()}
    assert len(saved)==len(original)+8
    assert all(saved[f].encode()==blob for f,blob in original.items())
    for actor,base in IDS.items():
        for i in range(4):
            r = saved[base+i]
            assert r.editor_id.endswith(actor)
            fields = {s.tag:s.data for s in r.subs}
            for tag,delta in [{b'WNAM':2},{b'RNAM':0},{b'RNAM':0,b'MODL':1},{b'RNAM':0}][i].items():
                assert struct.unpack('<I',fields[tag])[0]==base+delta
            for tag in [[b'ANAM',b'NAM5',b'NAM6',b'DNAM',b'SAPT'],[b'MOD2'],[],[]][i]:
                path = OUT/'Meshes'/fields[tag].rstrip(b'\0').decode()
                if not path.exists(): raise FileNotFoundError(path)
    return dict(baseSHA256=hashlib.sha256(src.read_bytes()).hexdigest(),actors=spec['creatures'],
                originalRecords=len(original),added=len(new))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rebuild',action='store_true',help='Re-export the rig, LODs and derived motion from GLBs')
    args = parser.parse_args()
    seen = {}
    for source,(actor,*_) in PROFILES.items():
        work = WORK/actor
        if args.rebuild:
            export(source,work)
            assemble(source,work)
        graph(actor)
        for path in (work/'Data').rglob('*'):
            if not path.is_file(): continue
            relative = path.relative_to(work/'Data')
            if relative in seen and seen[relative]!=path.read_bytes():
                raise ValueError(f'Asset collision {relative}')
            seen[relative] = path.read_bytes()
            dest = OUT/relative
            dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(path,dest)
    rep = records()
    rep['files'] = len(seen)
    (WORK/'release.json').write_text(json.dumps(rep,indent=2))
    print(rep)


if __name__=='__main__':
    main()
