"""Build an isolated texture and motion revision over a pinned local overlay."""
from pathlib import Path
import sys, shutil, zipfile, hashlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import rig
base=rig.GAME/'Build/AdaptiveSegments'
work=base/'Finish'
work.mkdir(exist_ok=True)
for view in ('player','1stperson'):
    shutil.copy2(rig.WORK/(view+'.rig'),work)
rig.WORK=work
rig.DATA=work/'Data'
import motion
from whip import techniques
from rig import melee
with zipfile.ZipFile(base/'Aetherguard-Gyre-MO2.zip') as src:
    files={name:src.read(name) for name in src.namelist()}
archive='ArcaneConduit-Aetherguard - Main.ba2'
original=work/'original.ba2'
original.write_bytes(files[archive])
pack=melee.dw.Archive(original)
entries={k:pack.read(k) for k in pack.files}
moves=motion.moves
motion.moves=lambda: (row for row in moves() if row[0] in techniques.keys)
for view in ('player','1stperson'):
    motion.build(view)
    for cue in techniques.keys:
        for lead in 'lr':
            for ext in ('.af','.afx'):
                p=motion.folder(view)/('aetherguard_'+lead+'_'+cue+ext)
                key=p.relative_to(rig.DATA).as_posix()
                assert key in entries,key
                if ext=='.af':
                    assert entries[key]!=p.read_bytes(),key
                entries[key]=p.read_bytes()
out=work/archive
melee.dw.ba2_pack.write([(k.replace('/',chr(92)),v) for k,v in entries.items()],out)
check=melee.dw.Archive(out)
assert set(entries)==set(check.files) and all(check.read(k)==v for k,v in entries.items())
files[archive]=out.read_bytes()
print(len(entries),'records checked')
import finish_maps
finish_maps.build(work,files)
dest=base/'Aetherguard-Gyre-Finish-MO2.zip'
with zipfile.ZipFile(dest,'w',zipfile.ZIP_DEFLATED) as out:
    for k,v in files.items():
        out.writestr(k,v)
with zipfile.ZipFile(dest) as z:
    assert not z.testzip() and all(z.read(k)==v for k,v in files.items())
print(dest,len(files),hashlib.sha256(dest.read_bytes()).hexdigest())

