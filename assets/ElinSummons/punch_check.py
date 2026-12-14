"""Check decoded strike travel and sole contact using the final mesh."""
from pathlib import Path
import json,numpy as np
out=Path(__file__).resolve().parents[3]/'Build/ElinMotion'
v,_,_,w=json.loads((out/'ElinStoneGolem.json').read_text())
bind=json.loads((out/'bind.json').read_text())
stats={}
for root in [out/'v2backup',out]:
    if not (root/'meleeattack_claw01.npz').exists():continue
    a=np.load(root/'meleeattack_claw01.npz')
    def track(k):return (a['new'][:,list(a['names']).index(k)]@np.r_[bind[k],1])[:,:3]
    hand=track('R_Hand')[:,1]
    shoulder=track('R_Arm')[:,1]
    hit=15
    stats[root.name]=dict(behind_shoulder_cm=round(float(max(shoulder[:hit]-hand[:hit]))*100,1),
       forward_travel_cm=round(float(hand[hit]-min(hand[:hit]))*100,1),
       arrival_m_s=round(float((hand[hit]-hand[hit-1])*30),2))
    if root==out:assert min(hand[:hit]-shoulder[:hit])<-.15 and hand[hit+1]>hand[hit]
for k in ['walkforward','walkbackward','jogforward','runforward','meleeattack_claw01','meleeattackpower_claw01','ready_turninplace_left90']:
    a=np.load(out/(k+'.npz'))
    soles=[]
    for s in ['L_Foot','R_Foot']:
        pts=np.array([p for p,r in zip(v,w) if s in r])
        sole=(a['new'][:,list(a['names']).index(s),2,:]@np.c_[pts,np.ones(len(pts))].T).min(axis=1)
        soles.append(sole)
    contact=np.min(soles,axis=0)
    stats[k]=dict(max_contact_error_mm=round(float(np.abs(contact).max()*1000),3))
    assert np.abs(contact).max()<.001,k
print(stats)
(out/'impact_qa.json').write_text(json.dumps(stats,indent=2))

