"""Split the turret at its authored pivots for procedural animation by Device.cpp."""
import numpy as np,trimesh as tm,json
from PIL import Image
from pathlib import Path
D=Path(__file__).resolve().parent
out=D.parents[2]/'Build/ElinSummons/input'
out.mkdir(exist_ok=True,parents=True)
data=json.loads((D/'geometry.json').read_text())['ElinTurret']
mat=tm.visual.material.PBRMaterial(name='Patina',baseColorTexture=Image.open(D/'Minerals.png'),metallicFactor=.58,roughnessFactor=.39)
scene=tm.Scene()
for key in ['Base','Crown','Lens']:
    vs=[];fs=[];uv=[]
    for b,t,v,f in data['parts']:
        if (b if b in ('Crown','Lens') else 'Base')!=key:continue
        m=tm.Trimesh(v,f,process=False)
        points=m.triangles.reshape((-1,3))
        axis=np.repeat(np.argmax(abs(m.face_normals),axis=1),3)
        xy=points[axis[:,None]!=np.arange(3)].reshape(-1,2)
        uv.extend(((np.array([t%3,2-t//3])+.5+.205*xy)/3).tolist())
        vs.extend(points)
    m=tm.Trimesh(vs,np.arange(len(vs)).reshape((-1,3)),process=False)
    m.visual=tm.visual.TextureVisuals(uv=np.array(uv),material=mat)
    m.apply_transform(tm.transformations.rotation_matrix(-np.pi/2,[1,0,0]))
    scene.add_geometry(m,node_name=key,geom_name=key)
scene.export(out/'ElinTurret.glb')
