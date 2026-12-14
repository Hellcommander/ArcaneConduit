"""Evaluate ground clearance from decoded AF skin matrices, including shared short feet."""
from pathlib import Path
import numpy as np,json
out=Path(__file__).resolve().parents[3]/'Build/ElinMotion'
stats={}
for name in ['ElinStoneGolem','ElinIronGolem','ElinClayGolem','ElinSkeletonWarrior','ElinCrystalSkeleton']:
    base=out if name.endswith('Golem') else out.parent/'ElinOssuary'
    v,_,_,w=json.loads((base/(name+'.json')).read_text())
    stats[name]={}
    for k in ['walkforward','walkbackward','jogforward','runforward']:
        a=np.load(out/(k+'.npz'))
        soles=[]
        for s in ['L_Foot','R_Foot']:
            pts=np.array([p for p,r in zip(v,w) if r.get(s,0)>.999])
            row=a['new'][:,list(a['names']).index(s),2,:]
            z=(row@np.c_[pts,np.ones(len(pts))].T).min(axis=1)
            soles.append(z)
            assert z.min()>-.001,(name,k,s,z.min())
            if name.endswith('Golem'):
                tip=pts[pts[:,1].argmax()]
                assert abs(tip[1]-.55)<1e-5
                assert max(row@np.r_[tip,1])>.12
        contact=np.minimum(*soles)
        peak=round(float(abs(contact).max()*1000),3)
        if k.startswith('walk') or name.endswith('Golem'):assert peak<1,(name,k,peak)
        stats[name][k]=dict(max_gap_or_penetration_mm=peak,flight_frames=int(sum(contact>.001)))
print(stats)
(out/'contact.json').write_text(json.dumps(stats,indent=2))
