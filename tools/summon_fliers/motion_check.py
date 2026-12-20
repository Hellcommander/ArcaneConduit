"""Sample the authored skin against the installed shared rig, evaluating every blended edge."""
from release import np,root,out,species,json
from summon_gaits import rig_frames,api,gait,fk
rig=root/'Data/Meshes/Actors/FogWisp/CharacterAssets/skeleton.rig'
frames=rig_frames(api,rig)
names,parents,bind,rest=frames
T=np.diag([-1.,-1.,1.,1.])
poses=[]
for clip in ['idle','walkforward','runforward']:
    title,tr,n=gait.read_clip(api,rig,rig.parents[1]/'Animations'/(clip+'.af'))
    world=fk(frames,tr,n)
    for f in np.linspace(0,n,13,dtype=int):
        poses.append(T@world[:,f]@np.linalg.inv(rest)@T)
stats={}
for name in species:
    v,f,tiles,w=json.loads((out/(name+'.json')).read_text())
    group={g for row in w for g in row if row[g]>0}
    assert len(group)==34 and group<=set(names)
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
    stats[name]=dict(sample_count=len(poses),max_edge_ratio=round(peak,3),p99_edge_ratio=round(percentile,3))
    print(name,stats[name],flush=True)
(out/'motion_check.json').write_text(json.dumps(stats,indent=2))
