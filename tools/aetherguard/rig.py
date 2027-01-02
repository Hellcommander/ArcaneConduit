"""Read the installed human bind poses. All distances are in metres."""
from pathlib import Path
import sys
import numpy as np

GAME = Path(__file__).resolve().parents[3]
WORK = GAME/'Build/Aetherguard-Wear'
DATA = WORK/'Data'
SOURCE = GAME/'ArcaneConduit/docs/Aetherguard-Concepts'
sys.path[:0] = [str(GAME/'SFCoreFixes/plugins/DualWield/tools'), str(GAME/'ArcaneConduit/tools')]
import cs770a_melee as melee
from _robo_kitten_walk import rig_frames

def load(view='player'):
    path = WORK/(view+'.rig')
    if not path.exists():
        path.parent.mkdir(exist_ok=True, parents=True)
        base = 'meshes/actors/human/' + ('_1stperson/' if view=='1stperson' else '')
        archive = melee.dw.Archive(GAME/'Data/Starfield - Animations.ba2')
        path.write_bytes(archive.read(base+'characterassets/skeleton.rig'))
    return rig_frames(melee.qc._api(), path)

def matrices(view='player'):
    names, _, _, rest = load(view)
    return {n:rest[i] for i,n in enumerate(names)}

if __name__=='__main__':
    for view in ('player','1stperson'):
        names, parents, bind, rest = load(view)
        np.savez(WORK/(view+'.npz'),names=names,parents=parents,bind=bind,rest=rest)
        print(view, len(names), names[:8])
