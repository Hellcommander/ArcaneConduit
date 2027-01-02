"""Read-only Drones compatibility audit for an MO2 profile."""
import argparse
import json
from pathlib import Path
import struct
import dynamic_patch as dp
import sfplugin

REG=dp.compat.PREFIX+'animationoffsets/persistantsubgraphinfoandoffsetdata.txt'
DRONES='drones.esm'
TEST='dogsncatsmeshprobe.esm'

def names(path):
    with path.open('rb') as f:
        magic,_,_,count,offset=struct.unpack('<4sI4sIQ',f.read(24))
        if magic!=b'BTDX' or not offset:
            raise ValueError('No BA2 directory: '+str(path))
        f.seek(offset)
        for _ in range(count):
            n,=struct.unpack('<H',f.read(2))
            yield f.read(n).decode('utf-8','replace').replace(chr(92),'/').lower()

def records(plugins,extra):
    drone=plugins[DRONES]
    assert [m.lower() for m in sfplugin.read_tes4(drone).masters]==['starfield.esm']
    targets={r.form_id:r for r in sfplugin.iter_records(drone) if r.form_id>>24==0}
    signatures={r.signature for r in targets.values()}
    nav={s.data[:4]:s.data for r in targets.values() if r.sig=='NAVI' for s in r.subs if s.tag==b'NVMI'}
    vanilla={s.data[:4]:s.data for r in sfplugin.iter_records(dp.GAME/'Data/Starfield.esm',{b'NAVI'})
             if r.form_id in targets for s in r.subs if s.tag==b'NVMI'}
    def form(raw):
        return f'{int.from_bytes(raw,"little"):08X}'
    conflicts=[]
    navigation={}
    dependencies=[]
    for p in [*plugins.values(),*extra]:
        if p==drone:
            continue
        masters=[m.lower() for m in sfplugin.read_tes4(p).masters]
        if DRONES in masters:
            dependencies.append(p.name)
        if 'starfield.esm' not in masters:
            continue
        idx=masters.index('starfield.esm')
        for rec in sfplugin.iter_records(p,signatures):
            local=rec.form_id&0xffffff
            if rec.form_id>>24!=idx or local not in targets:
                continue
            if rec.sig=='NAVI':
                # Shared index containers alone are not evidence of a conflict.
                rows=[s.data for s in rec.subs if s.tag==b'NVMI' and s.data[:4] in nav]
                different=[x[:4] for x in rows if nav[x[:4]]!=x]
                navigation[p.name]=dict(shared=len(rows),different=list(map(form,different)),
                    changed_by_both=[form(k) for k in different if nav[k]!=vanilla.get(k)])
                continue
            conflicts.append(dict(plugin=p.name,active=p not in extra,form=f'{local:08X}',
                signature=rec.sig,same_payload=rec.payload==targets[local].payload))
    return dict(targets={f'{k:08X}':(r.sub(b'EDID') or r.signature).rstrip(b'\0').decode()
                        for k,r in targets.items()},dependencies=dependencies,
                compared_inactive=[p.name for p in extra],records=conflicts,navigation=navigation,
                drone_nav_new=[form(k) for k in nav if k not in vanilla],
                drone_nav_changed=[form(k) for k in nav if k in vanilla and nav[k]!=vanilla[k]])

def audit(req,extra=()):
    roots=[dp.GAME/'Data',*map(Path,req['dirs']),Path(req['overwrite'])]
    files={p.name.lower():p for root in roots if root.is_dir() for p in root.iterdir() if p.is_file()}
    active=[p.lower() for p in req['plugins'] if p.lower()!=TEST]
    if 'shatteredspace.esm' in files and 'shatteredspace.esm' not in active:
        active.insert(0,'shatteredspace.esm')
    plugins={p:files[p] for p in active}
    result=records(plugins,extra)
    result.update(plugins=len(plugins),excluded=[TEST],archives=0,overlaps={},unreadable=[])
    drone=dp.g.dw.Archive(files['drones - main.ba2'])
    texture=set(names(files['drones - textures.ba2']))
    shared=set(drone.files)|texture
    van=dp.g.dw.Archive(dp.VANILLA)
    registry={dp.VANILLA.name:set(van.read(REG).decode('ascii').split())}
    available=set(van.files)
    def check(label,entries,read):
        available.update(k for k in entries if k.startswith(dp.compat.PREFIX+'animationoffsets/'))
        if REG in entries:
            registry[label]=set(read(REG).decode('ascii').split())
        if label.lower().startswith('drones - '):
            return
        for k in sorted(shared.intersection(entries)):
            status='texture path' if k in texture else 'same' if read(k)==drone.read(k) else 'different'
            result['overlaps'].setdefault(label,{})[k]=status
    for plugin in plugins:
        for name,p in files.items():
            if not name.startswith(Path(plugin).stem+' - ') or not name.endswith('.ba2'):
                continue
            result['archives']+=1
            try:
                entries=set(names(p))
            except (ValueError,struct.error):
                result['unreadable'].append(p.name)
                continue
            reader=dp.g.dw.Archive(p).read if shared.intersection(entries)-texture else None
            check(p.name,entries,reader)
    for root in roots:
        entries={k for k in shared if (root/k).is_file()}
        entries.update(p.relative_to(root).as_posix().lower() for p in (root/REG).parent.glob('*.txt'))
        check(str(root),entries,lambda k:(root/k).read_bytes())
    union=set.union(*registry.values())
    supplied={Path(k).name for k in available}
    result['registry']={label:dict(count=len(s),missing_drone=sorted(registry[drone.path.name]-s))
                        for label,s in registry.items()}
    winner=list(registry)[-1]
    # Report leftover test names separately. Never treat test records as dependencies.
    test=files.get(Path(TEST).stem+' - main.ba2')
    probe={Path(k).name for k in names(test) if k.startswith(dp.compat.PREFIX+'animationoffsets/')} if test else set()
    result.update(winner=winner,missing_available=sorted((union&supplied)-registry[winner]),
                  excluded_test_names=sorted((union-supplied)&probe),
                  unbacked=sorted(union-supplied-probe))
    return result

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile',type=Path)
    parser.add_argument('--compare',type=Path,action='append',default=[],help='Additional inactive plugin')
    args=parser.parse_args()
    root=args.profile.parent.parent
    print(json.dumps(audit(dp.profile(args.profile,root/'mods',root/'overwrite'),args.compare),indent=2))
