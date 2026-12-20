"""Flux mechanical golem. Coordinates in metres, front -Y."""
import json, numpy as np, trimesh as tm
from pathlib import Path
from PIL import Image
D=Path(__file__).resolve().parent
shared=D.parent/'ArcaneSummons'
bones=json.loads((shared/'geometry.json').read_text())['FluxStoneGolem']['bones']
parts=[]
def put(b,c,m):
    parts.append([b,c,m.vertices.round(6).tolist(),m.faces.tolist()])
def plate(b,c,p,r,angle=0,n=8):
    m=tm.creation.revolve([(0,-1),(.72,-1),(1,-.61),(1,.57),(.68,1),(0,1)],sections=n)
    m.vertices*=(r[0],r[1],r[2])
    m.apply_transform(tm.transformations.rotation_matrix(angle,[0,1,0]))
    put(b,c,m.apply_translation(p))
def pipe(b,c,p,q,r,t=None,n=10):
    v=np.subtract(q,p)
    h=np.linalg.norm(v)
    m=tm.creation.revolve([(0,0),(r,0),(t or r,h),(0,h)],sections=n)
    m.apply_transform(tm.geometry.align_vectors([0,0,1],v))
    put(b,c,m.apply_translation(p))

def finish(name,ref,palette,file):
    source=json.loads((D.parent/'ImportedSpellSources/UnityBases/actors.json').read_text())[ref]
    surface(name,palette)
    assert all(part[0] in bones for part in parts),name
    assert set(bones)-{p[0] for p in parts}=={'Root'}
    (D/file).write_text(json.dumps({name:dict(bones=bones,parts=parts,reference=ref,clips=source['clips'])},separators=(',',':')))

def surface(name,palette):
    atlas=np.array(Image.open(shared/'Minerals.png'),dtype=float)
    for i,c in enumerate(palette.split()):
        t=atlas[i//3*256:i//3*256+256,i%3*256:i%3*256+256]
        t[:]=t/t.mean((0,1))*list(bytes.fromhex(c))
    Image.fromarray(atlas.clip(0,255).astype('uint8')).save(D/(name.replace('Flux','Arcane',1)+'Atlas.png'))
