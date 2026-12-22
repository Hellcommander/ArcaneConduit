"""Shark cabin in actor metres. Independent of creature capsule and pet scale."""
HEIGHT = 4.65
# id, prop, x, y, heading. Local -Y is the working side.
STATIONS = [(0x806,'research_station',.10,-1.95,90),
            (0x807,'industrial_bench',-2.69,1.18,-90),
            (0x808,'pharma_bench',.48,.00,90)]
# Planks share edges so the walk surface and render stay identical.
PANELS = [(-2.65,1.0,-3.0,-.9),(-2.65,.7,-.9,0.),(-2.0,.7,0.,.9),
          (-3.4,-2.0,.0,.9),(-3.4,-.22,.9,2.4),
          (-2.35,-.65,2.4,3.4),(-2.1,-.8,3.4,4.45)]
def points():
    for left,right,rear,front in PANELS:
        yield [(x,y,z) for z in (HEIGHT-.12, HEIGHT)
               for x,y in ((left,rear),(right,rear),(right,front),(left,front))]

def model(prop):
    return rf'ArcaneConduit\Interiors\int_scSpaceShark_use_{prop}.nif'

def records(family='Shark'):
    import sfpaths, ship_usables
    from index import load_index, read_record
    from sfform import from_record
    from sfplugin import zstring
    master=sfpaths.DATA/'Starfield.esm'
    index={e.edid.lower():e for e in load_index(master) if e.edid}
    for fid,prop,*_ in STATIONS:
        kind=ship_usables.role('use_'+prop)
        name=model(prop)
        if family!='Shark':
            hull,first={'Dragon':('scBiometalDragon',0x82A),'Whale':('scSpaceWhale',0x832),
                        'Leviathan':('scLeviathanBase',0x83A),
                        'HornRam':('scHornRam',0x84A),
                        'MantaGuardian':('scSpaceManta',0x862),
                        'MantaRift':('scSpaceManta',0x86A),
                        'Ceratotitan':('scCeratotitan',0x842)}[family]
            name=name.replace('scSpaceShark',hull)
            fid+=first-0x806
        template=read_record(master,index[ship_usables.TEMPLATES[kind].lower()])
        rec=ship_usables.furn(template,edid='Arc_'+family+'_'+prop,form_id=0x01000000+fid,
            model=name,bounds=ship_usables.mesh_bounds((sfpaths.STAGE if family!='Shark' else sfpaths.DATA)/'Meshes'/name),
            kind=kind,full=family+' '+ship_usables.LABELS[kind],zstring=zstring,from_record=from_record)
        # No test-cell exit teleport. Preserve native research workstation VMAD.
        rec.subs[:]=[s for s in rec.subs if s.tag!=b'VMAD' or b'arc_shipfurniture' not in s.data]
        import struct
        for marker in rec.subs:
            if marker.tag==b'SNAM':
                buf=bytearray(marker.data)
                y=struct.unpack_from('<f',buf,4)[0]
                struct.pack_into('<f',buf,4,y+ship_usables.STAND_OFF-.38)
                marker.data=bytes(buf)
        rec.sync()
        yield rec

def check():
    import numpy as np
    from living_rig import floors,_tris
    base,roof,o=floors(_tris('Meshes/ArcaneConduit/hull_scSpaceShark.nif'),dict(floor_z=HEIGHT-5.5))
    def verify(left,right,rear,front):
        i,j=np.mgrid[round(10*left):round(10*right)+1,round(10*rear):round(10*front)+1]
        ix=(i-o[0],j-o[1])
        return np.max(base[ix])+5.5, np.min(roof[ix])+5.5-HEIGHT
    for panel in PANELS:
        z,h=verify(*panel)
        print(panel,round(z,2),round(h,2))
        assert z<=HEIGHT and h>=2.2
    for _,prop,x,y,yaw in STATIONS:
        t=_tris('Meshes/'+model(prop)).reshape(-1,3)
        dx,dy=np.max(abs(t[:,:2]),axis=0)
        worker=x-np.sign(yaw)*(dy+.38)
        for cx,w,d in ((x,dy,dx),(worker,.32,.32)):
            box=(cx-w,cx+w,y-d,y+d)
            z,h=verify(*box)
            print(prop,np.round(box,2),round(z,2),round(h,2))
            assert z<=HEIGHT and h>=2.2
            for a in np.linspace(cx-w,cx+w,32):
                for b in np.linspace(y-d,y+d,32):
                    assert any(l<=a<=r and p<=b<=q for l,r,p,q in PANELS),(a,b)
if __name__=='__main__':
    check()

def reserve_cabin(pieces):
    """Subtract the standing volume above each plank from intersecting hulls."""
    import numpy as np
    from scipy.spatial import ConvexHull
    def split(v,axis,value,sign):
        dist=(v[:,axis]-value)*sign
        if dist.min()>=-1e-6: return v,None
        if dist.max()<=1e-6: return None,v
        faces=ConvexHull(v).simplices
        a,b=faces.ravel(),np.roll(faces,1,axis=1).ravel()
        crosses=(dist[a]<0)&(dist[b]>0)
        a,b=a[crosses],b[crosses]
        mid=v[a]+(v[b]-v[a])*(dist[a]/(dist[a]-dist[b]))[:,None]
        def part(mask):
            u=np.unique(np.vstack((v[mask],mid)).round(7),axis=0)
            if len(u)<4 or np.linalg.matrix_rank(u-u[0],tol=1e-6)<3: return None
            h=ConvexHull(u)
            return u[h.vertices] if h.volume>1e-6 else None
        return part(dist>=0),part(dist<=0)
    for left,right,rear,front in PANELS:
        new=[]
        for v in pieces:
            if any(v[:,k].max()<=lo or v[:,k].min()>=hi for k,(lo,hi) in
                   enumerate(((left,right),(rear,front),(HEIGHT,HEIGHT+2.22)))):
                new.append(v)
                continue
            # Cut bottom and top first so contiguous roof pieces stay whole.
            for k,limit,side in [(2,HEIGHT,1),(2,HEIGHT+2.22,-1),
                                 (1,rear,1),(1,front,-1),(0,left,1),(0,right,-1)]:
                v,outside=split(v,k,limit,side)
                if outside is not None: new.append(outside)
                if v is None: break
        pieces=new
    return pieces
