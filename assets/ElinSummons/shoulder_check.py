"""Check for a shoulder separation by testing rigid shell triangle intersections."""
from pathlib import Path
import numpy as np,json
from mathutils.bvhtree import BVHTree
o=Path(__file__).resolve().parents[3]/'Build/ElinMotion'
for name in ['ElinClayGolem','ElinIronGolem','ElinStoneGolem','ElinSkeletonWarrior','ElinCrystalSkeleton']:
    v,f,_,w=json.loads(((o if name.endswith('Golem') else o.parent/'ElinOssuary')/(name+'.json')).read_text())
    v=np.array(v);f=np.array(f)
    def shell(b):
        use=np.array([row.get(b,0)>.99 for row in w])
        faces=f[use[f].all(1)]
        return v[use],(np.cumsum(use)-1)[faces].tolist()
    pts,faces=shell('Spine')
    chest=BVHTree.FromPolygons(pts.tolist(),faces,all_triangles=True)
    for k in ['walkforward','meleeattack_claw01','meleeattackpower_claw01']:
        a=np.load(o/(k+'.npz'))
        m=a['new'];bones=list(a['names'])
        local=np.linalg.inv(m[:,bones.index('Spine')])
        gaps=[]
        for b in ['L_Arm','R_Arm']:
            arm=local@m[:,bones.index(b)]
            points,tri=shell(b)
            for frame,matrix in enumerate(arm):
                x=points@matrix[:3,:3].T+matrix[:3,3]
                if not chest.overlap(BVHTree.FromPolygons(x.tolist(),tri,all_triangles=True)):gaps.append((b,frame))
        print(name,k,len(gaps),'detached',gaps[:4],flush=True)
