"""Retopology guides sampled from two cleaned TRELLIS.2 drafts, in millimetres."""
from pathlib import Path
import json,sys
import numpy as np
import trimesh as tm
from scipy.ndimage import gaussian_filter1d

root=Path(__file__).resolve().parents[4]/'Build/Aetherguard-Whip/Trellis2'
def samples(name):
    return np.asarray(tm.load(root/(name+'-refined.glb'),force='mesh').vertices)

def blade():
    v=samples('blade')
    axis=(v[:,0]-v[:,1])/np.sqrt(2)
    across=(v[:,0]+v[:,1])/np.sqrt(2)
    cuts=np.linspace(-.060,.064,25)
    lines=[]
    for cut in cuts:
        ids=np.abs(axis-cut)<.004
        left,right=np.percentile(across[ids],[2,98])
        width=np.ptp(v[ids,2])
        spine=.028-.36*cut
        lines.append([(left-spine)*862,(right-spine)*862,width*132])
    profiles=gaussian_filter1d(lines,.65,axis=0)
    rows=[]
    # A raw axial cut also catches part of both connectors. Taper the ends
    # to the sharpened heel and leading horn instead of capping those cuts.
    for t,(lo,hi,d) in zip(np.linspace(0,1,len(cuts)),profiles):
        y=-57+114*t
        u=np.interp(t,[0,.13,.34,.48,.62,.78,.9,1],[0,.26,.85,1,.91,.71,.35,0])
        center=.5*(lo+hi)*.67 + (1-u)*np.interp(t,[0,.5,1],[-47,0,52])
        width=.5*(hi-lo)*.86*u+.43
        rows.append([float(y),float(center-width),float(center+width),float(np.clip(d,4,8)*u+.19)])
    return rows

def shell(name,ends):
    # Select a single curved shell between the two necks, away from the
    # overlapping coil. Use the 360 px orthographic inspection view.
    v=samples(name)
    a,b=np.array(ends).reshape(2,2)
    p=(v[:,:2]-v[:,:2].min(0)-np.ptp(v[:,:2],axis=0)*.5)
    p=p*[1,-1]*288/np.ptp(v,axis=0).max()+[180,204]
    length=np.linalg.norm(b-a)
    direction=(b-a)/length
    s=(p-a)@direction
    x=(p-a)@np.array([-direction[1],direction[0]])
    radii=[]
    for cut in np.linspace(0,length,13):
        ids=(np.abs(s-cut)<length*.055)&(np.abs(x)<length*.36)
        assert ids.sum()>6,(cut,ids.sum())
        span=np.diff(np.percentile(x[ids],[4,96]))[0]
        depth=np.diff(np.percentile(v[ids,2],[4,96]))[0]*288/np.ptp(v,axis=0).max()
        radii.append(np.sqrt(span*depth))
    r=gaussian_filter1d(radii,1)
    return np.clip(r/r.max(),.38,1).tolist()

if __name__=='__main__':
    profiles=dict(blade=blade(),shell=shell(sys.argv[1],list(map(float,sys.argv[2:6]))))
    print(profiles['shell'])
    (root/'profiles.json').write_text(json.dumps(profiles,indent=2))
