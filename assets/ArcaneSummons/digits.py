"""Append digit chains to the integrated Flux rig and preserve existing bone indices."""
from pathlib import Path
import os,sys,json,struct,math
os.environ['OPENBLAS_NUM_THREADS']='1'
D=Path(__file__).resolve().parent
sys.path.insert(0,str(D.parents[1]/'tools'))
from summon_gaits import api,rig_frames,ba,main,nodes,NifFile,Node,IDENTITY_NODE,root,np,R,gait,fk
src=root/'Build/FluxMotion'
out=src/'Digits'
out.mkdir(exist_ok=True)
base='meshes\\actors\\fluxstonegolem\\'
bank={k.lower():v for k,v in ba.read(root/'Data'/main) if k.lower().startswith(base)}
sk=base+'characterassets\\skeleton.'
rig=out/'skeleton.rig'
old=src/'skeleton.rig'
assert bank[sk+'rig']==old.read_bytes()
names,parents,bind,rest=rig_frames(api,old)
assert len(names)==20
ptr=api._LoadSFBGSSkeletonRigFromFileC(str(old),False)
msg=api._CreateStringContainerC()
nif=NifFile(bank[sk+'nif'])
ids,_,world=nodes(nif)
digits=[]
weights={}
T=np.diag([-1.,-1.,1.])
for s,side in [(-1,'R_'),(1,'L_')]:
    hand=side+'Hand'
    h=names.index(hand)
    wrist=rest[h][:3,3]
    axis=wrist-rest[names.index(side+'Forearm')][:3,3]
    axis/=np.linalg.norm(axis)
    x=np.array([float(s),0,0]);x-=axis*(x@axis);x/=np.linalg.norm(x)
    F=R.from_rotvec(-s*.42*axis).as_matrix()@np.column_stack((x,np.cross(axis,x)*s,axis))
    H=rest[h][:3,:3]
    assert np.allclose(world(ids[hand])[:3,:3],T@H,atol=1e-5)
    rows=[{hand:1.} for _ in range(210)]
    for j,(label,a,b) in enumerate([
        ('Index',[-.114,.042,.207],[-.113,-.055,.222]),
        ('Middle',[-.034,.05,.213],[-.034,-.047,.228]),
        ('Ring',[.045,.043,.202],[.045,-.054,.217]),
        ('Little',[.116,.027,.178],[.115,-.07,.193]),
        ('Thumb',[-.10,-.029,.065],[-.112,-.127,.153])]):
        p=hand
        origin=np.zeros(3)
        for part,point in enumerate([a,b]):
            name=side+label+str(part+1)
            idx=len(names)
            local=H.T@F@(point-origin)
            api._AddBoneToSkeletonRigC(ptr,0,0,0,1,*local,name.encode(),names.index(p),True,msg)
            assert api._GetSkeletonRigBoneCountC(ptr)==idx+1
            names.append(name)
            mid=bytearray(IDENTITY_NODE);struct.pack_into('<3f',mid,8,*local)
            node=Node(struct.pack('<i',nif.string(name)),[],bytes(mid),-1,[])
            host=Node.parse(nif.blocks[ids[p]][1])
            ids[name]=len(nif.blocks);host.children.append(ids[name])
            nif.blocks[ids[p]]=('NiNode',host.encode());nif.blocks.append(('NiNode',node.encode()))
            if j<4:
                rv=[-s*[55,50,44,39][j],s*[-5,-1,3,7][j],0] if part==0 else [-s*45,0,0]
            else:rv=[s*12,-s*22,-s*23] if part==0 else [0,-s*17,-s*30]
            digits.append((name,H.T@F@np.radians(rv),j,s))
            p=name;origin=np.array(point)
        rings=[0,0,.1,.48,.87,1,1.12,1.5,1.88,2,2,2,2] if j<4 else [0,.18,.65,.96,1.1,1.45,1.88,2,2,2,2]
        for t in rings:
            rows.extend([{k:v for k,v in zip([hand,side+label+'1',side+label+'2'],[max(0,1-t),1-abs(1-t),max(0,t-1)]) if v>0}]*(12 if j<4 else 14))
    weights[hand]=rows
