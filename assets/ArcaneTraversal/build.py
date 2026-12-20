"""Build the Flux biped locomotion test package against the integrated MO2 zip."""
from pathlib import Path
import os, sys, json, zipfile, re, math
import xml.etree.ElementTree as ET
os.environ['OPENBLAS_NUM_THREADS']='1'
os.environ['OMP_NUM_THREADS']='1'
from actions import action
import numpy as np
from scipy.spatial.transform import Rotation as R
from math import pi, sin, cos, sqrt
D=Path(__file__).resolve().parent
root=D.parents[2]
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools'),str(root/'SFMAG/tools/blender')]
import anim_textdata as at, anim_offsets_gen as off, ba2_pack as ba, kitten_gaits as g
from _robo_kitten_walk import rig_frames,rotation,aim
w=root/'Build/FluxTraversal'
w.mkdir(parents=True,exist_ok=True)
source=root/'Build/FluxSummons/FluxSummons-MO2.zip'
main='FluxSummons - Main.ba2'
with zipfile.ZipFile(source) as z:
    original={k:z.read(k) for k in z.namelist()}
archive=w/main
archive.write_bytes(original[main])
files=dict(ba.read(archive))
key,=[k for k in files if 'animationoffsets' in k.lower()]
tab=off.parse(files[key])
byname={Path(r['path']).name.lower():r for r in tab['records']}
api=off.api()
rig=w/'summon.rig'
rig.write_bytes(next(v for k,v in files.items() if k.lower().endswith('skeleton.rig')))
names,parents,bind,rest=rig_frames(api,rig)
# The rig converter omits the NIF scene root orientation. Resolve joint
# axes in skinned model space. Keep graph Root travel in controller space.
import nif_collision as nc, struct
skeleton=nc.NifFile(next(v for k,v in files.items() if k.lower().endswith('skeleton.nif')))
kind,node=skeleton.blocks[0]
index,extras=struct.unpack_from('<II',node)
assert kind=='NiNode' and skeleton.strings[index]==names[0]
scene=np.eye(4)
scene[:3,:3]=np.frombuffer(node,'<f4',9,28+4*extras).reshape(3,3)
assert np.allclose(scene,np.diag([-1,-1,1,1]),atol=1e-5)
# Apply the orientation below Root so its translation is not inverted.
ci=names.index('COM')
assert names[parents[ci]]=='Root'
bind[ci]=scene@bind[ci]
rest=[m if i<ci else scene@m for i,m in enumerate(rest)]
P={n:m[:3,3] for n,m in zip(names,rest)}
B={n:m[:3,:3] for n,m in zip(names,rest)}
base='meshes/actors/quadrupedc/'
arc=at.sfpaths.DATA/at.VANILLA
refs={n[1][len(base):]:n for n in at.ba2.iter_names(arc,(base,))}
def read_ref(k):
    n=refs[k]
    return at.ba2.extract_one(arc,n[2],n[3],n[4])
donor=w/'reference.rig'
donor.write_bytes(read_ref('characterassets/skeleton.rig'))
loops={'walkforward':(24,1.06),'walkbackward':(24,-.9),'runforward':(15,1.44),'jogforward':(20,1.38)}
def smooth(t):
    t=np.clip(t,0.,1.)
    return t*t*(3-2*t)
def angles(x=0,y=0,z=0):
    return R.from_euler('xyz',[x,y,z],degrees=True).as_matrix()
def unit(a):return a/np.linalg.norm(a)
def ik(side,offset,foot):
    a,b,c=[P[side+'_'+k] for k in ('Thigh','Shin','Foot')]
    delta=c+foot-a-offset
    dist=np.linalg.norm(delta)
    axis=unit(delta)
    pole=np.array([.14*np.sign(a[0]),1,0])
    across=unit(pole-axis*pole.dot(axis))
    l1,l2=np.linalg.norm(b-a),np.linalg.norm(c-b)
    assert abs(l1-l2)<dist<l1+l2,(side,dist,offset,foot)
    along=(l1*l1-l2*l2+dist*dist)/(2*dist)
    knee=axis*along+across*sqrt(l1*l1-along*along)
    upper=aim(b-a,knee)
    lower=aim(c-b,delta-knee)
    return upper,upper.T@lower,lower.T
