"""Extract actual attack graph events from local creature records. No assets copied."""
import json, mmap, struct, zlib, sys, os
from pathlib import Path

def harvest(path):
    with path.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        at=0
        while at+24<=len(data):
            tag,size,flags=struct.unpack_from('<4sII',data,at)
            if tag==b'GRUP':
                if size<24: raise ValueError(path)
                at+=24 if data[at+8:at+12] in (b'RACE',b'NPC_') else size
                continue
            at+=24+size
            if tag not in (b'RACE',b'NPC_') or flags & 32: continue
            body=data[at-size:at]
            if flags & 0x40000: body=zlib.decompress(body[4:])
            i=0
            edid=''
            attacks=[]
            while i+6<=len(body):
                kind,n=struct.unpack_from('<4sH',body,i)
                i+=6
                if kind==b'XXXX':
                    n=struct.unpack_from('<I',body,i)[0]
                    kind=body[i+4:i+8]
                    i+=10
                if kind in (b'EDID',b'ATKE'):
                    name=body[i:i+n].split(b'\0')[0].decode('ascii','ignore')
                    if kind==b'EDID': edid=name
                    elif name and name not in attacks: attacks.append(name)
                i+=n
            if edid and (attacks or tag==b'RACE'): yield edid,attacks

if __name__=='__main__':
    ac=Path(__file__).resolve().parents[1]
    data=ac.parent/'Data'
    sources=[data/n for n in ('Starfield.esm','ArcaneConduit.esm','ArcaneConduit_RoboKitten.esm')]
    if len(sys.argv)>1:
        profile=Path(sys.argv[1])
        mods=profile.parents[1]/'mods'
        files={f.name.lower():f for f in data.glob('*.esm')}
        enabled=profile.joinpath('modlist.txt').read_text(encoding='utf-8-sig').splitlines()
        for folder in [mods/item[1:] for item in reversed(enabled) if item.startswith('+')]+[mods.parent/'overwrite']:
            for f in folder.glob('*.esm'): files[f.name.lower()]=f
        # MO2 omits implicit masters. Resolve actual dependencies before their dependents.
        missing=[]
        sources=[]
        visited=set()
        def add(name):
            if name in visited: return
            visited.add(name)
            if name not in files:
                missing.append(name)
                return
            path=files[name]
            with path.open('rb') as f:
                head=f.read(24)
                body=f.read(int.from_bytes(head[4:8],'little'))
                offset=0
                while offset+6<=len(body):
                    tag,n=struct.unpack_from('<4sH',body,offset)
                    offset+=6
                    if tag==b'MAST':
                        add(body[offset:offset+n].rstrip(b'\0').decode('utf8','replace').lower())
                    offset+=n
            sources.append(path)
        add('starfield.esm')
        for line in profile.joinpath('plugins.txt').read_text(encoding='utf-8-sig').splitlines():
            if not line.startswith('*'): continue
            name=line[1:].lower()
            add(name)
        print(len(sources),'sources, unresolved:',missing[:10],len(missing))
    sources.extend(map(Path,sys.argv[2:]))
    rows={}
    for path in dict.fromkeys(sources):
        for key,events in harvest(path):
            if key in ('HumanRace','HumanCrowdRace','ChildRace','CCT_DummyRace') or key.endswith('_DEBUG'): continue
            attacks=[e for e in events if e.startswith('MeleeAttack') and not any(k in e for k in ('Miss','Finisher','Bash'))]
            if attacks: rows[key]=attacks
    out=Path(os.environ.get('CREATURE_TEST_DB',ac/'spells/CreatureAbilities.json'))
    out.write_text(json.dumps(dict(version=1,attacks=dict(sorted(rows.items())),species={
        "KW_ThornquillRatSpecies":"Quill volley","KW_FogWispSpecies":"Arc_Spell_SporeCloudBurst",
        "KW_MycohydraSpecies":"Arc_Spell_ChemicalFlicker"}),indent=2)+'\n',encoding='utf8')
    if os.environ.get('CREATURE_TEST_LIST'):
        Path(os.environ['CREATURE_TEST_LIST']).write_text(''.join(str(f.absolute())+'\n' for f in dict.fromkeys(sources)),encoding='utf8')
    print(len(rows),'attack sets',sum(map(len,rows.values())),'events')
