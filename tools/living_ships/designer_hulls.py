"""Export low-detail preview sections and the six bind-pose attachment frames."""
import json
from pathlib import Path
import numpy as np
from growth import bodies, surface, nc, ACTOR_FRAME, node_world

families = ['Ceratotitan','Biometal Dragon','Horn Ram','Horn Scythe','Leviathan',
            'Space Manta','Manta Guardian','Manta Rift','Manta Scout','Space Shark','Space Whale']
keys = ('Port','Starboard','Dorsal','Ventral','Aft','Fore')
out = Path(__file__).resolve().parents[2]/'UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/designer/hulls.js'

def docking_targets():
    """Measure reference docker envelopes from local Starfield meshes, in metres."""
    import re
    import struct
    import zlib
    from contextlib import ExitStack
    from types import SimpleNamespace
    data = Path(__file__).resolve().parents[3]/'Data'
    with ExitStack() as stack:
        files = {}
        for suffix in ('01','02','Patch'):
            stream = stack.enter_context((data/f'Starfield - Meshes{suffix}.ba2').open('rb'))
            magic, version, kind, count, offset = struct.unpack('<4sI4sIQ', stream.read(24))
            assert (magic,version,kind)==(b'BTDX',2,b'GNRL')
            stream.seek(offset)
            for i in range(count):
                size, = struct.unpack('<H', stream.read(2))
                name = stream.read(size).lower()
                if name.endswith(b'.mesh') or b'smod_docker_' in name:
                    files[name] = stream,32+i*36
        def asset(name):
            stream,at = files[name]
            stream.seek(at+16)
            offset,packed,raw = struct.unpack('<QII',stream.read(16))
            stream.seek(offset)
            buf = stream.read(packed or raw)
            return zlib.decompress(buf) if packed else buf

        profiles = {}
        for label,model in [('Deimos 110DP','deimos_110dp_top'),('Stroud Connect-Pro','stroud_connect-pro_top'),
                            ('HopeTech Hope-11','hope_hope-11_fore')]:
            nif = nc.NifFile(asset(f'meshes/ships/modules/docker/smod/smod_docker_{model}.nif'.encode()))
            shapes = []
            for kind,block in nif.blocks:
                if kind != 'BSGeometry':
                    continue
                # These modules have a single identity root and direct shape children.
                at = 16+4*struct.unpack_from('<I',block,4)[0]
                xf = np.array(struct.unpack_from('<13f',block,at))
                key = re.search(rb'[0-9a-f]{20}\\[0-9a-f]{20}', block)[0].replace(b'\\',b'/')
                buf = asset(b'geometries/'+key+b'.mesh')
                vertices,tri = nc.read_mesh(SimpleNamespace(read_bytes=lambda:buf))
                shapes.append((vertices@xf[3:12].reshape(3,3).T*xf[12]+xf[:3])[tri])
            # Target looks toward the approach. Convert fore and top to +Z depth.
            t = np.concatenate(shapes)
            if model.endswith('fore'):
                t = t[:,:,[0,2,1]]
            else:
                t[:,:,1] *= -1
            t[:,:,2] = t[:,:,2].max()-t[:,:,2]
            depth = float(t[:,:,2].max())
            assert 0.5 < depth < 10
            slabs = []
            for low,high in zip(np.linspace(0,depth,7),np.linspace(0,depth,7)[1:]):
                faces = t[(t[:,:,2].min(1)<=high)&(t[:,:,2].max(1)>=low)]
                lo,hi = faces.min((0,1)),faces.max((0,1))
                lo[2],hi[2] = low,high
                slabs.append([((lo+hi)/2).round(4).tolist(),((hi-lo)/2).round(4).tolist()])
            profiles[label] = slabs
    return profiles

def preview(file):
    w=node_world(nc.NifFile(file.read_bytes()))
    frames=[]
    for key in keys:
        _,point,rot=w['Growth_'+key]
        frames.append([(ACTOR_FRAME@point).round(4).tolist(),(ACTOR_FRAME@rot).T.round(5).tolist()])
    # Compact silhouette mesh. Average vertices inside each grid cell to
    # preserve horns, limbs and wing gaps that convex cross sections hide.
    actor=file.parents[1]
    mesh=actor/'Mesh'/(actor.name+'_Body')/(actor.name+'_Body.nif')
    v=nc.nif_triangles(nc.NifFile(mesh.read_bytes()),render=True)[0].reshape(-1,3)@ACTOR_FRAME.T
    grid=np.linalg.norm(np.ptp(v,axis=0))/30
    cells=np.rint(v/grid).astype(np.int64)
    code=cells@np.array([1,256,65536])
    _,idx=np.unique(code,return_inverse=True)
    idx=idx.ravel()
    vertices=np.stack([np.bincount(idx,col)/np.bincount(idx) for col in v.T],axis=1)
    faces=np.sort(idx.reshape(-1,3),axis=1)
    faces=np.unique(faces[np.all(np.diff(faces)>0,axis=1)],axis=0)
    assert len(faces)>40
    _,port,rotation=w['Mount_DockingPort']
    dock=[(ACTOR_FRAME@port).round(4).tolist(),(ACTOR_FRAME@rotation).T.round(5).tolist()]
    return dict(dock=dock,frames=frames,vertices=vertices.round(3).tolist(),faces=faces.tolist())

if __name__=='__main__':
    data={}
    for file in bodies():
        name=file.parents[1].name[6:]
        label=next(f for f in families if f.replace(' ','').endswith(name))
        data[label]=preview(file)
    assert set(data)==set(families)
    out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text('window.dockingTargets='+json.dumps(docking_targets(),separators=(',',':'))+';\nwindow.hulls='+json.dumps(data,separators=(',',':'))+';\n',encoding='utf8')
    print(len(data),'hulls,',sum(len(d['frames']) for d in data.values()),'attachment frames')
