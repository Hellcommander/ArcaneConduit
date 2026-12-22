"""Linked creature deck, shared by the skinned visual and the walkable Havok shell."""
def box(left,right,rear,front,bottom,top):
    return [(x,y,z) for z in (bottom,top)
            for x,y in ((left,rear),(right,rear),(right,front),(left,front))]
def points(spec):
    if spec.leviathan:
        yield from room([(.5,3.5,9.5)],spec.height,.2,0.)
        yield from room(spec.panels,4.12,12.65,-20.52)
    else:
        yield from room(spec.panels,spec.height,spec.center,0.)

def room(panels,height,x0,y0):
    for panel in centered(panels,height):
        yield [(x+x0,y+y0,z) for x,y,z in panel]

def centered(panels,height):
    for width,rear,front in panels:
        yield box(-width,width,rear,front,height-.15,height)
        for x in (-width,width):
            yield box(x-.06,x+.06,rear,front,height,height+.85)
    width,rear,_=panels[0]
    for x0,x1 in [(-width,0.),(0.,width)]:
        yield box(x0,x1,rear-.06,rear+.06,height,height+.85)
    for i,(width,rear,front) in enumerate(panels):
        gap=panels[i+1][0] if i+1<len(panels) else 0
        for start,end in [(-width,-gap),(gap,width)]:
            yield box(start,end,front-.06,front+.06,height,height+.85)

def check_exported_decks(nc,body,frame,spec):
    """Check the final reduced triangles against both occupied volumes in actor space."""
    import struct
    import numpy as np
    checks=[
        (('scLeviathanBase','View_Front'),(-.3,3.5,16.65),(.7,9.5,18.75)),
        (('scLeviathanSegment','Leviathan_Spine'),(9.15,-23.22,4.12),(16.15,-18.42,6.22)),
    ]
    if spec.ceratotitan:
        checks=[((spec.hull,'View_Front','Ceratotitan_Legs'),(-r,y,spec.height),(r,z,spec.height+2.1))
                for r,y,z in spec.panels]
        checks.append((('Ceratotitan_Legs',),(-11.1,-3.05,0.),(-2.8,-1.45,3.6)))
    if not (spec.ceratotitan or spec.leviathan):
        exterior=(spec.hull,'View_Front')
        checks=[(exterior,(spec.center-r,y,spec.height),(spec.center+r,z,spec.height+2.1))
                for r,y,z in spec.panels]
    for names,lower,upper in checks:
        model=nc.NifFile(body)
        model.blocks=[(t,b) for t,b in model.blocks if t!='BSGeometry' or
                      model.strings[struct.unpack_from('<i',b)[0]].split('_Part')[0] in names]
        triangles,used=nc.nif_triangles(model,render=True)
        assert len(triangles)>0,names
        triangles=triangles@frame
        lo,hi=np.array(lower),np.array(upper)
        # Separating axis test. First reject along the three box axes, then
        # test the face normal and the nine triangle-edge / box-edge axes.
        candidates=((triangles.max(1)>lo)&(triangles.min(1)<hi)).all(1)
        local=triangles[candidates]-(lo+hi)/2
        edges=np.roll(local,1,axis=1)-local
        axes=[np.cross(edges[:,0],edges[:,1])]
        axes.extend(np.cross(e,j) for e in edges.transpose(1,0,2) for j in np.eye(3))
        inside=np.ones(len(local),dtype=bool)
        for axis in axes:
            d=np.einsum('ijk,ik->ij',local,axis)
            radius=abs(axis)@((hi-lo)*.5)
            inside&=(d.min(1)<=radius)&(d.max(1)>=-radius)
        assert not inside.any(),(names,int(inside.sum()))
        print(names[0],len(triangles),'exported triangles clear of deck')

