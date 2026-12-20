"""Build targeted ModBot scenarios against the current ArcaneConduit.ini. No game launch."""
from beast_roster import beast_names,beast_routes
from pathlib import Path
from types import SimpleNamespace
import sys,json
from roster import routes
from wisp_roster import wisp_routes
routes=routes+wisp_routes+beast_routes
D=Path(__file__).resolve().parent
root=D.parents[2]
sys.path.insert(0,str(root/'SFCoreFixes/tools/modbot'))
import spell_system as spells
ini=spells.ini_sections(spells.sfpaths.DATA/'SFSE/Plugins/ArcaneConduit.ini')
index={v.split('|')[0].strip():k for k,v in ini['Spells']}
selected={index['Arc_Spell_Flux'+suffix]:(suffix,base,new) for suffix,base,_,new,_ in routes}
assert len(selected)==len(routes)
for companion in [True,False]:
    args=SimpleNamespace(parts=['forms'],base='Emberlance',cell='QASmoke',dwell=7.0,limit=0,school=None,shots=True,only=selected,target_each=True)
    doc=spells.build(args)
    mode='companion' if companion else 'fallback'
    doc['name']='Flux summon '+mode
    doc['description']='Use a fresh test session with FluxSummons.esm '+('enabled' if companion else 'disabled')+'. Check the exact summon NPC and inspect cast screenshots.'
    steps=[]
    seen=set()
    for step in doc['steps']:
        steps.append(step)
        if step.get('fn')=='GetRuneName' and step['args'][0]==spells.FORM:
            key=step['expect']['equals']
        if step.get('name','').endswith(': cast went out'):
            suffix,base,new=selected[key]
            assert suffix not in seen
            seen.add(suffix)
            expected=new if companion else base
            steps.append(dict(do='expect_log',name=suffix+' selects '+expected,file='MadScience.log',since='mark',
                pattern='Arc_Spell_Flux'+suffix+' -> Arc_NPC_'+expected+' ticket [1-9][0-9]*',within=2.0))
    assert len(seen)==len(routes)
    doc['steps']=steps
    path=D/('summon_'+mode+'.json')
    path.write_text(json.dumps(doc,indent=1))
    print(path.name,len(steps),len(seen))

# Discover every probe target from the packed plugin, never from a load-order slot.
sys.path.insert(0,str(root/'ArcaneConduit/tools'))
from plugin_doc import PluginDocument
from roster import names
plugin=root/'Build/FluxConstruct/Combined/Data/FluxSummons.esm'
records=PluginDocument.load(plugin).by_edid()
actors={key.removeprefix('Arc_NPC_'):r.form_id & 4095 for key,r in records.items() if r.signature==b'NPC_'}
assert set(names)<=actors.keys() and len(actors)==len(set(actors.values()))
steps=[dict(do='mark'),dict(do='console',command='coc QASmoke',name='Fresh QASmoke session',abort_on_fail=True),
       dict(do='wait_world',name='Wait for world',settle=7,timeout=300,abort_on_fail=True),dict(do='wait',seconds=10)]
for i,(tag,fid) in enumerate(actors.items()):
    base=f'FluxSummons.esm:0x{fid:X}'
    angle=round(i*360/len(actors))
    steps.extend([dict(do='console',name='Place '+tag,command='player.placeatme {'+base+'} 1 5 '+str(angle)),
                  dict(do='wait',seconds=1.5),dict(do='tag',name='Identify '+tag,tag=tag,nearest_actor=True,base=base,radius=16),
                  dict(do='probe',name='Check '+tag,ref=tag,expect=dict(found=True,has_3d=True))])
steps.append(dict(do='wait',seconds=3))
for tag in actors:
    steps.append(dict(do='probe',name='Recheck '+tag,ref=tag,expect=dict(found=True,has_3d=True)))
steps.append(dict(do='expect_log',name='No new native errors',file='MadScience.log',since='mark',pattern=' .(E|C). ',absent=True,within=.5))
doc=dict(name='Flux summon body probes',description='Fresh QASmoke only. Resolve the plugin by name and inspect 3D twice for each actor. No save or load.',steps=steps,timeout=480)
(D/'actor_probe.json').write_text(json.dumps(doc,indent=1))
print('Probe actors:',len(actors))
