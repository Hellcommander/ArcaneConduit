"""Retarget jaw deltas around the sculpted hinge while preserving the shared skeleton."""
import sys, math, json, re, zipfile
from pathlib import Path
from xml.etree import ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from summon_gaits import root, api, off, gait, rig_frames, np, R, sample, fk, ba, main

out=root/'Build/FluxAnatomy'
base=root/'Build/FluxGaits'
species=['FluxSilverWolf','FluxGrizzlyBear','FluxEmberDrake']
folders=['fluxwolf01','fluxbear01','fluxdrake1']

def animate(i,folder,bank):
    # Model +Y is animation -Y. Convert the visible hinge into Jaw local space.
    prefix='meshes\\actors\\'+folder+'\\'
    rig=out/(prefix+'characterassets\\skeleton.rig')
    rig.parent.mkdir(parents=True,exist_ok=True)
    rig.write_bytes(bank[prefix+'characterassets\\skeleton.rig'])
    frames=rig_frames(api,rig)
    names,parents,bind,rest=frames
    j=names.index('Jaw')
    assert names[parents[j]]=='Head'
    height=[2.83,2.26,3.18][i]
    hinge=np.array([0,-2.925,height-.31])
    basis=rest[j][:3,:3]
    pivot=basis.T@(hinge-rest[j][:3,3])
    axis=basis.T@np.array([1.,0,0])
    report={}
    for key,raw in bank.items():
        if not key.startswith(prefix+'animations\\') or not key.endswith('.af'):continue
        path=out/key
        path.parent.mkdir(exist_ok=True,parents=True)
        path.write_bytes(raw)
        title,tr,n=gait.read_clip(api,rig,path)
        assert tr[j][0]==b'Jaw' and n>=1
        ch=tr[j][2]
        # Preserve vocal phrasing. Constrain jaw opening to species-specific limits.
        old=R.from_quat([q for _,q in ch['Rotation']]).magnitude()
        angle=np.interp(np.arange(n+1),[f for f,_ in ch['Rotation']],old)
        angle=np.minimum(angle*[.81,.72,.96][i],np.radians([38,34,49][i]))
        def curve(lo,hi):
            x=np.clip((np.arange(n+1)-lo)/(hi-lo),0,1)
            return x*x*(3-2*x)
        hit=None
        if 'attack' in path.stem and 'bite' in path.stem:
            events=ET.fromstring(bank[key+'x'])
            hit=next(int(e.findtext('frame')) for e in events.iter('event') if e.findtext('name')=='HitFrame')
            peak=hit-[4,6,5][i]
            power='power' in path.stem
            span=[35,32,43][i]+(5 if power else 0)
            attack=span*curve(max(0,peak-11),peak)*(1-curve(peak,hit))
            release=[6,4,9][i]*curve(hit,hit+4)*(1-curve(hit+4,hit+14))
            angle=angle*(1-curve(0,max(1,peak-5))+curve(hit+9,hit+17))+np.radians(attack+release)
            assert angle[hit]<.001
        elif path.stem in ['idle','ready_idle','relaxed_idle','walkforward','walkbackward','runforward','jogforward']:
            cycles={'idle':2,'ready_idle':2,'relaxed_idle':3}.get(path.stem,1)
            t=np.arange(n+1)/n*math.pi*2
            stride=path.stem in ('runforward','jogforward')
            amp=([8,4,6] if stride else [3.4,1.7,2.6])[i]
            angle=angle*.42+np.radians(amp)*(.5-.5*np.cos(t*cycles))**1.6
        q=R.from_rotvec(angle[:,None]*axis)
        shift=pivot-q.apply(pivot)
        # Zero-motion clips already fixed at rest need no new channels.
        if np.max(angle)<1e-5 and all(np.linalg.norm(v)<1e-5 for f,v in ch['Translation']):continue
        ch['Rotation']=list(enumerate(q.as_quat()))
        ch['Translation']=list(enumerate(shift))
        gait.write_clip(api,rig,path,title,tr,n)
        _,decoded,last=gait.read_clip(api,rig,path)
        assert last==n and len(decoded)==len(tr)
        for k,((b,idx,c),(b2,idx2,c2)) in enumerate(zip(tr,decoded)):
            assert (b,idx)==(b2,idx2)
            if k==j:continue
            for channel,rows in c.items():
                for (f,x),(g,y) in zip(rows,c2[channel],strict=True):
                    assert f==g
                    if channel=='Rotation':assert abs(sum(a*b for a,b in zip(x,y)))>.99997
                    else:assert max(abs(a-b) for a,b in zip(x,y))<.0001
        dc=decoded[j][2]
        rot=R.from_quat([x for _,x in dc['Rotation']])
        pos=np.array([x for _,x in dc['Translation']])
        assert len(pos)==len(rot)==n+1
        err=float(np.max(np.linalg.norm(rot.apply(pivot)+pos-pivot,axis=1)))
        assert err<.001 and np.max(abs(rot.magnitude()-angle))<.001,(key,err)
        report[key]=dict(frames=n+1,peak_deg=round(float(np.degrees(max(angle))),2),hinge_error_mm=round(err*1000,5),hit=hit)
        if path.stem=='meleeattack_bite01':
            # Blender preview of the actual decoded jaw, expressed relative to the head.
            mat=np.diag([-1.,-1.,1.,1.])@rest[j]
            poses=[]
            for frame in [0,peak,hit]:
                delta=np.eye(4)
                delta[:3,:3]=rot[frame].as_matrix()
                delta[:3,3]=pos[frame]
                poses.append((mat@delta@np.linalg.inv(mat)).tolist())
            (out/(species[i]+'_jaw.json')).write_text(json.dumps(poses))
    print(folder,len(report),flush=True)
    return report

if __name__=='__main__':
    archive=out/'input.ba2'
    with zipfile.ZipFile(base/'FluxMounts-MO2.zip') as z:archive.write_bytes(z.read(main))
    bank=dict(ba.read(archive))
    report={}
    for i,folder in enumerate(folders):report.update(animate(i,folder,bank))
    (out/'jaw_qa.json').write_text(json.dumps(report,indent=2))
