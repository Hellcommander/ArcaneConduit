"""Assemble a local test overlay using only referenced outputs and the shared DLL."""
import json
from pathlib import Path
import shutil
from rig import DATA, WORK, SOURCE, melee
from wear import FOLDER, kit, nc, ah
from check import motion, geometry
import check_graphs
import graphs
from partners import responses, DEST

def stage():
    motion()
    geometry()
    manifest=json.loads((WORK/'fits.json').read_text())
    paths=[Path(kit.PLUGIN),Path('ArcaneConduit-Aetherguard - Main.ba2')]
    archive=melee.dw.Archive(DATA/paths[-1])
    check_graphs.verify(archive)
    clips=[tag for layer in graphs.roots['player_melee.agx'] for tag in graphs.groups[layer]]
    for prefix in ['','_1stperson/']:
        for tag in clips:
            for suffix in ['.af','.afx']:
                f=Path('meshes/actors/human')/prefix/'animations/aetherguard'/(tag.lower()+suffix)
                assert (DATA/f).read_bytes()==archive.read(f.as_posix())
    for tag,move,lead,last in responses():
        for suffix in ('.af','.afx'):
            path=DEST/(tag.lower()+suffix)
            assert archive.read(path.relative_to(DATA).as_posix())==path.read_bytes()
    for name in manifest['stats']:
        f=Path('Meshes')/FOLDER/(name+'.nif')
        paths.append(f)
        paths.extend(Path(p) for p in ah.mesh_paths(nc.NifFile((DATA/f).read_bytes())))
    # A motion-only rebuild can change the catalog without rerunning wear.py.
    # Keep the generated gear mapping and refresh the packs used by motion.py.
    for pack in (SOURCE/'Combat/Movesets').glob('*.aeg'):
        shutil.copyfile(pack,DATA/kit.MOVES/pack.name)
    for sub in ['Materials','Textures',kit.MOVES]:
        paths.extend(p.relative_to(DATA) for p in (DATA/sub).rglob('*') if p.is_file())
    sources={p:DATA/p for p in paths}
    dll=Path('SFSE/Plugins/MadScience.dll')
    sources[dll]=kit.STAGE/dll
    out=WORK/'Stage/Data'
    for rel,src in sources.items():
        dest=out/rel
        dest.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,dest)
        assert dest.read_bytes()==src.read_bytes()
    extra={p.relative_to(out) for p in out.rglob('*') if p.is_file()}-set(sources)
    if extra:
        raise ValueError(f'Unreferenced files in previous stage: {extra}')
    print(len(sources),'stage files verified',out)

if __name__=='__main__':
    stage()
