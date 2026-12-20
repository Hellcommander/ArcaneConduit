"""Build the three-file update and a fresh-session ModBot pose check."""
from pathlib import Path
import hashlib, json, sys, zipfile
d=Path(__file__).resolve().parent
root=d.parents[2]
w=root/'Build/FluxTraversal'
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
from plugin_doc import PluginDocument
import ba2_pack as ba
def records(p):
    return {k.removeprefix('Arc_NPC_'):r.form_id&4095 for k,r in PluginDocument.load(p).by_edid().items() if r.signature==b'NPC_'}
plugin='FluxSummons.esm'
main='FluxSummons - Main.ba2'
textures='FluxSummons - Textures.ba2'
with zipfile.ZipFile(w/('FluxPact-MO2.zip' if '--pact' in sys.argv else 'FluxTraversal-MO2.zip')) as z:
    bundle={k:z.read(k) for k in (plugin,main,textures)}
w=w/'Pact' if '--pact' in sys.argv else w
w.mkdir(exist_ok=True)
for k,v in bundle.items():(w/k).write_bytes(v)
actors=records(w/plugin)
assert len(actors)==len(set(actors.values()))==(16 if '--pact' in sys.argv else 12)
data=root/'Data'
assert records(data/plugin).items()<=actors.items()
dll=(data/'SFSE/Plugins/MadScience.dll').read_bytes()
assert all(('Arc_NPC_'+k).encode() in dll for k in actors)
assert (data/'Scripts/arc_summonactor.pex').is_file()
def members(p):return {k.replace(chr(92),'/').lower():v for k,v in ba.read(p)}
new=members(w/main)
live=members(data/main)
assert live.keys()<=new.keys()
for k,v in live.items():
    if k.endswith(('.af','.afx')) or '/animationoffsets/' in k:continue
    assert new[k]==v,k
for name in actors:
    assert any(k.endswith('/'+name.lower()+'_body.nif') for k in new),name
print('Loose overrides', [k for k,v in new.items() if (data/k).exists() and (data/k).read_bytes()!=v])
target=w/'FluxTraversal-Update.zip'
with zipfile.ZipFile(target,'w',zipfile.ZIP_DEFLATED,compresslevel=3) as z:
    for k,v in bundle.items():z.writestr(k,v)
with zipfile.ZipFile(target) as z:
    assert z.testzip() is None and set(z.namelist())==set(bundle)
    assert all(z.read(k)==v for k,v in bundle.items())
steps=[dict(do='mark'),dict(do='console',command='coc QASmoke',name='Fresh QASmoke',abort_on_fail=True),
       dict(do='wait_world',settle=7,timeout=300,abort_on_fail=True),dict(do='wait',seconds=8)]
for i,(name,fid) in enumerate(actors.items()):
    base=f'FluxSummons.esm:0x{fid:X}'
    steps.extend([dict(do='console',name='Place '+name,command='player.placeatme {'+base+'} 1 5 '+str(round(360*i/len(actors)))),
                  dict(do='wait',seconds=1.5),dict(do='tag',name='Identify '+name,tag=name,nearest_actor=True,base=base,radius=16)])
    for j,delay in enumerate((.5,.29,.37,.54)):
        steps.extend([dict(do='wait',seconds=delay),dict(do='probe',name=f'Pose {name} {j}',ref=name,expect=dict(found=True,has_3d=True))])
doc=dict(name='Flux summon joint movement',description='Fresh QASmoke only. No saves or loads. Check each body at four different times.',steps=steps,timeout=540)
(d/('pact_probe.json' if '--pact' in sys.argv else 'motion_probe.json')).write_text(json.dumps(doc,indent=1))
print(target,len(new),len(actors),'actors')
print('Installed archive already matches:',all((data/k).read_bytes()==v for k,v in bundle.items()))

