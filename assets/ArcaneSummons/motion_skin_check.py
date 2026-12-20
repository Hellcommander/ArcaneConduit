from pathlib import Path
import json,numpy as np
out=Path(__file__).resolve().parents[3]/'Build/FluxMotion'
species=['FluxStoneGolem','FluxIronGolem','FluxClayGolem']
oss=out.parent/'FluxOssuary'
if (oss/'FluxCrystalSkeleton.json').exists():species+=['FluxSkeletonWarrior','FluxCrystalSkeleton']
poses=[]
for k in ['walkforward','walkbackward','jogforward','runforward','idle','ready_idle','meleeattack_claw01','meleeattackpower_claw01','staggerleft','ready_turninplace_left90']:
    with np.load(out/(k+'.npz')) as a:
        names=list(a['names'])
        m=a['new']
        poses.extend(m[np.linspace(0,len(m)-1,13,dtype=int)])
stats={}
for name in species:
    v,f,tiles,w=json.loads(((out if name.endswith('Golem') else oss)/(name+'.json')).read_text())
    group={g for row in w for g in row if row[g]>0}
    assert len(group)==15 and group<=set(names)
    v=np.array(v);f=np.array(f)
    pairs=np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]])
    edges=np.unique(np.sort(pairs,axis=1),axis=0)
    def lengths(p):return np.linalg.norm(p[edges[:,0]]-p[edges[:,1]],axis=1)
    original=lengths(v)
    use=original>.002
    lookup={}
    for j,row in enumerate(w):
        for bone,value in row.items():
            if value>0:lookup.setdefault(names.index(bone),[]).append((j,value))
    vv=np.c_[v,np.ones(len(v))]
    terms=[]
    for k,items in lookup.items():
        ids,ww=np.array(items).T
        ids=ids.astype(int)
        terms.append((k,ids,vv[ids]*ww[:,None]))
    peak=0;percentile=0
    for matrices in poses:
        result=np.zeros_like(v)
        for k,ids,pts in terms:result[ids]+=pts@matrices[k,:3].T
        ratio=lengths(result)[use]/original[use]
        assert np.isfinite(ratio).all()
        peak=max(peak,float(ratio.max()))
        percentile=max(percentile,float(np.quantile(ratio,.99)))
    assert percentile<1.005,(name,percentile)
    stats[name]=dict(sample_count=len(poses),max_edge_ratio=round(peak,3),p99_edge_ratio=round(percentile,3))
    print(name,stats[name],flush=True)
(out/'motion_check.json').write_text(json.dumps(stats,indent=2))