def gait(t,side,length):
    p=(t-(.25 if side=='L' else .75))%1
    swing=max(0,2*p-1)
    return np.array([0,length*(.25-p+smooth(swing)),(.135 if abs(length)<1.2 else .20)*sin(pi*swing)**2])
def movement(k,f,n,path,events,yaws):
    u=f/n
    sign=-1 if 'left' in k else 1
    jump=k.startswith('jump')
    roll=0
    lift=0
    crouch=0
    spread=0
    feet={}
    phase=u
    foot_yaw={'L':0,'R':0}
    if yaws is not None:
        # Use cumulative heading and travel, so a held pose doesn't march in place.
        theta,metric=yaws
        total=metric[-1]
        steps=max(2,int(np.ceil(total/.48)))
        beat=steps*metric[f]/total
        phase=beat/2
        crouch=.15 if k.startswith('bleedout') else 0.
        for s in 'LR':
            lead=(s=='L')==('left' in k)
            a=math.floor((beat-(0 if lead else 1))/2)*2+(0 if lead else 1)
            v=np.clip(beat-a,0,1)
            pivot=P[s+'_Foot']
            def anchor(b):
                t=np.clip(b,0,steps)*total/steps
                yaw=np.interp(t,metric,theta)
                pos=np.array([np.interp(t,metric,col) for col in path.T])
                return pos+angles(z=yaw)@pivot,yaw
            x,h=anchor(0 if a<=0 else steps if a>=steps else a-.5)
            y,j=anchor(0 if a<0 else steps if a+2>=steps else a+1.5)
            weight=smooth(v)
            delta=angles(z=-theta[f])@(x*(1-weight)+y*weight-path[f])-pivot
            delta[2]=.135*sin(pi*v)**2
            if np.linalg.norm(delta[:2])>.35:delta[:2]=unit(delta[:2])*.35
            feet[s]=delta
            foot_yaw[s]=h*(1-weight)+j*weight-theta[f]
    elif k in loops:
        for s in 'LR':feet[s]=gait(u,s,loops[k][1])
    elif jump and 'fall' in k:
        # Match takeoff, airborne loop and the start of landing.
        phase=0
        wave=sin(pi*u)**2
        lift=.19+.035*wave
        spread=1
        for s in 'LR':feet[s]=np.array([0,(1 if s=='L' else -1)*(.14+.03*wave),.13+.04*wave])
    elif jump:
        land=k=='jumprunland'
        edge=events['JumpDown' if land else 'JumpUp'][0]
        air=1-smooth(f/edge) if land else smooth((f-edge)/(n-edge))
        lift=.19*air
        spread=air
        crouch=.13*math.exp(-((f-edge-(2 if land else -2))/2.7)**2)*(1-air)
        phase=((f-n)*(1-air) if land else f*(1-air))/15
        for s in 'LR':
            feet[s]=(1-air)*gait(phase,s,1.44)+air*np.array([0,.14 if s=='L' else -.14,.13])
    elif k.startswith('dodge') and k!='dodgeback':
        # Push off, clear both feet, then plant the leading foot first.
        peak=events['Foot'+('Left' if sign<0 else 'Right')][0]
        phase=0
        roll=sign*16*sin(pi*min(f/(peak+4),1))**2
        lift=.12*sin(pi*np.clip((f-4)/(peak-4),0,1))**2
        crouch=.11*(math.exp(-((f-3)/2.6)**2)+math.exp(-((f-peak-2)/3)**2))
        for s in 'LR':
            hit=events['Foot'+('Left' if s=='L' else 'Right')][0]
            t=np.clip((f-3)/(hit-3),0,1)
            feet[s]=np.array([sign*.08*sin(2*pi*t),0,.12*sin(pi*t)**2])
    else:
        start=k.endswith('_start')
        stop='_stop_' in k
        fast='run' in k or k.startswith('evade')
        phase=(f-(n if start or k.startswith('evade') else 0))/(15 if fast else 24)
        if 'leftfoot' in k:phase+=.5
        if k.startswith('evade'):
            roll=sign*18*sin(pi*min(f/22,1))**2
            crouch=.08*sin(pi*u)**2
        # Place each ankle in world space for stance and ease to the next plant.
        for s in 'LR':
            hits=events.get('Foot'+('Left' if s=='L' else 'Right'),[])
            anchors=[(0,gait(phase-f/24,s,1.06) if stop else np.zeros(3))]
            for h in hits:
                if 0<h<n:
                    anchors.append((h,path[min(n,h+(3 if fast else 4))]))
            end=gait(0,s,1.44 if fast else 1.06) if start or k.startswith('evade') else np.zeros(3)
            anchors.append((n,path[n]+end))
            for (a,x),(b,y) in zip(anchors,anchors[1:]):
                if a<=f<=b:
                    t=np.clip((f-a)/(b-a),0,1)
                    t=max(0,(t-.27)/.73)
                    foot=x+(y-x)*smooth(t)-path[f]
                    foot[2]+=(.17 if fast else .12)*sin(pi*t)**2
                    if start or k.startswith('evade'):
                        blend=smooth((f-n+6)/6)
                        foot=foot*(1-blend)+gait(phase,s,1.44 if fast else 1.06)*blend
                    if stop:
                        blend=smooth(f/7)
                        foot=gait(phase,s,1.06)*(1-blend)+foot*blend
                    if np.linalg.norm(foot[:2])>.36:
                        foot[:2]=unit(foot[:2])*.36
                    feet[s]=foot
                    break
    swing=sin(2*pi*phase)
    weight=1 if k in loops else sin(pi*u)**2
    if jump and 'fall' not in k:weight=1-air
    if k.endswith('_start') or k.startswith('evade'):weight=smooth(u)
    if '_stop_' in k:weight=1-smooth(u)
    if k=='walkbackward' or k=='dodgeback':swing=-swing
    stride=feet['L'][1]-feet['R'][1]
    offset=np.array([-.024*cos(2*pi*phase)*weight,0,lift-.08-crouch-.035*cos(4*pi*phase)*weight])
    # Limit pelvis height by both leg lengths. No bone scaling or ankle stretching.
    for s in 'LR':
        a,b,c=[P[s+'_'+part] for part in ('Thigh','Shin','Foot')]
        reach=np.linalg.norm(a-b)+np.linalg.norm(b-c)-.009
        v=c+feet[s]-a
        offset[2]=min(offset[2],v[2]+sqrt(reach**2-np.sum((v[:2]-offset[:2])**2)))
    rot={'Spine':angles(-7-42*crouch,roll,15*stride),'Head':angles(5+25*crouch,-.55*roll,-9*stride)}
    for s,side in [('L',-1),('R',1)]:
        for part,m in zip(('Thigh','Shin','Foot'),ik(s,offset,feet[s])):rot[s+'_'+part]=m
        rot[s+'_Arm']=angles(side*43*stride+15*spread,-side*(7+36*spread+abs(roll)),side*5*swing)
        rot[s+'_Forearm']=angles(16+14*abs(stride)+16*spread)
        rot[s+'_Hand']=angles(-5-6*spread)
        rot[s+'_Foot']=rot[s+'_Foot']@angles(z=foot_yaw[s])
    return offset,rot,feet

