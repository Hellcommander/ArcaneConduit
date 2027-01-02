"""Take local-space fit samples from the actual worn layers, including mod NIFs."""
import argparse
import json
from pathlib import Path
import numpy as np
from rig import GAME, WORK
import actor_hitboxes as ah
import nif_collision as nc

LAYERS = {
    "body": ["hands_3rd", "naked"],
    "miner": ["ssminer_sleeves", "ssminer_lower_body"],
    "marine": ["ucmarine_glove", "ucmarine_padding_b_sleeves", "ucmarine_lowerbody_a"],
    "technician": ["smylz_gloves","smylz_technician_sleeves","smylz_technician_lower_body"],
}

class Sources:
    def __init__(self, archives, loose=()):
        self.loose=loose
        self.index = {}
        for path in archives:
            for _,key,*entry in nc.ba2.iter_names(path,('.mesh','.nif')):
                self.index[key.replace(chr(92),'/').lower()] = (path,*entry)

    def get(self, rel):
        rel = rel.replace(chr(92),'/').lower()
        if Path(rel).is_absolute() or '..' in Path(rel).parts:
            raise ValueError(rel)
        for root in [*reversed(self.loose),GAME/'Data']:
            if (root/rel).is_file():
                return (root/rel).read_bytes()
        return nc.ba2.extract_one(*self.index[rel])

    def sample(self, sources):
        by_bone = {}
        for source in sources:
            nif = nc.NifFile(self.get(source))
            for names, xf, rel in ah.shapes(nif):
                pos, dom = ah.read_skinned_mesh(self.get(rel))
                for i,name in enumerate(names):
                    if name[:2] in ('L_','R_') and (dom==i).any():
                        # Human BSSkin rows multiply column vectors. With row arrays
                        # the untransposed product puts toes metres off the foot.
                        r,t,s = xf[i]
                        pts = (pos[dom==i] @ r.T)*s+t
                        by_bone.setdefault(name, []).append(pts)
        return {n:np.concatenate(parts) for n,parts in by_bone.items()}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--archive',type=Path,action='append',default=[])
    ap.add_argument('--loose',type=Path,action='append',default=[],help='Mod root containing Meshes and Geometries')
    ap.add_argument('--layers',type=Path,help='JSON mapping fit names to lists of relative NIF paths')
    args = ap.parse_args()
    files = [GAME/f'Data/Starfield - Meshes{suffix}.ba2' for suffix in ('01','02','Patch')]
    custom = list(Path('D:/ModOrganizer/Starfield/mods/X-001 Technician Spacesuit').glob('*Main.ba2'))
    db = Sources(files + custom + args.archive,args.loose)
    layers = {}
    for layer, stems in LAYERS.items():
        if layer=='technician' and not custom:
            continue
        for sex in ('m','f'):
            sources = []
            for stem in stems:
                matches = [s for s in db.index if s.endswith('/'+stem+'_'+sex+'.nif')]
                if len(matches)!=1:
                    raise ValueError((stem,matches))
                sources.extend(matches)
            layers[layer+'_'+sex] = sources
    if args.layers:
        layers.update(json.loads(args.layers.read_text()))
    folder = WORK/'samples'
    folder.mkdir(exist_ok=True,parents=True)
    for key,sources in layers.items():
        sample = db.sample(sources)
        print(key, ' '.join(f'{bone}={len(sample.get("L_"+bone,[]))}' for bone in
                            ['Forearm','Wrist','Index','Foot','Toe','Calf']))
        if not key.replace('_','').isalnum():
            raise ValueError(key)
        np.savez_compressed(folder/(key+'.npz'),**sample)
    (folder/'sources.json').write_text(json.dumps(layers, indent=2))

if __name__ == '__main__':
    main()
