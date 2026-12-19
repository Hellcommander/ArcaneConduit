from catalog import *
from datetime import datetime
import shutil
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def install():
    data=ROOT/'Data'
    plugs=Path('SFSE/Plugins')
    ini=plugs/'ArcaneConduit_BoltLooks.ini'
    cat=plugs/'ArcaneConduit/SpellDB/components.json'
    backup=OUT/'backup'/datetime.now().strftime('%Y%m%d-%H%M%S')
    backup.mkdir(parents=True)
    files={Path(k):STAGE/k for k in json.loads((OUT/'verified.json').read_bytes())}
    for k,h in json.loads((OUT/'verified.json').read_bytes()).items():
        assert digest(STAGE/k)==h,k
    routes=json.loads((REG/'routes.json').read_bytes())
    raw=(data/ini).read_bytes()
    for name,model in routes.items():
        path=ART/('d2_fx_'+model+'.nif')
        assert Path('Meshes')/path in files
        raw,n=re.subn(rb'(?m)^Arc_Spell_'+name.encode()+rb'=([^|\r\n]+)',lambda m:m[0].split(b'=')[0]+b'='+str(path).encode(),raw)
        assert n==1,name
    (OUT/'looks.ini').write_bytes(raw)
    files[ini]=OUT/'looks.ini'
    old=json.loads((data/cat).read_bytes())
    new=json.loads(CAT.read_bytes())
    for key in ['projectiles','explosions']:
        prefix = 'Arc_Proj_Imported_' if key=='projectiles' else 'Arc_Expl_Imported_'
        retired = {prefix+stem for stem in RETIRED}
        if retired.intersection(new[key]) or any(new[key].get(k)!=v for k,v in old[key].items() if k not in retired):
            raise ValueError('Stale D2R catalog or unexpected loss of existing component IDs')
    if any(k.stem in RETIRED for k in files):
        raise ValueError('Rebuild verified D2R assets before installation')
    files[cat]=CAT
    for ext in ['pdb','dll']:
        k=plugs/('MadScience.'+ext)
        files[k]=ROOT/'SFCoreFixes/build/windows/x64/releasedbg'/k.name
        assert digest(files[k])==digest(ROOT/'Build/Data'/k)
    changed={k:p for k,p in files.items() if not (data/k).exists() or digest(data/k)!=digest(p)}
    dump(backup/'changes.json',{k.as_posix():digest(p) for k,p in changed.items()})
    for k in changed:
        if (data/k).exists():
            (backup/k).parent.mkdir(exist_ok=True,parents=True)
            shutil.copy2(data/k,backup/k)
    print('installing',len(changed),backup,flush=True)
    for k,p in changed.items():
        dst=data/k
        dst.parent.mkdir(exist_ok=True,parents=True)
        tmp=dst.with_name(dst.name+'.d2install')
        shutil.copy2(p,tmp)
        assert digest(tmp)==digest(p)
        tmp.replace(dst)
    assert all(digest(data/k)==digest(p) for k,p in files.items())
    print('verified',len(files),len(routes))
if __name__=='__main__':install()
