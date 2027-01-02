"""Transition from a primary swing to a kick or free-hand strike on both rigs."""
import numpy as np
from motion import melee, WORK, load, folder, moves, encode, pose, WEAPON_STANCES
from boots import kicks

def offhand():
    feet=set(kicks())
    for cue,kind,hit,end in moves():
        if kind not in ('strike','guard') or 'Aetherguard_Boot_L_'+cue in feet:
            continue
        for lead in 'LR':
            yield 'Aetherguard_Free_'+lead+'_'+cue,cue,lead,round(.03*hit),round(.03*end) or 12

def build_offhand(view):
    api=melee.qc._api()
    rig=load(view)
    names=rig[0]
    src=WORK/(view+'.rig')
    for count,(tag,cue,lead,contact,last) in enumerate(offhand(),1):
        def phase(f):
            if not contact:
                return 1.
            return f/contact if f<=contact else 1+(f-contact)/(last-contact)
        if cue=='ag_thai_shin_check':
            # This low guard checks with the shin. Keep the native arms.
            local,shift=pose(rig,cue,lead,1.)
            legs={n:r for n,r in local.items() if n=='C_Hips' or n[2:] in ('Thigh','Calf','Foot')}
            first=view=='1stperson'
            _,n=encode(api,rig,src,folder(view),tag,[(legs,shift*(.12 if first else 1.))]*(last+1))
            assert n==(1 if first else 8)
            continue
        poses=[pose(rig,cue,lead,phase(f),free_arm=True) for f in range(last+1)]
        world,n=encode(api,rig,src,folder(view),tag,poses)
        _,tracks,_=melee.af.read_clip(api,src,folder(view)/(tag.lower()+'.af'))
        bones={names[i] for _,i,_ in tracks}
        assert len(bones)==n and all(b.startswith(lead+'_') for b in bones)
        assert all(lead+'_'+b in bones for b in ('Biceps','Forearm','Wrist'))
        other='R' if lead=='L' else 'L'
        for bone in ('COM','C_Chest',other+'_Wrist'):
            i=names.index(bone)
            assert np.allclose(world[:,i],rig[3][i]),(tag,bone)
    print(view,count,'isolated offhand clips verified')

def transitions(grip=''):
    feet=set(kicks())
    for cue,kind,hit,end in moves():
        if kind!='strike':
            continue
        for lead in 'LR':
            boot='Aetherguard_Boot_'+lead+'_'+cue
            tag=boot if boot in feet else 'Aetherguard_'+lead+'_'+cue
            if grip=='Long' and boot not in feet:
                continue
            yield tag+'_FromMelee'+grip,cue,lead,boot in feet,round(.03*hit),round(.03*end)

def build(view,grip):
    api=melee.qc._api()
    rig=load(view)
    names=rig[0]
    first=view=='1stperson'
    worst=drift=peak=0.
    for count,(tag,cue,lead,kick,contact,last) in enumerate(transitions(grip),1):
        other='R' if lead=='L' else 'L'
        # Avoid sampling the thigh at a half-turn where the AF rotation
        # decoder loses precision reconstructing the fourth component.
        recoil=.34 if cue=='ag_tkd_dollyeo_chagi' else .24
        poses=[]
        for f in range(last+1):
            # Draw the leg back earlier so less of the extension remains
            # when a confirmed hit is cancelled into the second swing.
            u=max(0,f-contact)/(last-contact)
            t=f/contact if f<=contact else 1+u+recoil*u*(1-u)
            local,shift=pose(rig,cue,lead,t,weapon_link=True,grip=grip)
            if kick:
                local={n:m for n,m in local.items() if n=='C_Hips' or n[2:] in ('Thigh','Calf','Foot')}
                if first:
                    shift*=.12
            else:
                # Preserve the primary hand, fingers and weapon socket.
                local={n:m for n,m in local.items() if not n.startswith(other+'_')
                       or n[2:] in ('Thigh','Calf','Foot')}
                assert other+'_Wrist' not in local and lead+'_Wrist' in local
            poses.append((local,shift))
        world,n=encode(api,rig,WORK/(view+'.rig'),folder(view),tag,poses)
        if kick:
            assert n==(1 if first else 8)
        if first:
            continue
        source=np.load(WORK/'motion'/('Aetherguard_'+lead+'_'+cue+'.npy'))
        assert len(source)==last+1
        active=names.index(lead+('_Foot' if kick else '_Wrist'))
        support=world[:,names.index(other+'_Foot'),:3,3]
        miss=np.linalg.norm(world[contact,active,:3,3]-source[contact,active,:3,3])
        slip=np.linalg.norm(support-support[0],axis=1).max()
        assert miss<.001 and slip<.001,(tag,miss,slip)
        worst=max(worst,miss)
        drift=max(drift,slip)
        for joint in (('Thigh','Calf','Foot') if kick else ('Biceps','Forearm','Wrist')):
            m=world[:,names.index(lead+'_'+joint),:3,:3]
            delta=np.rad2deg(np.arccos(np.clip(((m[1:]*m[:-1]).sum((1,2))-1)*.5,-1,1))).max()
            assert delta<90,(tag,joint,delta)
            peak=max(peak,delta)
    print(view,grip or 'Generic',count,'verified weapon transition clips')
    if not first:
        print('Peak degrees per sample, impact error and pivot drift (mm)',
              round(peak,3),round(worst*1000,3),round(drift*1000,3))

if __name__=='__main__':
    import sys
    if not sys.argv[1:] or sys.argv[1:]==['--offhand']:
        for view in ('player','1stperson'):
            build_offhand(view)
        if sys.argv[1:]:
            sys.exit(0)
    for grip in sys.argv[1:] or WEAPON_STANCES:
        for view in ('player','1stperson'):
            build(view,grip)