def run(k,member,travel):
    ref=w/'reference.af'
    ref.write_bytes(read_ref('animations/'+k+'.af'))
    base_n,tr,turn=off.root_track(donor,ref)
    afx=read_ref('animations/'+k+'.afx')
    events={}
    for ev in ET.fromstring(afx).iter('event'):
        events.setdefault(ev.findtext('name'),[]).append(int(ev.findtext('frame')))
    p=w/(k+'.af')
    p.write_bytes(files[member])
    title,tracks,old=g.read_clip(api,rig,p)
    oldroot=off.root_track(rig,p)[1]
    oldtravel=oldroot[-1][1] if oldroot else (0,0,0)
    n=base_n
    if k in loops:
        n,length=loops[k]
        path=np.array([[0,length*f/n,0] for f in range(n+1)])
        # Biped has two contacts per cycle instead of the quadruped's four.
        marks=[(0,'SyncRightFoot'),(round(.25*n),'FootLeft'),(round(.5*n),'SyncLeftFoot'),(round(.75*n),'FootRight')]
        xml=ET.fromstring(afx)
        for node in list(xml):
            if node.tag in ('events','audios'):xml.remove(node)
        evs=ET.SubElement(xml,'events')
        for f,name in marks:
            ev=ET.SubElement(evs,'event')
            for tag,val in [('frame',str(f)),('name',name),('payload','')]:ET.SubElement(ev,tag).text=val
        afx=ET.tostring(xml,short_empty_elements=False)
    else:
        path=np.zeros((n+1,3))
        if tr:
            t,v=zip(*tr)
            for axis,col in enumerate(np.array(v).T):path[:,axis]=np.interp(np.arange(n+1),t,col-col[0])*.48
    yaws=None
    theta=np.zeros(n+1)
    if 'turninplace' in k or 'departure' in k:
        times,qs=zip(*turn)
        raw=np.degrees(np.unwrap([2*math.atan2(q[2],q[3]) for q in qs]))
        target=float(re.search(r'(30|90|180)$',k)[1])*(-1 if 'right' in k else 1)
        theta=np.interp(np.arange(n+1),times,raw-raw[0])
        assert abs(abs(theta[-1])-abs(target))<3,(k,theta[-1])
        theta*=target/theta[-1]
        assert np.max(np.abs(np.diff(theta)))<32,k
        metric=np.cumsum(np.r_[0,np.linalg.norm(np.diff(path,axis=0),axis=1)+.42*abs(np.radians(np.diff(theta)))])
        yaws=(theta,metric)
    if not travel:
        if turn:
            times,qs=zip(*turn)
            raw=np.degrees(np.unwrap([2*math.atan2(q[2],q[3]) for q in qs]))
            theta=np.interp(np.arange(n+1),times,raw-raw[0])
            if 'right' in k:theta=-abs(theta)
            if 'left' in k:theta=abs(theta)
        metric=np.cumsum(np.r_[0,np.linalg.norm(np.diff(path,axis=0),axis=1)+.42*abs(np.radians(np.diff(theta)))])
        if metric[-1]>.25:yaws=(theta,metric)
        result=[action(k,f,n,path,events,yaws,movement,angles,ik,smooth,P) for f in range(n+1)]
    else:
        result=[movement(k,f,n,path,events,yaws) for f in range(n+1)]
    for name,index,ch in tracks:
        bone=name.decode()
        for kind,rows in list(ch.items()):
            if kind not in ('Translation','Rotation'):
                assert all(np.allclose(v,rows[0][1],atol=.0003) for _,v in rows)
                ch[kind]=[(f,rows[0][1]) for f in range(n+1)]
        ch['Translation']=[]
        ch['Rotation']=[]
        for f,(offset,rot,feet) in enumerate(result):
            pos=path[f] if bone=='Root' else B[bone].T@offset if bone=='Pelvis' else np.zeros(3)
            mat=B[bone].T@rot[bone]@B[bone] if bone in rot else np.eye(3)
            if bone=="Root":mat=angles(z=theta[f])
            quat=R.from_matrix(mat).as_quat()
            if f and np.dot(quat,ch['Rotation'][-1][1])<0:quat=-quat
            ch['Translation'].append((f,tuple(pos)))
            ch['Rotation'].append((f,tuple(quat)))
    g.write_clip(api,rig,p,k.encode(),tracks,n)
    _,decoded,last=g.read_clip(api,rig,p)
    assert last==n and len(decoded)==len(names)
    channels={b.decode():{t:dict(rows) for t,rows in c.items()} for b,i,c in decoded}
    ankles=[]
    for f in range(n+1):
        world=[]
        for i,bone in enumerate(names):
            ch=channels[bone]
            mat=np.eye(4)
            mat[:3,3]=ch['Translation'][f]
            mat[:3,:3]=rotation(ch['Rotation'][f])
            m=bind[i]@mat
            world.append(world[parents[i]]@m if parents[i]>=0 else m)
        assert np.max(np.abs(world[names.index('Root')][:3,3]-path[f]))<.0004,(k,f,world[names.index('Root')],path[f],channels['Root']['Translation'][f])
        assert np.max(abs(world[names.index('Root')][:3,:3]-angles(z=theta[f])))<.001,(k,f)
        pair=[]
        for s in 'LR':
            b=s+'_Foot'
            v=world[names.index(b)][:3,3]
            assert np.linalg.norm(v-(path[f]+angles(z=theta[f])@(P[b]+result[f][2][s])))<.001,(k,f,s,v)
            pair.append(v)
        ankles.append(pair)
    if k in loops or k.endswith(('fallloop','idle')) or 'flavor' in k:
        for b,ch in channels.items():
            if b!='Root':assert np.allclose(ch['Translation'][0],ch['Translation'][n],atol=.0002)
            assert abs(np.dot(ch['Rotation'][0],ch['Rotation'][n]))>.99999,(k,b)
    if k in loops:
        for j,s in enumerate('LR'):
            for f in range(n):
                phase=(f/n-(.25 if s=='L' else .75))%1
                if phase+1/n<=.50001:
                    assert np.linalg.norm(ankles[f][j]-ankles[f+1][j])<.001
    if k in byname:
        r=byname[k]
        r['raw']=off.clip_record(rig,p,afx.decode(),r['path'])
    files[member]=p.read_bytes()
    files[member+'x']=afx
    return dict(clip=k,heading_deg=float(theta[-1]),old_frames=old,vanilla_frames=base_n,frames=n,
        previous_m=np.round(oldtravel,3).tolist(),travel_m=path[-1].round(3).tolist(),
        vanilla_m=np.round(tr[-1][1] if tr else [0,0,0],3).tolist(),
        events=[(e.findtext('name'),int(e.findtext('frame'))) for e in ET.fromstring(afx).iter('event')])
