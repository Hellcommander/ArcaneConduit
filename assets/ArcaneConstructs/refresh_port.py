"""Repack updated Starfield summons against the last validated traversal build."""
from beast_roster import beast_names,beast_routes
from pathlib import Path
import sys,zipfile,re
D=Path(__file__).resolve().parent
root=D.parents[2]
w=root/'Build/FluxConstruct'
stage=w/'Combined/Data'
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'Tools/unity2sf'),str(root)]
import ba2_pack as ba
main='FluxSummons - Main.ba2'
tex='FluxSummons - Textures.ba2'
plugin='FluxSummons.esm'
prior=root/'Build/FluxTraversal/FluxPact-MO2.zip'
def normalized(s):return s.lower().replace(chr(92),'/')
def motion(k):return k.endswith(('.af','.afx')) or '/animationoffsets/' in k
with zipfile.ZipFile(prior) as z:
    from plugin_doc import PluginDocument
    baseline=w/'refresh-base.esm'
    baseline.write_bytes(z.read(plugin))
    before=PluginDocument.load(baseline).by_edid()
    after=PluginDocument.load(stage/plugin).by_edid()
    from wisp_roster import wisp_names,wisp_routes
    assert len(after)==len(before)+12+4+3*(len(wisp_names)+len(beast_names))
    for name,record in before.items():
        assert after[name].form_id==record.form_id and after[name].payload==record.payload,name
    (w/'refresh-base.ba2').write_bytes(z.read(main))
old={normalized(k):v for k,v in ba.read(w/'refresh-base.ba2')}
base=ba.read(stage/main)
current={normalized(k):v for k,v in base}
assert {k for k in current if motion(k)}=={k for k in old if motion(k)}
assert sum(k.endswith('.af') for k in old)==102
changed=['SkeletonWarrior','CrystalSkeleton','Ghoul','LesserDemon']
for key in changed:
    name='flux'+key.lower()+'_body.nif'
    path,=[k for k in current if k.endswith('/'+name)]
    assert current[path]!=old[path] and b'BSSkin::Instance' in current[path]
    for bank in (old,current):
        geo,=re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',bank[path])
        assert 'geometries/'+normalized(geo.decode())+'.mesh' in bank
for k,v in old.items():
    if not motion(k) and not k.endswith('.mesh') and not any(k.endswith('/flux'+n.lower()+'_body.nif') for n in changed):
        assert current[k]==v,k
merged=[(k,old[normalized(k)] if motion(normalized(k)) else v) for k,v in base]
out=w/'Refresh'
out.mkdir(exist_ok=True)
ba.write(merged,out/main)
assert dict(ba.read(out/main))==dict(merged)
added=['FireElemental','SpiritGuide','EchoSpirit','HolographicDecoy']
native=root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src'
runtime=root/'Build/Data'
dll=w/'Orders/SFSE/Plugins/MadScience.dll'
from roster import routes
routes=routes+wisp_routes+beast_routes
import json
rules=runtime/'SFSE/Plugins/ArcaneConduit/behaviours.json'
modes=json.loads(rules.read_text(encoding='utf-8-sig'))['fluxModes']
profiles=json.loads((D.parents[1]/'spells/ImportedSpellProfiles.json').read_text())
blob=dll.read_bytes()
for suffix,_,_,model,_ in routes:
    key='Arc_Spell_Flux'+suffix
    assert modes.get(key,profiles[key]['mode']) in ('summon','drone'),key
    assert ('Arc_NPC_'+model).encode() in blob
script=w/'DroneScripts/arc_summonactor.pex'
assert script.is_file() and b'FluxSummons.esm' in script.read_bytes()
assert after['Arc_NPC_FluxScannerDrone'].form_id==0xfe000874
assert after['Arc_NPC_FluxHolographicDecoy'].form_id==0xfe000877
with zipfile.ZipFile(w/'FluxMoonwing-MO2.zip') as prev:
    baseline.write_bytes(prev.read(plugin))
    previous=PluginDocument.load(baseline).by_edid()
    assert len(after)==len(previous)+11
    for name,r in previous.items():
        assert (r.form_id,r.payload)==(after[name].form_id,after[name].payload),name
# Audit effective delivery, including the overrides loaded by FluxRuntime.
actor_rows=re.findall(r'\{ "([^"]+)", "Arc_NPC_([^"]+)", [^,}]+(?:, "Arc_NPC_([^"]+)", [^}]+)?\}',(native/'SummonActors.h').read_text())
active={k.removeprefix('Arc_Spell_Flux') for k,v in profiles.items() if modes.get(k,v['mode']) in ('summon','drone')}
commands={'GolemOverdrive','GolemSelfDestruct','ReinforceGolem','TransferConsciousness'}
assert {r[0] for r in actor_rows}==active-{'DeployTurret'}-commands
assert after['Arc_NPC_FluxFamiliar'].form_id==0xfe00087a
assert sum(bool(r[2]) for r in actor_rows)==40
# MSVC can inline the fixed-length wolf comparison. Verify the dispatch key
# in the binary and test the pack-size policy in route_test.cpp.
assert b'SummonWolf\0' in blob and b'Arc_Spell_FluxSummonFamiliar' in blob
assert commands<=active and len(actor_rows)==40
for key in commands:
    assert ('Arc_Spell_Flux'+key).encode() in blob,key
