"""Offline acceptance checks beyond the .af and .mesh round trips."""
import json
import numpy as np
from armor import Guard
from rig import load, WORK, DATA, SOURCE
from motion import moves, folder

def motion():
    names,parents,bind,rest=load()
    clips=json.loads((WORK/'player-clips.json').read_text())
    first=json.loads((WORK/'1stperson-clips.json').read_text())
    assert set(clips)==set(first)
    expected=['Aetherguard_'+lead+'_'+cue for cue,*_ in moves() for lead in 'LR']
    assert len(expected)==len(set(expected)) and set(clips)==set(expected)
    drift=peak=0.
    for cue,kind,hit,duration in moves():
        for lead in 'LR':
            tag='Aetherguard_'+lead+'_'+cue
            info=clips[tag]
            assert info['contact']==first[tag]['contact'] and info['last']==first[tag]['last']
            assert (folder('player')/(tag.lower()+'.af')).exists()
            if hit:
                assert abs(info['contact']*1000/30-hit)<=16.7
            frames=np.load(WORK/'motion'/(tag+'.npy'))
            assert len(frames)==info['last']+1
            # Compare decoded joint paths across leads in world space.
            # The fixed right-arm launcher is deliberately asymmetric.
            joints=frames[:,:,:3,3][:,[names.index(lead+'_'+b) for b in ('Wrist','Calf','Foot')]]
            if lead=='L':
                mirrored=joints*[-1,1,1]
            elif cue!='chain_lunge':
                assert np.linalg.norm(joints-mirrored,axis=2).max()<.005,tag
            wrist,knee,foot=joints[info['contact']]
            if cue=='ag_tai_cloud_hands':
                lateral=joints[:info['contact']+1,0,0]*(1 if lead=='R' else -1)
                assert lateral.min()<-.08 and lateral[-1]>.30 and wrist[2]>1.35,tag
            if cue=='ag_tai_single_whip':
                rear=frames[info['contact'],names.index(('R' if lead=='L' else 'L')+'_Wrist'),:3,3]
                assert wrist[1]-rear[1]>.6 and abs(rear[0])>.48,tag
            if cue=='ag_tai_golden_rooster':
                assert wrist[2]>1.45 and knee[2]>1.0 and foot[2]>.65,tag
            if cue=='ag_hap_side_thrust':
                assert foot[1]>.72 and abs(foot[2]-knee[2])<.1,tag
            if cue=='ag_jow_level_elbow':
                elbow=frames[info['contact'],names.index(lead+'_Forearm'),:3,3]
                assert elbow[1]-wrist[1]>.15 and abs(elbow[2]-wrist[2])<.08,tag
            if cue=='ag_mma_head_round':
                assert foot[2]>1.3 and foot[1]>.55,tag
            if cue=='ag_turn_knee_wheel':
                assert .43<foot[2]<.6 and foot[1]>.48,tag
            support='R' if lead=='L' and cue!='chain_lunge' else 'L'
            ankle=frames[:,names.index(support+'_Foot'),:3,3]
            drift=max(drift,np.linalg.norm(ankle-ankle[0],axis=1).max())
            for bone in ('Biceps','Forearm','Wrist','Thigh','Calf','Foot'):
                for side in 'LR':
                    m=frames[:,names.index(side+'_'+bone),:3,:3]
                    step=np.arccos(np.clip(((m[1:]*m[:-1]).sum((1,2))-1)*.5,-1,1))
                    peak=max(peak,np.rad2deg(step.max()))
            if cue in ('ag_wing_pak_return','ag_wing_bong_return'):
                c=info['contact']
                assert wrist[1]>.48 and joints[:c//2,0,1].max()<.43,tag
                if cue=='ag_wing_bong_return':
                    elbows=frames[:,names.index(lead+'_Forearm'),2,3]
                    assert (elbows[:c]-joints[:c,0,2]).max()>.05,tag
                    assert joints[c//2:c,0,2].max()>1.44,tag
                else:
                    assert (joints[:c,0,0]*(1 if lead=='R' else -1)).min()<-.07,tag
            elif kind=='guard':
                assert np.allclose(frames[0],frames[-1])
            else:
                assert np.max(abs(frames[0]-frames[-1]))<.001
    print('Clips',len(clips)+len(first),'peak degrees per sample',round(peak,2),
          'support ankle movement mm',round(drift*1000,3))
    assert peak<90 and drift<.001

def geometry():
    source=dict(np.load(WORK/'samples/body_m.npz'))
    for side in 'LR':
        for kind in ['glove','shoe']:
            neutral=np.load(WORK/'armor'/('body_m_'+side+'_'+kind+'.npz'))
            fits=[]
            for factor in [.80,1.32]:
                # Decimate and alter limb proportions independently of the base topology.
                sample={k:v[::2]*[1+.28*(factor-1),factor,factor] for k,v in source.items()}
                guard=Guard(side,sample)
                getattr(guard,kind)()
                test=guard.export()
                assert np.array_equal(test['faces'],neutral['faces'])
                assert np.array_equal(test['tiles'],neutral['tiles'])
                assert np.isfinite(test['vertices']).all()
                assert set(guard.groups)==set(json.loads(str(neutral['meta']))['groups'])
                fits.append(np.linalg.norm(test['vertices']-neutral['vertices'],axis=1).max())
            assert min(fits)>.004
            print(side,kind,'max narrow/wide displacement mm',np.round(np.array(fits)*1000,1))
    stats=json.loads((WORK/'fits.json').read_text())['stats']
    assert all(s['error_mm']<.3 for s in stats.values())
    print(len(stats),'native fitted pieces')

if __name__=='__main__':
    motion()
    geometry()