def stage_cabin(spec, verify=False):
    HEIGHT,LIFT=spec.height,spec.lift
    import shark_body_collision as shell
    import numpy as np
    from living_rig import floors,_tris,STEP
    nc=shell.nc
    stage=nc.sfpaths.STAGE
    def clearance(hull,l,r,y,z,level):
        tri=_tris('Meshes/ArcaneConduit/hull_'+hull+'.nif')
        if spec.manta:
            from manta_rig import belly
            tri=tri.copy()
            for v in tri.reshape(-1,3):
                v[2]-=belly(*v,spec.variant)
        if spec.ceratotitan or spec.horn or spec.manta:
            # Sample outward from inside the deck so overlapping layers of the shell
            # cannot change the parity of a ray cast from above the creature.
            grid=np.mgrid[l:r+.01:STEP,y:z+.01:STEP].reshape(2,-1).T
            high=[]
            for x in np.unique(grid[:,0]):
                xy=grid[grid[:,0]==x]
                subset=tri[(tri[:,:,0].min(1)<=x)&(tri[:,:,0].max(1)>=x)]
                origins=np.column_stack((xy,np.full(len(xy),level+1.05)))
                up=np.tile([0.,0.,1.],(len(xy),1))
                bottom=shell.first_hits(subset,origins,-up)
                top=shell.first_hits(subset,origins,up)
                # Small openings in the original shell are covered by the deck or
                # give open sky. Never accept a close hit or a wholly missing wall.
                for distances in (bottom,top):
                    hits=distances[np.isfinite(distances)]
                    assert len(hits)>0 and hits.min()>1.05,(x,distances)
                assert np.all(np.isfinite(bottom)|np.isfinite(top)),x
                high.extend(top+level+1.05)
            high=np.array(high)
            high=high[np.isfinite(high)]
        else:
            base,roof,o=floors(tri,{'floor_z':level})
            i,j=np.rint([l/STEP,y/STEP]).astype(int)-o
            k,m=np.rint([r/STEP,z/STEP]).astype(int)-o
            low=base[i:k+1,j:m+1]
            high=roof[i:k+1,j:m+1]
            assert low.size and np.all((low<level)&(high>level+2.1)),(hull,y,z)
        print(hull,y,z,'minimum headroom',round(float(high.min()-level),3))
    if spec.leviathan:
        clearance(spec.hull,-.3,.7,3.5,9.5,HEIGHT-LIFT)
        offset=spec.offsets['scLeviathanSegment']
        assert np.linalg.norm(np.array(offset[:2])-[12.65,-20.52])<.01
        clearance('scLeviathanSegment',-3.5,3.5,-2.7,2.1,4.12-LIFT-offset[2])
    else:
        for r,y,z in spec.panels:
            clearance(spec.hull,spec.center-r,spec.center+r,y,z,HEIGHT-LIFT)
    # Bound each prop and worker using the same orientation and standoff as the FURN records.
    import re
    from pathlib import Path
    script=(Path(__file__).resolve().parents[2]/'Papyrus/Source/arc_livingshell.psc').read_text()
    station_ids='84[A-C]' if spec.horn else '84[2-4]' if spec.ceratotitan else '83[A-C]' if spec.leviathan else '83[2-4]' if spec.whale else '82[A-C]'
    if spec.manta_crew:station_ids='86[2-4]' if spec.variant=='Guardian' else '86[A-C]'
    stations=re.findall(r'FitStation\(\d, 0x'+station_ids+r', ([-.0-9]+), ([-.0-9]+), ([-.0-9]+)\)',script)
    if spec.scythe or (spec.manta and not spec.manta_crew):stations=[]
    else:assert len(stations)==3
    obstacles=[]
    for coords,prop in zip(stations,('research_station','industrial_bench','pharma_bench')):
        x,y,yaw=map(float,coords)
        if spec.leviathan:
            x-=12.65
            y+=20.52
        v=_tris('Meshes/ArcaneConduit/Interiors/int_'+('scSpaceManta' if spec.manta_crew else spec.hull)+'_use_'+prop+'.nif').reshape(-1,3)
        dy,dx,h=np.abs(v).max(0)
        assert any(abs(x)+dx<w-.06 and y-dy>a+.06 and y+dy<b-.06 for w,a,b in spec.panels) and h<2.1
        obstacles.extend([(x,y,dx,dy),(x-np.sign(yaw)*(dx+.38),y,.32,.32)])
    obstacles.append((1.4,3.6,.32,.32) if spec.whale else (-.95,1.2,.32,.32))
    x,y=(-1.4,3.4) if spec.whale else (-1.6,-.5)
    if spec.scythe or (spec.manta and not spec.manta_crew):
        obstacles.clear()
        w,start,end=spec.panels[0]
        assert w>.46 and start+.38<=spec.anchors['Mount_Hatch_Main'][1]<spec.helm<=end-.38
        route=np.linspace([spec.center,spec.anchors['Mount_Hatch_Main'][1]],[spec.center,spec.helm],100)
    elif spec.manta_crew:
        obstacles[-1]=(-1.4,1.55,.32,.32)
        route=np.vstack([np.linspace([-1.4,.15],[0,.15],100),np.linspace([0,.15],[0,spec.helm],400)])
    elif spec.horn:
        obstacles[-1]=(-1.45,0.,.32,.32)
        route=np.vstack([np.linspace([-1.45,-1.65],[0,-1.65],100),np.linspace([0,-1.65],[0,spec.helm],400)])
    elif spec.ceratotitan:
        obstacles[-1]=(-1.4,-3.,.32,.32)
        route=np.vstack([np.linspace([-1.3,-4.7],[0,-4.7],100),np.linspace([0,-4.7],[0,spec.helm],400)])
    elif spec.leviathan:
        obstacles[-1]=(-1.55,1.32,.32,.32)
        route=np.vstack([np.linspace([-1.55,-1.95],[0,-1.95],100),np.linspace([0,-1.95],[0,1.37],400)])
    else:
        route=np.vstack([np.linspace([x,y],[0,y],50),np.linspace([0,y],[0,spec.helm],450)])
    if spec.name == 'Dragon':
        # Read the actual Papyrus placements. The toilet art and sit marker share one footprint.
        furniture=re.findall(r'FitStation\(([3-6]), 0x([0-9A-F]+), ([-.0-9]+), ([-.0-9]+), ([-.0-9]+)\)',script)
        assert [f[1] for f in furniture]==['2E97C9','2E97C9','28B37E','CC45B']
        assert furniture[2][2:]==furniture[3][2:]
        for slot,_,sx,sy,angle in furniture[:3]:
            x,y,yaw=map(float,(sx,sy,angle))
            if slot=='5':
                assert yaw==0
                y+=.35
                dx,dy=.25,.40
            else:
                assert x*yaw>0 and abs(yaw)==90
                dx,dy=.52,1.01
            assert any(abs(x)+dx<r and y-dy>lo and y+dy<hi for r,lo,hi in spec.panels)
            for u,v,w,h in obstacles:
                assert abs(x-u)>w+dx or abs(y-v)>h+dy,(slot,x,y,u,v)
            obstacles.append((x,y,dx,dy))
    for x,y in route:
        for u,v,w,h in obstacles:
            assert abs(x-u)>w+.4 or abs(y-v)>h+.4,(x,y,u,v)
    print(spec.name,'aisle clear at',len(route),'positions',len(obstacles),'obstacles')
    body=(stage/f'Meshes/Actors/{spec.actor}/Mesh/{spec.actor}_Body/{spec.actor}_Body.nif').read_bytes()
    check_exported_decks(nc,body,shell.ACTOR_FRAME,spec)
    nif=shell.shell_container(body)
    blobs=[nc.convex_body_blob(*nc.hull_faces(np.array(p)),layer=shell.LAYER) for p in points(spec)]
    nc.attach(nif,blobs)
    dest=stage/f'Meshes/ArcaneConduit/LivingShips/{spec.actor}_Shell.nif'
    if verify:
        assert dest.read_bytes()==nif.encode(),dest
    else:
        dest.write_bytes(nif.encode())
    print(dest,len(blobs))

if __name__=='__main__':
    import sys
    from linked_species import Species
    stage_cabin(Species.from_args(sys.argv))
