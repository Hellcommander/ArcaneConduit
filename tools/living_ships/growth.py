"""Fit living tissue anchors to staged hulls. Run after hull and skeleton exports."""
import argparse
import struct
import numpy as np
from scipy.spatial.transform import Rotation
from shark_body_collision import nc, SKELETON, BODY, ACTOR_FRAME, first_hits, node_world

STAGE = nc.sfpaths.STAGE
ART = STAGE/'Meshes/ArcaneConduit'
NAMES = ('Port','Starboard','Dorsal','Ventral','Fore','Aft')
AXES = np.array([[-1,0,0],[1,0,0],[0,0,1],[0,0,-1],[0,1,0],[0,-1,0]],float)
SKINS = ('ceiling_vein','wall_rib','gill_pad')

def anchors(tris):
    # Cast from outside, never from the hollow. Try neighbouring rays on curved hulls.
    v = tris.reshape(-1,3)
    centre = np.median(v,axis=0)
    span = np.ptp(v,axis=0)
    reach = np.linalg.norm(span)+1
    for name,d in zip(NAMES,AXES):
        side = np.cross(d,[0,0,1] if not d[2] else [0,1,0])
        up = np.cross(side,d)
        for offset in (0,.05,-.05,.12,-.12,.23,-.23):
            origin = centre + d*reach + up*span*offset
            distance = first_hits(tris,origin[None],-d[None])[0]
            if np.isfinite(distance):
                yield 'Growth_'+name, origin-d*distance, np.column_stack((side,d,up))
                break
        else:
            # Split tails and open rings can miss every central ray.
            centres=tris.mean(axis=1)
            normal=np.cross(tris[:,1]-tris[:,0],tris[:,2]-tris[:,0])
            viable=centres[np.abs(normal@d)>1e-7]
            delta=viable-centre
            nearest=np.argmin(np.square(delta@side)+np.square(delta@up))
            origin=viable[nearest]+d*reach
            distance=first_hits(tris,origin[None],-d[None])[0]
            assert np.isfinite(distance), name
            yield 'Growth_'+name, origin-d*distance, np.column_stack((side,d,up))

def sized(name):
    return struct.pack('<I',len(name))+name.encode('ascii')

def fit(raw,tris,animated=False):
    n=nc.NifFile(raw)
    world=node_world(n)
    root=nc.Node.parse(n.blocks[0][1])
    cp=next((i for i in root.extra if n.blocks[i][0]=='BSConnectPoint::Parents'),None)
    if cp is None:
        cp=len(n.blocks)
        n.blocks.append(('BSConnectPoint::Parents',bytearray(struct.pack('<II',n.string('CPA'),0))))
        root.extra.append(cp)
        n.blocks[0]=(n.blocks[0][0],root.encode())
    data=bytearray(n.blocks[cp][1])
    count=struct.unpack_from('<I',data,4)[0]
    cursor=8
    kept=bytearray(data[:8])
    total=0
    for _ in range(count):
        start=cursor
        for _ in range(2):
            length=struct.unpack_from('<I',data,cursor)[0]
            cursor+=4
            label=data[cursor:cursor+length]
            cursor+=length
        cursor+=32
        if not label.startswith(b'P-Growth_'):
            kept+=data[start:cursor]
            total+=1
    assert cursor==len(data)
    targets={}
    for label,pos,rot in anchors(tris):
        parent=''
        if animated:
            pos,rot=ACTOR_FRAME@pos,ACTOR_FRAME@rot
            parent=min((k for k in world if k.startswith('Core_')),key=lambda k:np.linalg.norm(world[k][1]-pos))
        targets[label]=(pos,rot)
        pi,pt,pr=world[parent] if animated else (0,np.zeros(3),np.eye(3))
        local=pr.T@(pos-pt)
        basis=pr.T@rot
        q=Rotation.from_matrix(basis).as_quat()
        kept+=sized(parent)+sized('P-'+label)+struct.pack('<8f',q[3],*q[:3],*local,1.)
        total+=1
        if label in world:
            idx=world[label][0]
            for j,(k,b) in enumerate(n.blocks):
                if k=='NiNode' and idx in nc.Node.parse(b).children:
                    old=nc.Node.parse(b)
                    old.children.remove(idx)
                    n.blocks[j]=(k,old.encode())
            node=nc.Node.parse(n.blocks[idx][1])
        else:
            keep=len(n.blocks)
            n.blocks.append(('NiStringExtraData',bytearray(struct.pack('<II',n.string('sgoKeep'),n.string('sgoKeep')))))
            idx=len(n.blocks)
            body=struct.pack('<IIi',n.string(label),1,keep)+nc.IDENTITY_NODE[:60]+struct.pack('<iI',-1,0)
            node=nc.Node.parse(bytearray(body))
            n.blocks.append(('NiNode',bytearray(body)))
        node.middle=struct.pack('<iI3f9ff',-1,14,*local,*basis.flatten(),1.)
        n.blocks[idx]=('NiNode',node.encode())
        owner=nc.Node.parse(n.blocks[pi][1])
        owner.children.append(idx)
        n.blocks[pi]=('NiNode',owner.encode())
    struct.pack_into('<I',kept,4,total)
    n.blocks[cp]=('BSConnectPoint::Parents',kept)
    result=n.encode()
    read=nc.NifFile(result)
    actual=node_world(read)
    for name,(pos,rot) in targets.items():
        assert np.allclose(actual[name][1],pos,atol=.0001)
        assert np.allclose(actual[name][2],rot,atol=.0001)
    for k,b in nc.NifFile(raw).blocks:
        if k.startswith('bhk') or k=='BSGeometry':
            assert (k,b) in read.blocks
    return result

