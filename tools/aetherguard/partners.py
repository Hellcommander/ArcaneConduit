"""Author local-space human responses. Frame 0 corresponds to confirmed contact."""
from scipy.interpolate import PchipInterpolator
import numpy as np
import json
from motion import encode, solve, frame, rot, load, melee, WORK, SOURCE, folder

DEST=folder('player')/'reactions'

def responses():
    for path in sorted((SOURCE/'Combat/Movesets').glob('*.aeg')):
        for row in path.read_text().splitlines():
            if row.startswith('reaction|'):
                _,move,cue,last,*_=row.split('|')
                for lead in 'LR':
                    yield 'Aetherguard_NPC_'+lead+'_'+cue,move,lead,int(last)

# Backward ukemi. Local Y faces the attacker. The receiving leg, not the
# planted foot, loses support first. The ground plane is at Z=0.
# frame, COM Y/Z, lean back, tuck, ankle Y/Z, free heel lift, wrist X/Y/Z
FALL=[
    (0,0,96, 0,0, 12,12,0, 14,31,132),
    (5,-10,86, 6,10, 12,12,11, 20,37,128),
    (10,-29,55, 13,18, 12,12,22, 21,27,94),
    (14,-46,23, 33,24, 11,16,19, 23,0,65),
    (17,-53,16, 64,28, 9,29,12, 39,-28,40),
    (20,-56,16, 88,31, 7,43,7, 49,-63,6),
    (24,-56,18, 87,31, 3,52,4, 49,-63,6),
    (29,-54,16, 74,28, 5,41,2, 44,-56,16),
    (35,-46,22, 30,21, 9,16,0, 27,-7,60),
    (40,-33,32, -9,12, 12,12,0, 21,21,64),
    (47,-14,54, -28,2, 12,12,0, 22,36,82),
    (54,-4,81, -16,0, 12,12,0, 17,35,112),
    (60,0,96, 0,0, 12,12,0, 14,31,132),
]
STUMBLE=[
    (0,0,96,0,0,12,12,0,14,31,132),
    (5,-8,88,8,6,12,12,15,29,29,131),
    (10,-16,80,9,10,12,12,8,40,21,117),
    (15,-12,83,-8,4,12,12,0,32,31,108),
    (20,-3,92,-4,0,12,12,4,20,34,125),
    (24,0,96,0,0,12,12,0,14,31,132),
]

def receiver(rig, lead, fall, sample):
    names,parents,bind,rest=rig
    y,z,angle,tuck,fy,fz,lift,wx,wy,wz=sample
    shift=np.array([0,y,z])*.01-rest[names.index('COM')][:3,3]
    local,world={},{}
    def get(n):
        if n not in world:
            i=names.index(n)
            world[n]=get(names[parents[i]])@bind[i] if parents[i]>=0 else bind[i].copy()
        return world[n]
    def setrot(n,R):
        m=get(n)
        local[n]=m[:3,:3].T@R
        m[:3,:3]=R
    def orient(n,r):
        setrot(n,r@rest[names.index(n)][:3,:3])
    get('COM')[:3,3]+=shift
    for n,tilt in [('C_Hips',angle*.83),('C_Spine',angle),('C_Spine1',angle),
                   ('C_Spine2',angle),('C_Chest',angle),('C_Neck',angle-tuck*.65),
                   ('C_Neck1',angle-tuck),('C_Head',angle-tuck)]:
        orient(n,rot('x',tilt))
    for side,s in [('L',-1),('R',1)]:
        p=side+'_'
        free=(side!=lead) if fall else (side==lead)
        lateral=(.29 if fall else .18) if free else .175
        ankle=np.array([s*lateral,(fy+lift*.48 if free else fy)*.01,
                        (fz+(lift if free else 0))*.01])
        # Keep each knee forward when standing and above the hip on the mat.
        pole=rot('x',max(0,angle)*.86)@np.array([s*.27,1.,.52])
        thigh,calf=solve(get(p+'Thigh')[:3,3],ankle,pole,(.45781,.37679),-1)
        setrot(p+'Thigh',thigh)
        setrot(p+'Calf',calf)
        orient(p+'Foot',rot('x',max(0,angle)*.72))
        target=np.array([s*wx,wy,wz])*.01
        flatten=np.clip((angle-24)/57,0,1)
        elbow=np.array([s*.85,-.2-.65*flatten,-1+.97*flatten])
        arm,fore=solve(get(p+'Biceps')[:3,3],target,elbow,(.271015,.239701),-s)
        setrot(p+'Biceps',arm)
        flat=np.clip((angle-35)/50,0,1)
        dorsal=np.array([s*(1-flat),0.,.12+flat])
        fore=frame(fore[:,0],np.cross(dorsal,fore[:,0]))
        setrot(p+'Forearm',fore)
        # Keep the palm level even as the elbow flexes at landing.
        tangent=fore[:,0].copy()
        tangent[2]*=1-flat
        setrot(p+'Wrist',frame(tangent,np.cross(dorsal,tangent)))
        for finger in ('Index','Middle','Ring','Pinky'):
            for j in range(3):
                local[p+finger+(str(j) if j else '')]=rot('y',-20 if not j else -10)
        local[p+'Thumb1']=rot('y',0)
    return local,shift

def build():
    rig=load()
    api=melee.qc._api()
    DEST.mkdir(parents=True,exist_ok=True)
    index={}
    for tag,move,lead,last in responses():
        keys=np.array({'ag_turn:large-reap':FALL,'ag_turn:small-reap':STUMBLE}[move])
        assert last==keys[-1,0]
        samples=PchipInterpolator(keys[:,0],keys[:,1:])(np.arange(last+1))
        poses=[receiver(rig,lead,move=='ag_turn:large-reap',s) for s in samples]
        world,n=encode(api,rig,WORK/'player.rig',DEST,tag,poses)
        np.save(WORK/'motion'/(tag+'.npy'),world.astype('f'))
        index[tag]=dict(move=move,last=last,tracks=n)
        print(tag,last,n)
    (WORK/'reactions.json').write_text(json.dumps(index,indent=2))

if __name__=='__main__':
    build()
