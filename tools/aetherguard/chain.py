"""Gauntlet-only launch and braced arrivals with the opposite weapon drawn."""
import numpy as np
from scipy.spatial.transform import Rotation
from motion import WORK, melee, moves, load, pose, encode, folder, blend
from boots import kicks

BRACE=4  # at 30 Hz, see mixedLaunchMs in Combat.h

def clips():
    feet=set(kicks())
    for cue,kind,hit,end in sorted(moves(),key=lambda row:row[1]!='lunge'):
        if kind not in ('strike','lunge'):
            continue
        for side in 'LR':
            kick='Aetherguard_Boot_'+side+'_'+cue in feet
            yield 'Aetherguard_Chain_'+side+'_'+cue,cue,side,kick,round(.03*hit),round(.03*end)

def handoff(start,end,u):
    # Interpolate rotations on the shortest arc. Match the strike exactly
    # by its contact frame, even for the three-frame jab.
    assert start.keys()==end.keys()
    if u>=1:
        return end
    if u<=0:
        return start
    a,b=np.stack(list(start.values())),np.stack(list(end.values()))
    delta=Rotation.from_matrix(a.transpose(0,2,1)@b).as_rotvec()
    return dict(zip(start,a@Rotation.from_rotvec(blend(u)*delta).as_matrix()))

def build(view):
    api=melee.qc._api()
    rig=load(view)
    names=rig[0]
    src=WORK/(view+'.rig')
    first=view=='1stperson'
    def launch(side,f):
        return pose(rig,'chain_lunge',side,1.,free_arm=True,cast=min(f,BRACE))[0]
    peak=seam=miss=slip=0.
    anchors={}
    for count,(tag,cue,side,kick,hit,last) in enumerate(clips(),1):
        wrist=names.index(side+'_Wrist')
        other=names.index(('R' if side=='L' else 'L')+'_Wrist')
        brace=launch(side,BRACE)
        if not hit:
            assert cue=='chain_lunge' and last>BRACE
            poses=[(launch(side,f),None) for f in range(last+1)]
        else:
            poses=[]
            if kick:
                ready=pose(rig,'guard_high',side,1.,free_arm=True)[0]
            for f in range(last+1):
                t=f/hit if f<=hit else 1+(f-hit)/(last-hit)
                if kick:
                    # Retain the exact boot motion. Release the chain arm
                    # to a cover while leaving the sword and spine alone.
                    local,shift=pose(rig,cue,side,t,weight=blend(f/min(4,hit)))
                    leg={n:r for n,r in local.items() if n=='C_Hips' or n[2:] in ('Thigh','Calf','Foot')}
                    # The existing COM offset is in bind space. Ease it
                    # in over the first frames instead of popping at entry.
                    if first:
                        shift*=.12
                    arm=handoff(brace,ready,f/min(6,hit))
                    poses.append(({**arm,**leg},shift))
                else:
                    arm,_=pose(rig,cue,side,t,free_arm=True)
                    poses.append((handoff(brace,arm,f/min(5,hit)),None))
        world,_=encode(api,rig,src,folder(view),tag,poses)
        if not kick:
            assert np.allclose(world[:,other],rig[3][other])
        elif not first:
            support=world[:,names.index(('R' if side=='L' else 'L')+'_Foot'),:3,3]
            drift=np.linalg.norm(support-support[0],axis=1).max()
            assert drift<.001,(tag,drift)
            slip=max(slip,drift)
        if not hit:
            anchors[side]=world[BRACE,wrist]
            assert np.allclose(world[BRACE:,wrist],anchors[side],atol=.0005)
            assert world[3,wrist,1,3]>world[BRACE,wrist,1,3]+.05
        else:
            seam=max(seam,np.max(np.abs(world[0,wrist]-anchors[side])))
            base='aetherguard_'+('boot_' if kick else 'free_')+side.lower()+'_'+cue
            _,ref,ref_last=melee.af.read_clip(api,src,folder(view)/(base+'.af'))
            assert ref_last==last
            _,actual,_=melee.af.read_clip(api,src,folder(view)/(tag.lower()+'.af'))
            channels={i:c for _,i,c in actual}
            for _,i,c in ref:
                for key,values in c.items():
                    a=np.asarray(values[hit][1])
                    b=np.asarray(channels[i][key][hit][1])
                    err=min(np.linalg.norm(a-b),np.linalg.norm(a+b)) if key=='Rotation' else np.linalg.norm(a-b)
                    miss=max(miss,err)
        for suffix in ('Biceps','Forearm','Wrist'):
            m=world[:,names.index(side+'_'+suffix),:3,:3]
            angle=np.rad2deg(np.arccos(np.clip(((m[1:]*m[:-1]).sum((1,2))-1)*.5,-1,1))).max()
            assert angle<90,(tag,suffix,angle)
            peak=max(peak,angle)
    assert seam<.0005 and miss<.001,(seam,miss)
    print(view,count,'chain clips, peak arm degrees, wrist seam, contact error, pivot drift mm',peak,seam,miss,slip*1000)

if __name__=='__main__':
    for view in ('player','1stperson'):
        build(view)
