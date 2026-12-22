"""One orientation-independent, collision-only shell for each grown link."""
import sys
import numpy as np
from scipy.spatial import ConvexHull
import shark_body_collision as shell
from leviathan_spine import PITCH

def build():
    stage=shell.nc.sfpaths.STAGE
    folder=stage/'Meshes/ArcaneConduit/LivingShips'
    model=shell.shell_container((folder/'LivingLeviathan_Shell.nif').read_bytes())
    # Subdivide an icosahedron. The inradius must cover half a pitch even
    # across the widest facet or an actor could slip between joints.
    phi=(1+5**.5)/2
    points=np.array([np.roll([0.,x,y*phi],k) for k in range(3) for x in (-1,1) for y in (-1,1)])
    edges={tuple(sorted((a,b))) for face in ConvexHull(points).simplices
           for a,b in zip(face,np.roll(face,1))}
    points=np.vstack([points,[points[a]+points[b] for a,b in sorted(edges)]])
    points*=1.54/np.linalg.norm(points,axis=1)[:,None]
    planes=ConvexHull(points).equations
    assert np.min(-planes[:,3])>PITCH/2
    blob=shell.nc.convex_body_blob(*shell.nc.hull_faces(points),layer=shell.LAYER)
    shell.nc.attach(model,[blob])
    data=model.encode()
    dest=folder/'LeviathanCollider.nif'
    if '--verify' not in sys.argv:
        dest.write_bytes(data)
    assert dest.read_bytes()==data
    print(dest,len(points),'vertices, minimum radius',min(-planes[:,3]))

if __name__=='__main__':
    build()
