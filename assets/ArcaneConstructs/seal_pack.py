"""Check the packaged MadScience names and pair them with the matching native build."""
from pathlib import Path
import json,zipfile,subprocess,sys,struct
D=Path(__file__).resolve().parent
root=D.parents[2]
w=root/'Build/FluxConstruct'
out=w/'SealRuntime'
native=root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src'
sys.path.insert(0,str(root/'ArcaneConduit/tools'))
import ba2_pack
from nif_collision import NifFile
dll='SFSE/Plugins/MadScience.dll'
blob=(out/dll).read_bytes()
assert b'bound seed band crown' in blob and b'incomplete mask' in blob
assert (out/dll).stat().st_mtime>=max((native/n).stat().st_mtime for n in ['ImportedSpellRuntime.cpp','SummonSeal.h'])
with zipfile.ZipFile(w/'FluxMadScience-MO2.zip') as old:
    files={k:old.read(k) for k in old.namelist()}
with zipfile.ZipFile(w/'FluxMadScience-Source.zip') as old:
    actors=json.loads(old.read('MagicNodes.json'))['actors']
assert len(actors)==31 and len(set(actors.values()))==3
assert all(key.encode() in blob for key in actors)
main=out/'main.ba2'
main.write_bytes(files['FluxSummons - Main.ba2'])
bank={k.lower().replace(chr(92),'/'):v for k,v in ba2_pack.read(main)}
tags=[]
for key in sorted(set(actors.values())):
    n=NifFile(bank[key])
    parts=[n.strings[struct.unpack_from('<I',b)[0]] for t,b in n.blocks if t=='BSGeometry']
    tags.extend(t for t in parts if t.startswith('FLP:id='))
assert len(tags)==9
(w/'Seal').mkdir(exist_ok=True)
(w/'Seal/tags.txt').write_text(chr(10).join(tags)+chr(10))
for test in ['madscience_test.cmd','routes.cmd']:
    subprocess.run([str(D/test)],cwd=root,check=True)
doc=json.loads((D/'summon_companion.json').read_text())
steps=doc['steps']
selected=['SummonShadowWisp','SummonBloodServant','SummonBear']
probe=steps[:35]
for key in selected:
    i,=[i for i,a in enumerate(steps) if a.get('name','').startswith(key+' selects ')]
    start=max(j for j in range(i) if steps[j].get('name')=='remove the old target')
    assert sum(a['do']=='mark' for a in steps[start:i])==1
    probe.extend(steps[start:i+1])
    probe.append(dict(do='expect_log',file='MadScience.log',name=key+' discovers the seal',since='mark',
                      pattern=r'FluxSeal. ticket [1-9][0-9]* bound seed band crown',within=2))
    probe.append(dict(do='expect_log',file='MadScience.log',name=key+' has no missing parts',since='mark',
                      pattern=r'FluxSeal. ticket [1-9][0-9]* incomplete mask',within=.4,absent=True))
    probe.extend(steps[i+1:i+4])
doc.update(steps=probe,name='Flux live seal discovery',description='Fresh QASmoke with the companion enabled. Check each rig for MadScience seal discovery.',timeout=600)
(out/'seal_probe.json').write_text(json.dumps(doc,indent=2))
files[dll]=blob
dest=w/'FluxSeals-MO2.zip'
with zipfile.ZipFile(dest,'w',zipfile.ZIP_DEFLATED) as z:
    for k,v in files.items():z.writestr(k,v)
updates={p.relative_to(root).as_posix():p for p in [native/'ImportedSpellRuntime.cpp',native/'SummonSeal.h',D/'madscience_test.cpp',D/'madscience_test.cmd',D/'link_seal.py',D/'seal_pack.py',D/'README.md']}
updates['seal_probe.json']=out/'seal_probe.json'
source=w/'FluxSeals-Source.zip'
with zipfile.ZipFile(w/'FluxMadScience-Source.zip') as old, zipfile.ZipFile(source,'w',zipfile.ZIP_DEFLATED) as z:
    for k in old.namelist():
        if k not in updates:z.writestr(k,old.read(k))
    for k,p in updates.items():z.write(p,k)
for archive in [dest,source]:
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None and len(z.namelist())==len(set(z.namelist()))
        if archive==dest:assert all(z.read(k)==v for k,v in files.items())
        else:assert all(z.read(k)==p.read_bytes() for k,p in updates.items())
print('Verified 31 actors, 3 rig masks, both archives and the staged DLL.')
