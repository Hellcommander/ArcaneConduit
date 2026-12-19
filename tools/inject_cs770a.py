"""Append CS-770A to the maintained Arcane Conduit master, preserving all other records.
Run without arguments to stage. --install mirrors the validated result to Build/Data
and Data, retaining replaced files and hashes in Backups/CS770A.
"""
from pathlib import Path
import sys,struct,shutil,json,hashlib,os,time,subprocess
root=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(root/'PluginForge'),str(root),str(root/'SFMAG/tools')]
from pforge.container import Plugin
from pforge.validate import validate
import shield_mods
folder=root/'SFCoreFixes/plugins/CombatShields'
src=folder/'stage/Data'
live=root/'Data'
build=root/'Build/Data'
esm=Path('ArcaneConduit.esm')
standalone=Path('MadScience_CombatShields.esm')
dll=Path('SFSE/Plugins/MadScience.dll')
out=folder/'integrated'/esm
ids={'MS_CombatShield':0x74D,'MS_CS770A':0x74E,'MS_CO_CS770A':0x74F}
def check(ok,why):
    if not ok: raise RuntimeError(str(why))
def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else None
def u(n): return struct.pack('<I',n)

def merge():
    base=Plugin.load(live/esm)
    donor=Plugin.load(src/standalone)
    check(base.kind==donor.kind=='small' and base.masters==donor.masters==['Starfield.esm'],'Master mismatch')
    check(base.to_bytes()==(live/esm).read_bytes(),'Non-lossless input')
    kw,w,recipe=[donor.by_edid(k) for k in ids]
    check(len(list(donor.records()))==3 and w.get(b'KWDA').endswith(u(kw.formid)) and recipe.get(b'CNAM')==u(w.formid),'Donor changed')
    w.set(b'KWDA',w.get(b'KWDA')[:-4]+u(base.own(ids[kw.edid])))
    recipe.set(b'CNAM',u(base.own(ids[w.edid])))
    # Workbench recipes use the resource form. The Kitten dock's Papyrus script
    # takes the inventory item directly, which has a different FormID.
    ore=0x252074  # Starfield.esm ResInorgUniqueCaelumite
    conduit=base.by_edid('co_Arc_Weap_Conduit')
    check(conduit and (ore,2,0) in struct.iter_unpack('<III',conduit.get(b'FVPA')),'Conduit Caelumite cost changed')
    original_cost=recipe.get(b'FVPA')
    charge=struct.pack('<III',ore,2,0)
    recipe.set(b'FVPA',b''.join(struct.pack('<III',i,n,z) for i,n,z in struct.iter_unpack('<III',original_cost) if i!=ore)+charge)
    added=shield_mods.attach(base,w)
    managed={r.edid for r in added}
    before=[r.to_bytes() for r in Plugin.load(live/esm).records() if r.edid not in ids and r.edid not in managed]
    for rec in (kw,w,recipe):
        for s in rec.subs:
            check(all(u(old) not in s.data for old in (0xfe000001,0xfe000002,0xfe000003)),s.tag)
        rec.touch()
        rec.formid=base.own(ids[rec.edid])
        existing=base.by_edid(rec.edid)
        if existing:
            if rec is recipe:
                check(existing.formid==rec.formid and existing.get(b'CNAM')==rec.get(b'CNAM'),'Unexpected shield recipe')
                costs=existing.get(b'FVPA')
                if not any(i==ore for i,n,z in struct.iter_unpack('<III',costs)):
                    existing.set(b'FVPA',costs+charge)
                check([(n,z) for i,n,z in struct.iter_unpack('<III',existing.get(b'FVPA')) if i==ore]==[(2,0)],'Invalid Caelumite quantity')
                continue
            if rec is w and hashlib.sha256(existing.to_bytes()).hexdigest() in {'50eb75846b0e7e34e7369e5f41bfc2248fcdb31a08a577ea6fc03e765a5721af','4cf4c2118b0cf93c07a8677eeb708da7f42382473227f2f31b3272be54c7fbe7'}:
                group=base.top(b'WEAP').children
                group[group.index(existing)]=w
                continue
            check(existing.to_bytes()==rec.to_bytes(),'Existing shield changed, review before updating')
            continue
        check(base.by_formid(rec.formid) is None,hex(rec.formid))
        base.top(rec.sig).children.append(rec)
        base.structure_changed=True
    out.parent.mkdir(exist_ok=True)
    base.save(out)
    result=Plugin.load(out)
    check([r.to_bytes() for r in result.records() if r.edid not in ids and r.edid not in managed]==before,'Existing records changed')
    for name,local in ids.items():
        rec=result.by_edid(name)
        check(rec.formid==result.own(local) and result.by_formid(rec.formid) is rec,name)
    check(u(kw.formid) in result.by_edid(w.edid).get(b'KWDA') and result.by_edid(recipe.edid).get(b'CNAM')==u(w.formid),'Bad links')
    check([(n,z) for i,n,z in struct.iter_unpack('<III',result.by_edid(recipe.edid).get(b'FVPA')) if i==ore]==[(2,0)],'Missing shield ore')
    shield_mods.verify(result)
    errors,warnings=validate(out)
    check(not errors and not warnings,(errors,warnings))
    print(len(before),'unchanged records, 41 shield records validated',sha(out))

