"""Assemble Knife Arts assets and matching Arcane Conduit SpellDB templates for the backed-up installer."""
import hashlib,json,re,shutil,subprocess,sys
from pathlib import Path

AC=Path(__file__).resolve().parents[1]
BUILD=AC.parent/'Build/D2KnifeArts'
SOURCE=BUILD/'Voxel/Data'
OUT=BUILD/'Install/Data'
PLUGIN=Path('SFSE/Plugins/ArcaneConduit')
DB=OUT/PLUGIN/'SpellDB'
UI=Path('SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit')

def main():
    def run(*args):
        subprocess.run([sys.executable,*args],cwd=AC,check=True)
    run('tools/spell_db.py','build','--out',DB)
    run('tools/spell_db.py','check','--out',DB)
    run('tools/test_d2_knife_arts.py',DB)
    run('tools/test_d2_disasters.py',DB)
    files={}
    registry=PLUGIN/'knife_patterns.json'
    rows=json.loads((AC/'assets/voxel_knives/manifest.json').read_bytes())
    if (SOURCE/registry).exists():
        files[registry]=SOURCE/registry
        rows+=json.loads(files[registry].read_bytes())
    for row in rows:
        if not re.fullmatch(r'[a-z0-9_]+',row['weapon']):raise ValueError(row['weapon'])
        stem='voxel_'+row['weapon']
        nif=Path('Meshes/ArcaneConduit')/(stem+'.nif')
        segments=Path('SFSE/Plugins/MadScience/Segments')/(stem+'.flp.json')
        raw=(SOURCE/nif).read_bytes()
        links=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',raw)
        if len(links)!=7 or hashlib.sha256(raw).hexdigest()!=row['sha256']:
            raise ValueError(nif)
        for part in [nif,segments,*[Path('Geometries')/(link.decode()+'.mesh') for link in links]]:
            files[part]=SOURCE/part
    dll=Path('SFSE/Plugins/MadScience.dll')
    files[dll]=SOURCE/dll
    presets=json.loads((DB/'spells.db.json').read_bytes())['dynamicPresets']
    for key,recipe in presets.items():
        if not re.fullmatch(r'd2:arendeth_[a-z0-9_]+',key):continue
        uid=key[3:]
        rel=PLUGIN/'Templates'/(uid+'.json')
        src=AC/'MadScience/plugins/ArcaneConduit/Templates'/rel.name
        cell=json.loads(src.read_bytes())['banks'][0]['cells'][0]
        if cell.get('preset')!=key or cell.get('recipe')!=recipe:raise ValueError(src)
        files[rel]=src
    # The UI mod is linked directly to ArcaneConduit/UI by MO2.
    if not (SOURCE/UI/'grid/main.js').read_bytes()==(AC/'UI'/UI/'grid/main.js').read_bytes():
        raise ValueError('Refresh the staged grid script and DLL together')
    expected=set(files)|{PLUGIN/'SpellDB'/name for name in ('components.json','spells.db.json','spell_parts.json','spells.acdb')}
    extra={p.relative_to(OUT) for p in OUT.rglob('*') if p.is_file()}-expected
    if extra:raise ValueError(f'Unexpected files in isolated install stage: {extra}')
    for rel,src in files.items():
        target=OUT/rel
        target.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(src,target)
    print(len(rows),'patterns,',len(expected),'files staged in',OUT)

if __name__=='__main__':main()
