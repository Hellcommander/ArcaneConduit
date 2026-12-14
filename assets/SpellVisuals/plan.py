import sys,json
from pathlib import Path
from shapes import design
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/SpellVisuals'
out.mkdir(parents=True,exist_ok=True)
sp=json.loads((root/'ArcaneConduit/spells/catalog.json').read_text())['spells']
jobs=[]
from routes import inputs
_,_,hazards=inputs()
for s in sp:
    j=design(s)
    j['tag']='s'+format(j['seed'],'012x')
    jobs.append(j)
    if s['id'] in hazards:
        jobs.append(dict(j,hazard=True,body=hazards[s['id']][9:],tag='h'+j['tag'][1:]))
assert sum(bool(j.get('hazard')) for j in jobs)==len(hazards)
assert len({j['tag'] for j in jobs})==len(jobs)
(out/'jobs.json').write_text(json.dumps(jobs,indent=1))
print(len(jobs),sorted(hazards))