def tissue(name):
    # These three source props have all collision-only nodes appended after the art.
    n=nc.NifFile((ART/'Interiors'/f'int_scSpaceShark_{name}.nif').read_bytes())
    root=nc.Node.parse(n.blocks[0][1])
    assert [k for k,b in n.blocks[:8]]==['NiNode','BSGeometry','BSGeometry','BSXFlags','BSLightingShaderProperty','NiIntegerExtraData','BSLightingShaderProperty','NiIntegerExtraData']
    assert all(k in ('NiNode','bhkNPCollisionObject','bhkPhysicsSystem') for k,b in n.blocks[8:])
    # Reuse the render geometry only. Each branch has its own shader and
    # material extra data. Span one 8 m module pitch with overlapping ends.
    src=n.blocks
    art=src[2][1]
    assert struct.unpack_from('<II',art,4)==(1,7)
    assert struct.unpack_from('<iii',art,116)==(-1,6,-1)
    assert root.extra==[3] and root.collision==-1
    b=bytearray(n.blocks[3][1])
    struct.pack_into('<I',b,4,struct.unpack_from('<I',b,4)[0]&~nc.BSX_HAVOK)
    n.blocks=[src[0],('BSXFlags',b)]
    root.children=[]
    root.extra=[1]
    run=name=='ceiling_vein'
    for j,y in enumerate((-2.66,0.,2.66) if run else (0.,)):
        idx=len(n.blocks)
        g=bytearray(art)
        struct.pack_into('<III',g,0,n.string('Growth_'+name+str(j)),1,idx+2)
        struct.pack_into('<I',g,120,idx+1)
        struct.pack_into('<f',g,24,y)
        struct.pack_into('<f',g,68,1.15 if run else 1.)
        n.blocks.extend([('BSGeometry',g),src[6],src[7]])
        root.children.append(idx)
    n.blocks[0]=('NiNode',root.encode())
    result=n.encode()
    check=nc.NifFile(result)
    assert not any(k.startswith('bhk') for k,b in check.blocks)
    verts=nc.nif_triangles(check,render=True)[0].reshape(-1,3)
    if run:
        start=-4.
        for i in root.children:
            body=check.blocks[i][1]
            y=struct.unpack_from('<f',body,24)[0]
            scale=struct.unpack_from('<f',body,68)[0]
            assert y+scale*verts[:,1].min()<=start
            start=y+scale*verts[:,1].max()
        assert start>=4.
    return result

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--stage',action='store_true')
    args=ap.parse_args()
    pending={}
    for path in sorted(ART.glob('hull_*.nif'))+[STAGE/SKELETON]:
        actor=path==STAGE/SKELETON
        n=nc.NifFile((STAGE/BODY if actor else path).read_bytes())
        if actor:
            n.blocks=[(k,b) for k,b in n.blocks if k!='BSGeometry' or n.strings[struct.unpack_from('<i',b)[0]] in ('View_Front','LivingShark_Body')]
        tri=nc.nif_triangles(n,render=True)[0]
        if actor:
            tri=tri@ACTOR_FRAME.T
        pending[path]=fit(path.read_bytes(),tri,actor)
        assert fit(pending[path],tri,actor)==pending[path],path
    print(len(pending),'meshes,',len(pending)*6,'growth anchors')
    for name in SKINS:
        pending[ART/'LivingShips'/f'Growth_{name}.nif']=tissue(name)
    changed=0
    for path,data in pending.items():
        if not path.exists() or path.read_bytes()!=data:
            changed+=1
            if args.stage:
                path.write_bytes(data)
    print(changed,'staged' if args.stage else 'would change')
if __name__=='__main__':
    main()
