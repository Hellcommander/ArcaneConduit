from pathlib import Path
import numpy as np,json
out=Path(__file__).resolve().parents[3]/'Build/ElinMotion'
bind=json.loads((out/'bind.json').read_text())
stats={}
for clip in ['walkforward','runforward','meleeattack_claw01','meleeattackpower_claw01','ready_idle','idle']:
    stats[clip]={}
    for label,folder in [('previous',out/'first'),('current',out)]:
        if not (folder/(clip+'.npz')).exists():continue
        a=np.load(folder/(clip+'.npz'))
        m=a['new']
        def joint(k):
            return (m[:,list(a['names']).index(k)]@np.r_[bind[k],1])[:,:3]
        def unit(v):return v/np.linalg.norm(v,axis=1)[:,None]
        both={}
        for side in ['R_','L_']:
            arm,fore,hand=[joint(side+b) for b in ('Arm','Forearm','Hand')]
            bend=np.degrees(np.arccos(np.clip((unit(fore-arm)*unit(hand-fore)).sum(axis=1),-1,1)))
            both[side[0]]=dict(min_deg=round(float(bend.min()),1),max_deg=round(float(bend.max()),1),peak_hand_cm=round(float(np.linalg.norm(np.diff(hand,axis=0),axis=1).max()*100),1))
            if label=='current' and clip in ('walkforward','runforward'):assert np.ptp(bend)>55
            if label=='current' and clip=='meleeattack_claw01' and side=='R_':assert bend[15]<22 and max(bend[:15])>92 and max(bend[16:])>80
        stats[clip][label]=both
        print(clip,label,both['R'])
(out/'elbows.json').write_text(json.dumps(stats,indent=2))