def install():
    subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',
                    'if (Get-Process -Name Starfield -ErrorAction SilentlyContinue) {exit 1}; exit 0'],check=True)
    files={p.relative_to(src):p for p in src.rglob('*') if p.is_file() and p.suffix.lower()!='.esm'}
    # Only deploy the shared project build, never the private prototype DLL.
    shared=root/'SFCoreFixes/build/windows/x64/releasedbg/MadScience.dll'
    binary=shared.read_bytes()
    check(len(files)==33 and all(x in binary for x in
        [b'CS770A_Reserve',b'MS_CombatShield',b'MS_CS770A_Actions',b'Redirect |',b'SFSEPlugin_Load']),'Incomplete build')
    check(sha(shared)==sha(build/dll),'Build output mismatch')
    files[dll]=shared
    files[esm]=out
    backup=root/'Backups/CS770A'/time.strftime('%Y%m%d-%H%M%S')
    backup.mkdir(parents=True,exist_ok=False)
    plan=[]
    for dest in (build,live):
        check(not (dest/standalone).exists(),'Separate plugin present')
        for rel,source in files.items():
            target=dest/rel
            old,new=sha(target),sha(source)
            if old==new: continue
            if rel==dll: check(target.stat().st_mtime<=source.stat().st_mtime,'Newer DLL present')
            if rel==esm: check(old==baseline,'Master changed since staging')
            if old:
                copy=backup/target.relative_to(root)
                copy.parent.mkdir(parents=True,exist_ok=True)
                shutil.copy2(target,copy)
                check(sha(copy)==old,'Backup mismatch')
            plan.append((str(target.relative_to(root)),str(source.relative_to(root)),old,new))
    (backup/'manifest.json').write_text(json.dumps(plan,indent=2))
    done=[]
    try:
        for dst,source,old,new in plan:
            target=root/dst
            target.parent.mkdir(parents=True,exist_ok=True)
            temp=target.with_name(target.name+'.cs770a.tmp')
            check(not temp.exists(),temp)
            shutil.copy2(root/source,temp)
            check(sha(target)==old and sha(temp)==new,target)
            os.replace(temp,target)
            done.append((dst,old,new))
        for dest in (build,live):
            check(all(sha(dest/rel)==sha(source) for rel,source in files.items()),dest)
            print(dest,len(files),'files verified')
    except BaseException:
        for dst,old,new in reversed(done):
            if sha(root/dst)!=new: continue
            if old: shutil.copy2(backup/dst,root/dst)
            else: (root/dst).unlink()
        raise
    print('Backup',backup)
if __name__=='__main__':
    baseline=sha(live/esm)
    merge()
    if sys.argv[1:]==['--install']: install()