report=[]
for spell,fallback,companion in actor_rows:
    if companion:
        assert after['Arc_NPC_'+companion].signature==b'NPC_'
        assert ('Arc_NPC_'+companion).encode() in blob
    report.append(dict(spell=spell,companion=companion or None,fallback=fallback))
print(len(report),'actor routes,',sum(bool(row['companion']) for row in report),'with companion records')
report.extend(dict(spell=k,command=True,target='owned construct') for k in sorted(commands))
(w/'SummonCoverage.json').write_text(json.dumps(report,indent=2))
dest=w/'FluxBeasts-MO2.zip'
with zipfile.ZipFile(dest,'w',zipfile.ZIP_DEFLATED) as z:
    for p in [out/main,stage/tex,stage/plugin]:z.write(p,p.name)
    z.write(dll,'SFSE/Plugins/MadScience.dll')
    z.write(rules,rules.relative_to(runtime))
    z.write(script,'Scripts/arc_summonactor.pex')
with zipfile.ZipFile(dest) as z:
    assert z.testzip() is None
    assert z.read('SFSE/Plugins/MadScience.dll')==blob
    assert z.read('Scripts/arc_summonactor.pex')==script.read_bytes()
    assert z.read(plugin)==(stage/plugin).read_bytes()
    assert z.read(main)==(out/main).read_bytes()
    assert z.read(tex)==(stage/tex).read_bytes()
with zipfile.ZipFile(w/'FluxMoonwing-MO2.zip') as prev, zipfile.ZipFile(dest) as fresh:
    assert set(prev.namelist())==set(fresh.namelist())
    assert [n for n in prev.namelist() if prev.read(n)!=fresh.read(n)]==[main,tex,plugin,'SFSE/Plugins/MadScience.dll']
print('Checked 4 changed skinned bodies, added 15 summons, preserved prior records and 102 animation slots',dest)

with zipfile.ZipFile(w/'FluxBeasts-Source.zip','w',zipfile.ZIP_DEFLATED) as z:
    z.write(w/'SummonCoverage.json','SummonCoverage.json')
    z.write(D/'Wisps.png','Wisps.png')
    z.write(D/'Moonwing.png','Moonwing.png')
    z.write(D/'ScannerDrone.png','ScannerDrone.png')
    z.write(root/'ArcaneConduit/Papyrus/Source/arc_summonactor.psc','ArcaneConduit/Papyrus/Source/arc_summonactor.psc')
    z.write(D/'Beasts.png','Beasts.png')
    z.write(w/'Wisps/Burrowback.json','Build/FluxConstruct/Wisps/Burrowback.json')
    for name in wisp_names+beast_names:
        for ext in ['.blend','.glb','.json']:
            p=w/'Wisps'/(name+ext)
            z.write(p,p.relative_to(root))
        p=D/(name.replace('Flux','Arcane',1)+'Atlas.png')
        z.write(p,p.relative_to(root))
    z.write(w/'Wisps/wisp_bones.json','Build/FluxConstruct/Wisps/wisp_bones.json')
    changed+=added
    files=[D/(name+ext) for name in changed for ext in ['.blend','.png']]
    files.extend(D/('Arcane'+name+ext) for name in changed for ext in ['.glb','Atlas.png'])
    files.extend(D/(name.lower()+'.json') for name in changed)
    files.extend(D.parent/'ArcaneSummons'/n for n in ['geometry.json','Minerals.png'])
    files.extend(D.parent/'ImportedSpellSources/UnityBases'/n for n in ['actors.json','clips.json'])
    files.extend(D/n for n in ['README.md','ArcaneRefresh.png','Invocations.png','actor_probe.json','summon_companion.json','summon_fallback.json','routes.cmd'])
    files.extend(native/n for n in ['ImportedSpellRuntime.cpp','Targeting.cpp','Targeting.h','SummonActors.h','SummonMotion.h'])
    files.extend([D.parent/'ArcaneSummons/route_test.cpp',native.parent/'behaviours.json',D.parents[1]/'spells/ImportedSpellProfiles.json'])
    for p in sorted(files+list(D.glob('*.py'))):z.write(p,p.relative_to(root))
for archive in [dest,w/'FluxBeasts-Source.zip']:
    with zipfile.ZipFile(archive) as z:assert z.testzip() is None
