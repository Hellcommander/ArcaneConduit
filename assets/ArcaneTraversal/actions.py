"""Pose the shared summon rig against the decoded graph event timeline."""
from math import pi,sin,cos
import numpy as np

def action(k,f,n,path,events,yaws,movement,angles,ik,smooth,P):
    u=f/n
    pulse=lambda a,b:smooth((f-a)/max(b-a,1))
    wave=lambda a,b,c:pulse(a,b)*(1-pulse(b,c))
    breath=sin(2*pi*u)
    footrot={s:np.eye(3) for s in 'LR'}
    if yaws is not None:
        _,leg,feet=movement(k,f,n,path,events,yaws)
        for s in 'LR':
            footrot[s]=leg[s+'_Thigh']@leg[s+'_Shin']@leg[s+'_Foot']
    else:
        feet={s:np.zeros(3) for s in 'LR'}
    x=y=0.
    z=-.08
    lean,roll,twist=-7.,0.,0.
    nod,look=5.,0.
    arms={s:[0.,-side*7.,0.,16.,0.] for s,side in [('L',-1),('R',1)]}
    fall=0.
    direction=1 if 'right' in k else -1
    if k.startswith(('melee','fire')):
        cast=k.startswith('fire')
        power='power' in k
        hit=events['WeaponFire' if cast else 'HitFrame'][0]
        wind=events.get('PreHitFrame',[hit-7])[0]
        reach=wave(wind,hit,min(n,hit+(19 if power else 13)))
        load=wave(max(0,wind-15),wind,hit)
        settle=wave(hit,hit+7,n)
        both=power or 'head' in k or 'tail' in k
        hand='L' if 'left' in k or k.endswith('02') or k.endswith('mouth2') else 'R'
        sign=1 if hand=='R' else -1
        sweep='tail' in k or 'left' in k or 'right' in k
        lean+=9*load-(17 if power else 11)*reach-5*settle
        if 'head' in k:lean-=16*reach
        twist=sign*((24 if sweep else 14)*load-(32 if sweep else 13)*reach)
        nod-=6*load-8*reach
        look=-twist*.66
        z-=.105*load+.05*settle
        y=.065*reach-.045*load
        for s,side in [('L',-1),('R',1)]:
            if s==hand or both:
                overhead=power and not sweep
                pitch=(148 if overhead else 14 if cast else -27)*load
                pitch+=(119 if power else 102 if cast else 108)*reach
                if 'head' in k:pitch*=.55
                pitch+=14*settle
                arms[s]=[pitch,-side*(7+24*load+10*reach),
                         side*(18*load-24*reach) if sweep else side*9*reach,
                         16+(41 if cast else 27)*load-10*reach+14*settle,
                         -14*load+9*reach]
            else:
                arms[s]=[28*load-22*reach,-side*(7+12*reach),0,16+25*load,0]
    elif k.startswith(('critical','stagger')):
        severity=1.3 if 'large' in k else .56 if 'small' in k else 1.
        kick=severity*wave(0,min(6,n//4),int(n*.6))
        recovery=wave(n*.19,n*.45,n)
        lateral=('left' in k or 'right' in k)
        roll=direction*(19*kick-5*recovery) if lateral else 0
        lean+=( -24 if 'forward' in k or 'torso' in k else 15)*kick-9*recovery
        nod+=(26 if 'head' in k else 10)*kick-13*recovery
        z-=(.285 if 'legs' in k else .10)*kick+.045*recovery
        for s,side in [('L',-1),('R',1)]:
            arms[s]=[-21*kick+18*recovery,-side*(7+24*kick),side*9*kick,16+19*recovery,0]
    elif k.startswith(('death','knockdown','getup')):
        rising=k.startswith('getup')
        end=events.get('AddRagdollToWorld',[n])[0]
        fall=1-pulse(4,n-10) if rising else pulse(0,end)
        # Draw the stepping foot back below its hip as the knees fold.
        for s in 'LR':
            feet[s][:2]*=1-smooth(fall*1.5)
        fold=sin(pi*fall)
        sideways='left' in k or 'right' in k
        front='forward' in k
        roll=direction*47*fall if sideways else 0
        lean+=(-54 if front else -12 if sideways else 60)*fall-12*fold
        nod-=12*fall
        z-=.285*fall+.028*fold
        y=.035*fall
        for s,side in [('L',-1),('R',1)]:
            arms[s]=[(-52 if not front else 52)*fall,-side*(7+36*fold+16*fall),0,16+30*fold,0]
    elif k.startswith(('graze','hide','bleedout','tunnel')):
        a=pulse(0,n) if k.endswith('start') else 1-pulse(0,n) if k.endswith('stop') else 1.
        hurt=k.startswith('bleedout')
        z-=a*(.195 if hurt else .18 if 'graze' in k else .345)
        lean-=a*(20 if hurt else 29 if 'graze' in k else 15)
        nod-=a*(16+3*breath)
        roll=9*a if hurt else 0
        if k.endswith('idle'):z+=.012*breath
        for s,side in [('L',-1),('R',1)]:
            arms[s]=[a*(14 if hurt else 29),-side*(7+9*a),0,16+a*(44 if hurt else 16),0]
    else:
        variant=int(k[-1]) if 'flavor' in k else 0
        ready=k.startswith('ready')
        cycles=max(1,round(n/88))
        t=2*pi*cycles*u
        b=sin(t)
        shift=sin(2*pi*u)
        gesture=wave(n*.16,n*.4,n*.84)
        x=.046*shift
        z+=.012*b
        lean-=2.8*b
        roll=2.6*shift
        twist=4*b
        look=6*shift
        if variant==1:look+=34*gesture
        if variant==2:look-=32*gesture;nod+=13*gesture
        if variant==3:twist+=19*gesture;nod-=18*gesture
        if variant==4:lean+=11*gesture;nod+=12*gesture
        taunt=gesture if 'taunt' in k else 0
        if ready:
            guard=sin(pi*u)**2
            lean-=7*guard
            z-=.054*guard
            lean+=20*taunt
        for s,side in [('L',-1),('R',1)]:
            raise_arm=gesture if variant==3 and s=='L' else 0
            arms[s]=[side*5*b+38*raise_arm+93*taunt,
                     -side*(7+2*b+18*taunt+12*raise_arm),0,
                     16+6*shift+43*raise_arm+(22*guard if ready else 0),4*b]
    offset=np.array([x,y,z])
    for s in 'LR':
        a,b,c=[P[s+'_'+part] for part in ('Thigh','Shin','Foot')]
        reach=np.linalg.norm(a-b)+np.linalg.norm(b-c)-.012
        v=c+feet[s]-a
        offset[2]=min(offset[2],v[2]+np.sqrt(reach**2-np.sum((v[:2]-offset[:2])**2)))
    rot={'Spine':angles(lean,roll,twist),'Head':angles(nod,-roll*.53,look)}
    for s in 'LR':
        for part,m in zip(('Thigh','Shin','Foot'),ik(s,offset,feet[s])):rot[s+'_'+part]=m
        rot[s+'_Foot']=rot[s+'_Foot']@footrot[s]
        pitch,spread,yaw,elbow,wrist=arms[s]
        rot[s+'_Arm']=angles(pitch,spread,yaw)
        if fall:
            # Brace in world space. A shoulder on the low side must not
            # inherit the complete trunk rotation during a sideways collapse.
            low=side*direction>0 and sideways
            reach=(96 if low else 62 if front else 54 if sideways else -78)
            rot[s+'_Arm']=rot['Spine'].T@angles(-7+reach*fall,-side*(7+18*fold+12*fall))
            elbow=16+20*fold+(8 if front or sideways else -22)*fall
        rot[s+'_Forearm']=angles(elbow)
        rot[s+'_Hand']=angles(wrist)
    return offset,rot,feet