for i in range(20,40):
    api._SetMirrorIndexC(api._GetSkeletonBoneC(ptr,i,False),i+10 if i<30 else i-10)
assert api._SaveSkeletonRigToSFBGSFormatDirectC(ptr,str(rig),msg),api._GetStringFromContainerC(msg)
frames=rig_frames(api,rig)
assert frames[0]==names and frames[1][:20]==parents and np.allclose(frames[2][:20],bind,atol=1e-6)
raw=nif.encode()
check,par,w=nodes(NifFile(raw))
for i,k in enumerate(names[20:],20):
    assert par[check[k]]==check[names[frames[1][i]]]
    assert np.allclose(w(check[k])[:3],T@frames[3][i][:3],atol=1e-5)
(out/'skeleton.nif').write_bytes(raw)
for model in ['FluxClayGolem','FluxIronGolem','FluxStoneGolem']:
    data=json.loads((src/(model+'.json')).read_text())
    for hand,rows in weights.items():
        indices=[i for i,row in enumerate(data[3]) if hand in row]
        assert len(indices)==len(rows)
        for i,row in zip(indices,rows):data[3][i]=row
    (out/(model+'.json')).write_text(json.dumps(data))
print('Rig and skins ready',flush=True)
spec=json.loads((src/'verification.json').read_text())
sampled={p.stem for p in src.glob('*.npz')}
report={}
oldframes=rig_frames(api,old)
def ease(x):
    t=np.clip(x,0,1)
    return t*t*(3-2*t)
def grip(k,j,s,n):
    meta=spec.get(k,{})
    mode=meta.get('motion','')
    h=meta.get('impact')
    f=np.arange(n+1)
    phase=2*np.pi*f/max(n,1)
    pulse=np.sin(phase+.3*j+s*1.4)
    if mode in ('Attack','Swipe','Slam'):
        h=h or n*.36
        delay=[.65,.3,0,-.3,1.6][j]
        close=ease((f-delay)/max(1,h-5))
        release=ease((f-h-3+delay)/max(1,n-h-7))
        return .52*(1-close+release)
    if mode=='Cast':return .52+.45*np.sin(phase/2)**2
    if mode in ('Walk','Back','Jog','Run'):return (.66 if mode in ('Walk','Back') else .41)+.095*pulse
    if mode in ('Idle','Look'):return .78+.06*pulse
    if mode in ('Hit','RecoilL','RecoilR','Stagger'):return .52+.33*np.sin(phase/2)**2
    return .52+.035*pulse
for path in sorted((k for k in bank if k.endswith('.af')),key=lambda k:Path(k).stem not in sampled):
    k=Path(path).stem
    tmp=out/(k+'.af')
    tmp.write_bytes(bank[path])
    title,tr,n=gait.read_clip(api,old,tmp)
    original=fk(oldframes,tr,n)
    for i,(name,vec,j,s) in enumerate(digits,20):
        qs=R.from_rotvec(grip(k,j,s,n)[:,None]*vec).as_quat()
        tr.append((name.encode(),i,dict(Scalar=[(0,(1.,))],Translation=[(0,(0.,0.,0.))],Rotation=list(enumerate(qs)))))
    dst=out/path
    dst.parent.mkdir(parents=True,exist_ok=True)
    gait.write_clip(api,rig,dst,title,tr,n)
    t,tr2,last=gait.read_clip(api,rig,dst)
    m=fk(frames,tr2,last)
    err=np.max(abs(m[:20]-original))
    assert last==n and title==t and err<.0001 and np.isfinite(m).all(),(k,err,title,t,last,n)
    if k in sampled:
        M=m.copy()
        M[:,:,:3,3]-=M[1,:,:3,3].copy()
        C=np.diag([-1.,-1.,1.,1.])
        skin=(C@M@np.linalg.inv(frames[3])[:,None]@C).transpose(1,0,2,3)
        np.savez(out/(k+'.npz'),names=names,new=skin)
    report[k]=dict(frames=n+1,max_error=float(err))
    if len(report)%10==0:print(len(report),k,flush=True)
assert len(report)==102
(out/'qa.json').write_text(json.dumps(report,indent=2))