report=[]
for member in sorted(files,key=lambda k:('idle' not in k.lower(),k)):
    if not member.lower().endswith('.af'):continue
    k=Path(member).stem.lower()
    if 'turninplace' in k or 'departure' in k or k in loops or k.startswith(('dodge','evade','jump')) or re.fullmatch('(ready|relaxed)_(walk|run)forward_(start|stop_.*)',k):
        travel=True
    else:travel=False
    report.append(run(k,member,travel))
assert len(report)==102,len(report)
files[key]=off.write(tab['graph'],tab['tags'],[r['raw'] for r in tab['records']])
for r in off.parse(files[key])['records']:
    k=Path(r['path']).name.lower()
    if any(k==a['clip'] for a in report):
        p=w/(k+'.af')
        assert abs(r['dur']*30-off.root_track(rig,p)[0])<.001
        end=r['T'][-1][1:] if r['T'] else np.zeros(3)
        assert np.allclose(end,off.root_track(rig,p)[1][-1][1],atol=.001),k
ba.write(list(files.items()),archive)
assert dict(ba.read(archive))==files
original[main]=archive.read_bytes()
target=w/'FluxTraversal-MO2.zip'
with zipfile.ZipFile(target,'w',zipfile.ZIP_DEFLATED,compresslevel=1) as z:
    for k,v in original.items():z.writestr(k,v)
with zipfile.ZipFile(target) as z:assert z.testzip() is None
(w/'comparison.json').write_text(json.dumps(report,indent=2))
print('Verified',len(report),'clips in',target)

