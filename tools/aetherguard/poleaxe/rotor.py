"""Procedural maple-key wings. Local +Y is radial, -X the leading edge."""
import numpy as np
import trimesh as tm
import struct

def foil(start=0.,end=1.,front=0.,back=1.,depth=0.,thick=1.):
    # Elliptical seed, swept outer paddle and feathered tip. The leading
    # edge is higher for positive yaw. Twist washes out toward the tip.
    verts=[]
    faces=[]
    for i,t in enumerate(np.linspace(start,end,49)):
        chord=.044+.26*np.sin(np.pi*t**2)**.65+.08*np.exp(-((t-.07)/.068)**2)
        x0=-.052+.115*t**3
        theta=np.deg2rad(17-10*t)
        for s,h in [(0,0),(.10,.87),(.32,1),(.84,.4),(1,0),(.84,-.4),(.32,-1),(.10,-.87)]:
            u=front+(back-front)*s
            x=x0+u*chord
            z=depth+thick*h*(.006+.009*np.sin(np.pi*t))-np.sin(theta)*(u-.25)*chord
            verts.append([x,.045+1.65*t,z])
        if i:
            for j in range(8):
                a=8*(i-1)+j;b=8*(i-1)+(j+1)%8
                faces.extend([[a,b,b+8],[a,b+8,a+8]])
    for j in range(1,7):
        k=len(verts)-8
        faces.extend([[0,j,j+1],[k,k+j+1,k+j]])
    g=tm.Trimesh(verts,faces)
    g.fix_normals()
    assert g.is_volume
    return g

def append_rotors(m,doc,children):
    g=foil()
    v=g.vertices
    n=g.vertex_normals
    t=m.unit(np.cross(np.eye(3)[np.argmin(abs(n),axis=1)],n))
    uv=np.column_stack([v[:,0]+.5,v[:,1]*.52])
    path,bounds,indices,count=m.export_geo((v,uv,n,np.c_[t,np.full(len(v),3)]),g.faces)
    asset=m.STAGE/'Geometries'/(path+'.mesh')
    p,f=m.read_mesh(asset)
    a,b,c=p[f].transpose(1,0,2)
    assert np.linalg.norm(np.cross(b-a,c-a),axis=1).min()>0
    # Reuse the emissive GyreFlux material and its metadata, with separate
    # BSGeometry nodes for the three independently oriented instances.
    src=children[2]
    for j in range(1,4):
        i=len(doc.blocks)
        children.append(i)
        body=bytearray(doc.blocks[src][1])
        struct.pack_into('<I',body,0,len(doc.strings))
        doc.strings.append('GyreRotor'+str(j))
        struct.pack_into('<I',body,8,i+2)
        assert struct.unpack_from('<f',body,68)[0]==1.
        struct.pack_into('<f',body,68,.0001)
        struct.pack_into('<10f',body,76,*bounds)
        struct.pack_into('<I',body,120,i+1)
        struct.pack_into('<II',body,129,indices,count)
        body[145:186]=path.encode()
        doc.blocks.extend([(doc.blocks[src][0],body),*doc.blocks[src+1:src+3]])
    return asset

