"""Validate editable Chain Magic delivery, real asset paths and packed preset parity."""
import json,sys,copy,re
from pathlib import Path
from d2_components import chains,chain_presets
import spell_db
stage=Path(sys.argv[1])
live=Path('Data')
root=Path('SFSE/Plugins/ArcaneConduit')
db=root/'SpellDB'
doc=json.loads((stage/db/'spells.db.json').read_bytes())
packed,_=spell_db.read_pack(stage/db/'spells.acdb',workers=2)
assert packed['dynamicPresets']==doc['dynamicPresets']
old=json.loads((live/db/'spells.db.json').read_bytes())
old['dynamicPresets'].update(chain_presets())
assert old==doc
catalog=json.loads((stage/'SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/catalog.json').read_bytes())
group={r['name']:r['recipe'] for r in catalog['imports']['D2R / BarbarianChainMagic']}
assert len(group)==len(chains())==9
tests=[]
for uid,t in chains().items():
 assert t==json.loads((stage/root/'Templates'/(uid+'.json')).read_bytes())
 c=t['banks'][0]['cells'][0]
 r=c['recipe']
 assert r==packed['dynamicPresets'][c['preset']] and r[2]==group[r[0]]
 body=r[2]['record'][0]
 assert body in json.loads((live/db/'components.json').read_bytes())['projectiles']
 path=live/'Meshes/ArcaneConduit/ArendethD2'/(body.removeprefix('Arc_Proj_Imported_')+'.nif')
 if not path.exists():path=next((live/'Meshes/ArcaneConduit').rglob(path.name))
 refs=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',path.read_bytes())
 assert refs and all((live/'Geometries'/(ref.decode()+'.mesh')).is_file() for ref in refs)
 tests.append(r)
 for kind in ('Arc_MGEF_Arc','Arc_MGEF_Decay'):
  variant=copy.deepcopy(r)
  variant[0]='Custom test'
  variant[2]['effects'].append([kind,5,3 if kind.endswith('Decay') else 0])
  tests.append(variant)
print('9 editable templates and native asset chains passed')
Path(sys.argv[2]).write_text(json.dumps(tests))
