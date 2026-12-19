"""Verify rigid joints touch in the decoded poses and each digit has a connected tip."""
import numpy as np,json
from mathutils.bvhtree import BVHTree
from pathlib import Path
o=Path(__file__).resolve().parents[3]/'Build/ElinMotion/Digits'
clips=[]
for k in sorted(o.glob('*.npz')):
    with np.load(k) as a:
        clips.append((k.stem,list(a['names']),a['new']))
assert len(clips)==10
for name in ['ElinSkeletonWarrior','ElinCrystalSkeleton']:
    v,f,_,w=json.loads((o/(name+'.json')).read_text())
    v=np.array(v);f=np.array(f)
    assert all(len(r)==1 and sum(r.values())==1 for r in w)
    groups=np.array([next(iter(r)) for r in w])
    assert (groups[f]==groups[f[:,0],None]).all()
    def shell(b):
        use=groups==b
        face=f[use[f[:,0]]]
        return v[use],(np.cumsum(use)-1)[face].tolist()
    def tree(x,tri):return BVHTree.FromPolygons(x.tolist(),tri,all_triangles=True)
    tests=0
    for side in ['R_','L_']:
        for digit in ['Index','Middle','Ring','Little','Thumb']:
            first=side+digit+'1'
            last=side+digit+'2'
            if digit!='Thumb':
                x,tri=shell(last)
                cut=len(x)*11//20
                left=[t for t in tri if t[0]<cut]
                right=[t for t in tri if t[0]>=cut]
                assert tree(x,left).overlap(tree(x,right)),last
            for parent,b in [(side+'Hand',first),(first,last)]:
                home=tree(*shell(parent))
                x,tri=shell(b)
                for k,bones,m in clips:
                    rel=np.linalg.inv(m[:,bones.index(parent)])@m[:,bones.index(b)]
                    for i,r in enumerate(rel):
                        assert home.overlap(tree(x@r[:3,:3].T+r[:3,3],tri)),(name,k,b,i)
                        tests+=1
    print(name,tests,'joint checks passed',flush=True)
