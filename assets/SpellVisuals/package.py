"""Create flat MO2 archives and editable sources. Run after verify.py."""
from pathlib import Path
import json,zipfile,hashlib
src=Path(__file__).resolve().parent
root=src.parents[2]
out=root/'Build/SpellVisuals'
def package(name,files):
    path=out/('ArcaneConduit-'+name+'.zip')
    with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED,compresslevel=4) as z:
        for file,arc in files:z.write(file,arc)
    with zipfile.ZipFile(path) as z:
        assert len(set(z.namelist()))==len(z.namelist())
        assert z.testzip() is None
        print(path.name,len(z.namelist()),path.stat().st_size)
jobs=json.loads((out/'jobs.json').read_text())
inputs=json.loads((out/'inputs.json').read_text())
assert all(hashlib.sha256((root/'Data'/file).read_bytes()).hexdigest()==sha for file,sha in inputs.items())
files=sorted(p for p in (out/'Data').rglob('*') if p.is_file())
assert len(files)==len(jobs)*7+1,'Unexpected asset count. Rebuild in an empty staging folder.'
package('SpellVisuals',[(p,p.relative_to(out/'Data')) for p in files])
package('WorldVisuals',[(out/'World'/name,name) for name in ('ArcaneConduit_SpellVisuals.esm','SFSE/Plugins/ArcaneConduit.ini')]+[(p,p.relative_to(out)) for p in (out/'Particles').rglob('*.psfx')])
source=[p for p in src.iterdir() if p.is_file()]+[root/'ArcaneConduit/tools/bolt_looks.py',root/'ArcaneConduit/spells/catalog.json']
source+=[out/file for file in ('verified.csv','jobs.json','inputs.json','SpellVisuals.png','SpellVisuals.blend','WorldVisuals.png','WorldVisuals.blend')]
source+=sorted((out/'png').glob('*.png'))
source.append(root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src/Device.cpp')
source.append(root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src/Spells.cpp')
source.append(out/'cast-audit.csv')
source.append(out/'SpellMotion.html')
source.extend(out/p for p in ['world-audit.csv','particle-audit.csv','reference-records.json','reference-index.json'])
package('SpellSources',[(p,p.relative_to(root)) for p in source])
