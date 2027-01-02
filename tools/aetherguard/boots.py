"""Build leg-only strikes for weapon-preserving gun and melee graphs."""
import numpy as np
from motion import melee, WORK, load, folder, moves, encode, FEET
from scipy.spatial.transform import Rotation

def kicks():
    for cue,kind,*_ in moves():
        key=cue.split('_',2)[2] if cue.startswith('ag_') else cue
        if kind=='strike' and key in FEET:
            for side in 'LR':
                yield 'Aetherguard_Boot_'+side+'_'+cue

def build():
    api=melee.qc._api()
    for view in ['player','1stperson']:
        rig=load(view)
        src=WORK/(view+'.rig')
        dest=folder(view)
        for tag in kicks():
            name=tag.replace('_Boot_','_')
            _,tracks,last=melee.af.read_clip(api,src,dest/(name.lower()+'.af'))
            poses=[({},np.zeros(3)) for i in range(last+1)]
            for raw,idx,channels in tracks:
                bone=rig[0][idx]
                if bone=='COM':
                    for f,v in channels['Translation']:
                        # In first person only a small camera weight shift remains.
                        poses[f][1][:]=np.asarray(v)*(.12 if view=='1stperson' else 1.)
                elif bone=='C_Hips' or bone[2:] in ('Thigh','Calf','Foot'):
                    for f,v in channels['Rotation']:
                        poses[f][0][bone]=Rotation.from_quat(v).as_matrix()
            world,n=encode(api,rig,src,dest,tag,poses)
            assert n==(1 if view=='1stperson' else 8),(view,n)
            if view=='player':
                source=np.load(WORK/'motion'/(name+'.npy'))
                for side in 'LR':
                    i=rig[0].index(side+'_Foot')
                    assert np.linalg.norm(world[:,i,:3,3]-source[:,i,:3,3],axis=1).max()<.001
        print(view,len(list(kicks())),'weapon-preserving kick clips')

if __name__=='__main__':
    build()
