"""Check for a wrist separation by testing rigid shell triangle intersections."""
from pathlib import Path
import numpy as np,json
from mathutils.bvhtree import BVHTree
o=Path(__file__).resolve().parents[3]/'Build/ElinMotion'
import sys
if '--digits' in sys.argv:o=o/'Digits'
for name in ['ElinClayGolem','ElinIronGolem','ElinStoneGolem','ElinSkeletonWarrior','ElinCrystalSkeleton']:
    v,f,_,w=json.loads(((o if name.endswith('Golem') or '--ossuary' in sys.argv else Path(__file__).resolve().parents[3]/'Build/ElinOssuary')/(name+'.json')).read_text())
    v=np.array(v);f=np.array(f)
    def shell(b):
        use=np.array([row.get(b,0)>.99 for row in w])
        faces=f[use[f].all(1)]
        return v[use],(np.cumsum(use)-1)[faces].tolist()

    count=0
    for side in ['R_', 'L_']:
        pts,faces=shell(side+'Forearm')
        cuff=BVHTree.FromPolygons(pts.tolist(),faces,all_triangles=True)
        points,tri=shell(side+'Hand')
        for k in sorted(o.glob('*.npz')):
            with np.load(k) as a:
                m=a['new'];bones=list(a['names'])
            rel=np.linalg.inv(m[:,bones.index(side+'Forearm')])@m[:,bones.index(side+'Hand')]
            for frame,matrix in enumerate(rel):
                x=points@matrix[:3,:3].T+matrix[:3,3]
                assert cuff.overlap(BVHTree.FromPolygons(x.tolist(),tri,all_triangles=True)),(name,k,side,frame)
                count+=1
    print(name,count,'wrist contacts',flush=True)
if '--digits' in sys.argv:
    print('Digit wrist checks complete')
else:
    bind=json.loads((o/'bind.json').read_text())
    axis=np.subtract(bind['R_Hand'],bind['R_Forearm'])
    axis/=np.linalg.norm(axis)
    for folder,vec in [(o/'v6backup',np.array([.18,.30,-.937])),(o,axis)]:
        if not folder.exists():continue
        with np.load(folder/'meleeattack_claw01.npz') as a:
            m=a['new'];bones=list(a['names'])
        rel=np.linalg.inv(m[:,bones.index('R_Forearm')])@m[:,bones.index('R_Hand')]
        angles=np.degrees(np.arccos(np.clip((rel[:,:3,:3]@(vec/np.linalg.norm(vec)))@axis,-1,1)))
        print(folder.name,angles[[6,15]],'peak',max(angles),flush=True)
