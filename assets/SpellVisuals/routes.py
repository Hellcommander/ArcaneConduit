"""Discover shared and empty world models. Persist the light IDs across rebuilds."""
import collections,json,sys
from pathlib import Path
src=Path(__file__).resolve().parent
root=src.parents[2]
sys.path[:0]=[str(root),str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
from plugin_doc import PluginDocument
out=root/'Build/SpellVisuals'
ini=root/'Data/SFSE/Plugins/ArcaneConduit.ini'
def entries(lines):
    inside=False
    for i,line in enumerate(lines):
        if line.strip().startswith(b'['):
            inside=line.strip()==b'[Spells]'
        if inside and b'=Arc_Spell_' in line:
            data=line.split(b'=',1)[1].split(b'|')
            if data[2]:yield i,data[0][10:].decode(),data[2].decode()
def inputs():
    records={}
    for name in ('ArcaneConduit.esm','MadScience_CatalogHazards.esm'):
        doc=PluginDocument.load(root/'Data'/name)
        assert doc.tes4.masters==['Starfield.esm'],doc.tes4.masters
        records.update(doc.by_edid())
    lines=ini.read_bytes().splitlines(keepends=True)
    routes={k:h for _,k,h in entries(lines)}
    paths={k:records[h].sub(b'MODL').lower() for k,h in routes.items()}
    freq=collections.Counter(paths.values())
    shared={k:routes[k] for k,v in paths.items() if freq[v]>1 or b'fxemptynode' in v}
    # Different filenames, identical exported vertex streams in the original archive.
    if routes.get('WatcherEye')=='Arc_Hazd_HorrorEye':
        shared['WatcherEye']=routes['WatcherEye']
    return records,lines,shared
if __name__=='__main__':
    records,lines,shared=inputs()
    file=src/'ids.json'
    ids=json.loads(file.read_text()) if file.exists() else {}
    for k in sorted(k for _,k,h in entries(lines)):
        if k not in ids:ids[k]=max(ids.values(),default=2047)+1
    assert len(set(ids.values()))==len(ids) and min(ids.values())>=2048 and max(ids.values())<=3071
    file.write_text(json.dumps(ids,indent=2))
    print(len(shared),collections.Counter(shared.values()).most_common(16))
