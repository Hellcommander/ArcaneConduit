"""Check occupied volumes against actual generated Havok convex inputs."""
import numpy as np
import shark_body_collision as shell
from crew_deck import HEIGHT,STATIONS,model,check
from living_rig import _tris
from scipy.spatial import ConvexHull
from pathlib import Path

def run():
    check()
    samples={}
    def box(name,x,y,w,d,h):
        grid=np.mgrid[-w:w+.001:.10,-d:d+.001:.10,0:h+.001:.10]
        samples[name]=grid.reshape(3,-1).T+[x,y,HEIGHT+.01]
    for fid,prop,x,y,yaw in STATIONS:
        v=_tris('Meshes/'+model(prop)).reshape(-1,3)
        dx,dy,h=v.max(0)
        box(prop,x,y,dy,dx,h)
        box('crew_'+prop,x-np.sign(yaw)*(dy+.38),y,.32,.32,2.1)
    box('aisle_rear',-2.05,-1.8,.43,1.05,2.1)
    box('aisle_front',-.8,1.25,.43,.75,2.1)
    box('cockpit',-1.45,3.1,.43,1.25,2.1)
    bounds={k:(v.min(0),v.max(0)) for k,v in samples.items() if k.startswith(("crew_","research","industrial","pharma"))}
    # Trace a continuous 80 cm wide route with all three workers present.
    route=[(-2.05,-2.45),(-2.05,-1.4),(-1.95,-1.0),(-1.02,.0),
           (-.79,.47),(-.79,1.85),(-1.25,2.38),(-1.45,4.0)]
    ring=np.linspace(0,2*np.pi,32,endpoint=False)
    path=[]
    for start,end in zip(route,route[1:]):
        for x,y in np.linspace(start,end,48):
            for a in ring:
                u,v=x+.40*np.cos(a),y+.40*np.sin(a)
                from crew_deck import PANELS
                assert any(l<=u<=r and p<=v<=q for l,r,p,q in PANELS),(u,v)
                for key,verts in bounds.items():
                    lo,hi=verts
                    assert not (lo[0]<=u<=hi[0] and lo[1]<=v<=hi[1]),(key,u,v)
            path.append((x,y))
    print('Occupied aisle clear',len(path))
    errors=[]
    original=shell.nc.hull_faces
    def probe(p):
        hull=original(p)
        if hull is None or p[:,2].max()<=HEIGHT+.001: return hull
        eq=ConvexHull(p).equations
        for name,v in samples.items():
            subset=v[((v>=p.min(0))&(v<=p.max(0))).all(axis=1)]
            if not len(subset): continue
            bad=subset[(subset@eq[:,:3].T+eq[:,3]<-.001).all(axis=1)]
            if len(bad):
                errors.append((name,len(bad),bad.min(0).round(2).tolist(),bad.max(0).round(2).tolist()))
        return hull
    shell.nc.hull_faces=probe
    stage=shell.nc.sfpaths.STAGE
    try:
        _,report=shell.build((stage/shell.SKELETON).read_bytes(),(stage/shell.BODY).read_bytes(),thickness=.3)
    finally:
        shell.nc.hull_faces=original
    print(report['pieces'],sum(map(len,samples.values())),len(errors),errors[:12])
    assert not errors
if __name__=='__main__': run()
