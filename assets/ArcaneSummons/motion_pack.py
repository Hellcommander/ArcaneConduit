from pathlib import Path
import sys,os,json
os.environ['OPENBLAS_NUM_THREADS']='1'
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxMotion'
out.mkdir(exist_ok=True)
sys.path.insert(0,str(root/'ArcaneConduit/tools'))
from summon_gaits import ba,api,gait,fk,rig_frames,main,np,R,sample
import subprocess,zipfile,xml.etree.ElementTree as ET
base=Path(sys.argv[1]) if len(sys.argv)>1 else root/'Build/FluxFliers/FluxFliers-MO2.zip'
with zipfile.ZipFile(base) as z:(out/'input.ba2').write_bytes(z.read(main))
bank=dict(ba.read(out/'input.ba2'))
clips={Path(k).stem.lower():k for k in bank if k.lower().endswith('.af') and 'fluxstonegolem' in k.lower()}
rig=out/'skeleton.rig'
rig.write_bytes(next(v for k,v in bank.items() if 'fluxstonegolem' in k.lower() and k.endswith('.rig')))
frames=rig_frames(api,rig)
names,parents,bind,rest=frames
def select(k):
    basic=dict(idle='Idle',ready_idle='Ready',relaxed_idle='Idle',walkforward='Walk',walkbackward='Back',jogforward='Jog',runforward='Run')
    if k in basic:return basic[k]
    if k.startswith('relaxed_idle_flavor'):return 'Look'
    if k.startswith('melee'):
        if 'power' in k:return 'Slam'
        return 'Swipe' if 'left' in k or k.endswith('02') else 'Attack'
    if k.startswith('firesingle'):return 'Cast'
    if k.startswith(('stagger','critical')):
        if 'left' in k:return 'RecoilL'
        if 'right' in k:return 'RecoilR'
        return 'Stagger' if 'large' in k or 'medium' in k else 'Hit'
    if k.startswith(('ready_turninplace','relaxed_turninplace')):
        return ('Left' if 'left' in k else 'Right')+('180' if '180' in k else '30' if '30' in k else '')
spec={}
original={}
for k,path in clips.items():
    key=select(k)
    if not key:continue
    p=out/(k+'.af')
    p.write_bytes(bank[path])
    original[k]=gait.read_clip(api,rig,p)
    title,tr,n=original[k]
    ev={a.findtext('name'):int(a.findtext('frame')) for a in ET.fromstring(bank[path+'x']).iter('event')}
    h=ev.get('HitFrame',ev.get('WeaponFire'))
    heading=np.unwrap(R.from_quat([sample(tr[1][2]['Rotation'],f,True) for f in range(n+1)]).as_euler('xyz')[:,2])*180/np.pi
    spec[k]=[key,n,h,heading.tolist()]
(out/'spec.json').write_text(json.dumps(spec))
subprocess.run([os.environ.get('BLENDER','D:/tools/Blender Foundation/Blender 5.0/blender.exe'),'-b','--factory-startup','-t','12','--python-exit-code','1','-P',str(D/'sample_motion.py')],check=True)

poses=json.loads((out/'poses.json').read_text())
data=out/'Data'
report={}
for k,(key,n,h,yaw) in spec.items():
    title,tr,_=original[k]
    path=clips[k]
    dst=data/path
    dst.parent.mkdir(exist_ok=True,parents=True)
    initial=fk(frames,tr,n)
    for i,(bone,idx,ch) in enumerate(tr):
        name=bone.decode()
        if name not in poses[k][0][1]:continue
        B=rest[i][:3,:3]
        qs=R.from_matrix(B.T@R.from_quat([r[name] for p,r,offsets in poses[k]]).as_matrix()@B).as_quat()
        for j in range(1,len(qs)):
            if qs[j]@qs[j-1]<0:qs[j]*=-1
        ch['Rotation']=list(enumerate(qs))
        ch['Translation']=[(f,B.T@p if name=='Pelvis' else B.T@offsets.get(name,(0.,0.,0.))) for f,(p,r,offsets) in enumerate(poses[k])]
    gait.write_clip(api,rig,dst,title,tr,n)
    title2,tr2,n2=gait.read_clip(api,rig,dst)
    m=fk(frames,tr2,n2)
    assert title2==title and n2==n and np.isfinite(m).all()
    assert np.allclose(m[:5],initial[:5],atol=.00001),k
    qa=dict(motion=key,frames=n+1,impact=h)
    if key in ('Walk','Back','Jog','Run'):
        assert np.allclose(m[:,0,:3,:3],m[:,-1,:3,:3],atol=.0001)
        # Engine extracts root travel. Its +Y becomes -Y in author space.
        def slip(world):
            errors=[]
            for side,phase in [('L',.25),('R',.75)]:
                i=names.index(side+'_Foot')
                tip=np.array([.352 if side=='L' else -.352,-.55,0.,1.])
                pt=(world[i]@np.linalg.inv(rest[i])@tip)[:,:3]-2*world[1,:,:3,3]
                for f in range(n):
                    if (f/n-phase)%1<.5-1/n+.00001:errors.append(np.linalg.norm(pt[f+1]-pt[f]))
            return round(1000*max(errors),4)
        qa.update(old_peak_mm=slip(initial),peak_mm=slip(m))
        print(k,qa,flush=True)
        assert qa['peak_mm']<1.0
    if k in ['walkforward','walkbackward','jogforward','runforward','idle','ready_idle','meleeattack_claw01','meleeattackpower_claw01','staggerleft','ready_turninplace_left90']:
        T=np.diag([-1.,-1.,1.,1.])
        def skin(world):
            world=world.copy()
            world[:,:,:3,3]-=world[1,:,:3,3].copy()
            return (T@world@np.linalg.inv(rest)[:,None]@T).transpose(1,0,2,3)
        np.savez(out/(k+'.npz'),names=names,old=skin(initial),new=skin(m))
    report[k]=qa
(out/'verification.json').write_text(json.dumps(report,indent=2))
print('Verified',len(report))

