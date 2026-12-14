"""Shared biped motion in the artist rig's -Y forward bind space, at 30 Hz."""
from math import sin,cos,pi,radians,sqrt,atan2
from mathutils import Vector, Euler, Matrix, Quaternion
import json
from pathlib import Path
bind={k:Vector(v[0]) for k,v in json.loads(Path(__file__).with_name('geometry.json').read_text())['ElinStoneGolem']['bones'].items()}
# End frame, signed travel in metres, heading change in degrees.
bank={'Idle':(90,0,0),'Ready':(72,0,0),'Look':(112,0,0),
      'Walk':(24,1.06,0),'Back':(24,-.9,0),'Jog':(20,1.38,0),'Run':(15,1.44,0),
      'Attack':(30,0,0),'Swipe':(32,0,0),'Cast':(40,0,0),'Slam':(42,0,0),
      'Hit':(18,0,0),'Stagger':(29,0,0),'RecoilL':(22,0,0),'RecoilR':(22,0,0),
      'Death':(47,0,0),'Fall':(47,0,0),'Rise':(53,0,0)}
for side,direction in [('Left',1),('Right',-1)]:
    for deg,n in [(30,16),(90,26),(180,42)]:
        bank[side+('' if deg==90 else str(deg))]=(n,0,direction*deg)
preview=[(k,bank[k][0]) for k in ('Idle','Walk','Attack','Cast','Hit')]
def smooth(t):
    t=max(0,min(1,t))
    return t*t*(3-2*t)
def arc(t,*keys):
    for (a,x),(b,y) in zip(keys,keys[1:]):
        if t<=b:return x+(y-x)*smooth((t-a)/(b-a))
    return keys[-1][1]
def q(x=0,y=0,z=0):return Euler(tuple(map(radians,(x,y,z))),'XYZ').to_quaternion()
def leg(side,target,foot_rot,hip_pos,hip_rot):
    # Solve both links at fixed length, with a forward-facing knee pole.
    thigh,shin,ankle=[bind[key+side] for key in ('Thigh','Shin','Foot')]
    origin=hip_pos+hip_rot@(thigh-bind['Pelvis'])
    a,b=shin-thigh,ankle-shin
    delta=target-origin
    d=delta.length
    assert d<a.length+b.length+1e-5,(side,d)
    axis=delta.normalized()
    pole=Vector((.14 if side=='.L' else -.14,-1,0))
    across=(pole-axis*pole.dot(axis)).normalized()
    along=(a.length_squared-b.length_squared+d*d)/(2*d)
    knee=origin+along*axis+sqrt(max(0,a.length_squared-along*along))*across
    upper=a.rotation_difference(knee-origin)
    lower=b.rotation_difference(target-knee)
    return hip_rot.inverted()@upper,upper.inverted()@lower,lower.inverted()@foot_rot
def elbow(suf,bend,swivel):
    # Measure the flexion from a straight arm. The bind forearm is already bent.
    upper=(bind['Forearm'+suf]-bind['Arm'+suf]).normalized()
    lower=(bind['Hand'+suf]-bind['Forearm'+suf]).normalized()
    pole=Quaternion(upper,radians(swivel))@Vector((0,-1,0))
    hinge=upper.cross(pole).normalized()
    return Quaternion(hinge,radians(bend))@lower.rotation_difference(upper)
def pose(key,u,heading=None):
    _,travel,yaw=bank[key]
    w=2*pi*u
    x=y=0.;z=-.028
    pitch=roll=twist=0.
    spine=[4.,0.,0.];head=[-4.,0.,0.]
    arms={s:[-4.,s*4.,0.,-9.,0.,3.] for s in (-1,1)}
    feet={s:[bind['Foot'+('.L' if s>0 else '.R')].copy(),q()] for s in arms}
    bends={}
    collapse=0
    if key in ('Idle','Look','Ready'):
        ready=key=='Ready'
        breathe=sin(w-.28)+.18*sin(2*w-.7)
        x=.044*sin(w)+.011*sin(2*w)
        y=.012*sin(w+.6);z+=.011*breathe-.028*ready
        roll=2.6*sin(w-.28);twist=3.4*sin(w+.24)
        spine=[4+6*ready-2.7*breathe,-roll*1.5,-5*sin(w-.19)]
        gaze=arc(u,(0,0),(.16,0),(.29,26),(.5,23),(.68,-17),(.8,-13),(1,0)) if key=='Look' else 5*sin(w+.66)
        head=[-spine[0]+2*sin(w-.94),roll*.48,gaze]
        for s in arms:
            bends[s]=(65 if ready else 34)+9*sin(w-1.2)+s*5*sin(2*w-.8)
            arms[s]=[-5-11*ready+3.4*sin(w-.54)+s*2.6*sin(w),s*(4+2*breathe),s*2*sin(w-.4),-9-18*ready+4.2*sin(w-1.05),s*3*breathe,4+4*sin(w-1.47)]
    elif travel:
        fast={'Walk':0,'Back':0,'Run':1,'Jog':.57}[key]
        direction=1 if travel>0 else -1
        x=-(.075-.036*fast)*cos(w-.13)
        z=-.086-.046*fast+(.041+.019*fast)*cos(2*w-.52)
        roll=-4.8*cos(w-.32);twist=-direction*(10+4*fast)*sin(w+.14)
        spine=[9+10*fast+4*sin(2*w-.86),-roll*1.55,direction*(19+8*fast)*sin(w-.31)]
        head=[-7-9*fast-3*sin(2*w-1.26),roll*.48,-direction*(8+4*fast)*sin(w-.59)]
        for s in arms:
            p=(u-(.25 if s==1 else .75))%1
            # A short double-support interval lets shorter feet on the same rig
            # transfer their weight before the trailing heel rises.
            overlap=2/24 if key in ('Walk','Back') else 0.
            t=min(1,max(0,(p-.5-(overlap if travel<0 else 0))/(.5-overlap)))
            pt=feet[s][0]
            pt.y+=travel*(p-.25-smooth(t))
            pt.x+=s*.048*sin(pi*t)**2
            pt.z+=(.164+.08*fast)*sin(pi*t)**2*(1+.18*cos(pi*t))
            # Brace against the front talon, raise the heel, then release into swing.
            # On a backwards step, roll down onto the claw at the end of swing.
            phase=p if travel>0 else (.5-p)%1
            duration=overlap or .11
            rolloff=(9+3*fast)*smooth((phase-.5+duration)/duration)*(1-smooth((phase-.5)/.19))
            pivot=Vector((0,-.55-bind['Foot.L'].y,-bind['Foot.L'].z))
            rocker=q(rolloff)
            pt+=pivot-rocker@pivot
            feet[s][1]=rocker@q((14+4*fast)*sin(2*pi*t)*sin(pi*t)**2*direction)
            # The upper arm leads. The hand comes through as the elbow folds,
            # then trails behind as the arm opens on its return.
            swing=s*direction*sin(w-.32)
            bends[s]=61+17*fast-(39+2*fast)*s*direction*sin(w-1.00)+6*cos(2*w-.65)
            arms[s]=[7+(18+7*fast)*swing,s*(9+4*fast+4*cos(2*w-.5)),s*6*cos(w),0,s*(10+7*sin(w-.7)),5+14*s*direction*sin(w-1.38)]
    elif yaw:
        sign=1 if yaw>0 else -1
        steps=4 if abs(yaw)==180 else 2
        beat=u*steps
        x=-sign*.051*sin(pi*beat)*sin(pi*u)
        z-=.046*sin(pi*beat)**2
        twist=sign*6*sin(2*pi*beat)
        spine=[5+2*sin(pi*u),-x*64,sign*13*sin(pi*u)-.7*twist]
        head=[-5,0,sign*18*sin(2*pi*u)]
        for s in arms:
            # Alternate moving the lead foot and bringing the trailing one alongside.
            first=0 if s==sign else 1
            delta=0
            for j in range(first,steps,2):
                t=smooth(beat-j)
                delta+=yaw*2/steps*t
                feet[s][0].z+=.114*sin(pi*t)**2
            angle=delta-(yaw*u if heading is None else heading)
            rot=q(z=angle)
            feet[s][0]=rot@feet[s][0]
            feet[s][1]=rot
            bends[s]=48+21*s*sign*sin(pi*beat-.59)*sin(pi*u)
            arms[s]=[-5+15*s*sign*sin(pi*beat),s*(4+10*sin(pi*u)),0,-12-8*sin(pi*u),0,7*cos(pi*beat)]
    elif key in ('Attack','Swipe','Cast','Slam'):
        power=key in ('Cast','Slam')
        mirror=-1 if key=='Swipe' else 1
        # Anticipation, acceleration, impact, follow-through, recovery.
        def pulse(a,b,c,t=u):
            return smooth((t-a)/(b-a))*(1-smooth((t-b)/(c-b)))
        wind=pulse(0,.16,.37)
        brace=pulse(.19,.47,.91)
        follow=pulse(.39,.59,.91)
        swing=pulse(.16,.46,.84)
        # Lead with the hips, rotate through the chest, then let the wrist settle.
        lead=pulse(.10,.385,.73)-.61*pulse(0,.115,.29)
        core=pulse(.15,.445,.81)-.56*wind
        x=mirror*(-.086*wind+.104*brace)
        y=.052*wind-.162*brace
        z-=.086*wind+.112*brace+.031*follow
        twist=mirror*(7 if power else 14)*lead
        spine=[4+(22 if power else 14)*core+6*follow,-mirror*8*core,mirror*(6 if power else 17)*core]
        head=[-4-13*pulse(.24,.51,.83),6*mirror*core,-mirror*15*lead]
        if not power:
            # Load the rear leg, then uncoil pelvis, ribs, elbow in sequence.
            wind=pulse(0,.175,.395)
            brace=pulse(.195,.495,.92)
            hip_drive=pulse(.125,.426,.76)-.88*pulse(0,.12,.328)
            chest=pulse(.22,.496,.80)-.85*pulse(0,.181,.402)
            x=mirror*(-.123*wind+.123*brace)
            y=.104*wind-.206*brace
            z-=.126*wind+.118*brace+.024*follow
            twist=mirror*16*hip_drive
            spine=[4+14*chest+6*follow,-mirror*8*chest,mirror*18*chest]
            head=[-4-12*pulse(.25,.51,.84)+8*wind,5*mirror*chest,-mirror*(14*hip_drive+9*chest)]
            core=chest
            swing=pulse(.226,.474,.84)
        step=smooth((u-.035)/.32)-smooth((u-.64)/.32)
        foot=feet[mirror][0]
        foot.y-=.275*step
        foot.x+=mirror*.061*step
        foot.z+=.115*(pulse(.035,.19,.355)+pulse(.64,.785,.96))
        feet[mirror][1]=q(z=mirror*12*step)
        for s in arms:
            active=s==-mirror or power
            if active:
                t=u-(.029 if power and s==mirror else 0)
                chamber=pulse(0,.215,.425,t)
                extend=pulse(.225,.44,.72,t)
                recover=pulse(.44,.66,.965,t)
                settle=pulse(.69,.84,1,t)
                bends[s]=38+62*chamber-24*extend+56*recover-12*settle
                if key=='Slam':angle=-124*pulse(0,.24,.57,t)-52*pulse(.28,.46,.84,t)
                elif power:angle=-47*chamber-86*pulse(.16,.45,.89,t)
                else:
                    # Keep the forearm cocked while the shoulder starts to drive.
                    chamber=pulse(0,.224,.448,t)
                    extend=pulse(.305,.468,.689,t)
                    bends[s]=38+72*chamber-24*extend+64*recover-12*settle
                    angle=48*pulse(0,.18,.415,t)-86*pulse(.195,.498,.805,t)+9*settle
                arms[s]=[-4+angle,s*(6+(21 if power else 40)*wind+11*follow),s*(19*wind-(11 if power else 3)*swing-19*follow),0,s*(10+14*wind-8*extend),4+18*chamber-19*pulse(.27,.49,.69,t)+15*recover]
            else:
                bends[s]=38+62*wind+14*brace+36*follow
                arms[s]=[-4+30*core,s*(6+13*brace),s*11*core,0,s*12,5+13*follow]
    elif key in ('Hit','Stagger','RecoilL','RecoilR'):
        sgn=-1 if key=='RecoilR' else 1
        side=key.startswith('Recoil')
        amp=1.35 if key=='Stagger' else 1
        def recoil(delay):return amp*arc(u-delay,(0,0),(.18,1),(.34,.79),(.60,-.21),(.82,.066),(.92,0))
        r=recoil(0);lag=recoil(.07)
        x=-sgn*(.068 if side else .031)*r;y=.073*lag;z-=.084*abs(lag)
        twist=sgn*6*r;spine=[4-15*r,-sgn*(14 if side else 5)*r,sgn*11*lag]
        head=[-4-12*lag,-sgn*6*lag,sgn*7*r]
        for s in arms:arms[s]=[-4+21*lag,s*(4+17*lag),0,-9-14*r,s*12*lag,3+17*lag]
    else:
        t=1-u if key=='Rise' else u
        sign=1 if key=='Fall' else -1
        collapse=arc(t,(0,0),(.23,.12),(.61,1),(.69,.95),(.82,1),(1,1))
        pitch=sign*86*collapse
        z-=.58*collapse;y=-sign*.22*collapse
        fold=sin(pi*collapse)
        spine=[4+20*fold-4*collapse,6*fold,10*fold]
        head=[-4+17*fold+8*collapse,9*collapse,-13*fold]
        for s in arms:arms[s]=[-4-32*fold+9*s*collapse,s*(4+33*collapse+17*fold),0,-9-26*fold,0,3+15*collapse]
    hip=q(pitch,roll,twist)
    pos=bind['Pelvis']+Vector((x,y,z))
    result={'Pelvis':hip,'Spine':q(*spine),'Head':q(*head)}
    for s,suf in [(-1,'.R'),(1,'.L')]:
        a,b,c,d,e,f=arms[s]
        result['Arm'+suf]=q(a,-b,c)
        result['Forearm'+suf]=elbow(suf,bends.get(s,32-d),e)
        # A closed hand follows the radius. Rotate into the strike and
        # ease back to a palm-in carry without folding the wrist.
        axis=(bind['Hand'+suf]-bind['Forearm'+suf]).normalized()
        turn=0.
        if key in ('Attack','Swipe','Cast','Slam'):
            if power or s==-mirror:turn=pulse(.205,.43,.71)
        elif travel:
            turn=.1+.12*s*direction*sin(w-1.02)
        result['Hand'+suf]=q(.27*f+3*turn,.17*e)@Quaternion(axis,radians(s*(32*turn-16)))
        if key in ('Death','Fall','Rise'):
            thigh=q(-28*fold-9*collapse,s*9*collapse)
            shin=q(54*fold+14*collapse)
            foot=q(-19*fold)
        else:thigh,shin,foot=leg(suf,*feet[s],pos,hip)
        for part,rot in zip(('Thigh','Shin','Foot'),(thigh,shin,foot)):result[part+suf]=rot
    return result,pos-bind['Pelvis']
def apply(rig,key,u,native=False):
    rots,offset=pose(key,u)
    for part,rot in rots.items():
        name=part[-1]+'_'+part[:-2] if native and '.' in part else part
        pb=rig.pose.bones[name]
        pb.rotation_mode='XYZ'
        pb.rotation_euler=rot.to_euler('XYZ',pb.rotation_euler)
        pb.location=offset if part=='Pelvis' else shoulder(key,u,1 if part.endswith('.L') else -1) if part.startswith('Arm.') else (0,0,0)




def shoulder(key,u,side):
    # Displacement in chest space, in metres. Each pauldron follows its arm.
    w=2*pi*u
    _,travel,_=bank[key]
    if travel:
        reach=-side*(1 if travel>0 else -1)*sin(w-.12)
        return Vector((side*.008*sin(w)**2,-.039*reach,.018*side*sin(w-.78)-.009*cos(2*w-.65)))
    if key in ('Attack','Swipe','Cast','Slam'):
        def pulse(a,b,c):return smooth((u-a)/(b-a))*(1-smooth((u-b)/(c-b)))
        rear=pulse(0,.179,.395)
        drive=pulse(.186,.467,.768)
        lag=pulse(.45,.69,.96)
        if side==(1 if key=='Swipe' else -1) or key in ('Slam','Cast'):
            if key in ('Slam','Cast'):
                return Vector((side*(.008*rear-.043*drive),.038*rear-.044*drive+.012*lag,.019*rear+.022*drive-.014*lag))
            return Vector((side*(.016*rear-.023*drive),.074*rear-.096*drive+.022*lag,.036*rear+.049*drive-.026*lag))
        return Vector((side*.01*drive,-.041*rear+.055*drive,.023*rear-.02*drive))
    if key in ('Idle','Ready','Look'):
        return Vector((0,.008*side*sin(w-.83),.012*sin(w-.35)+.005*side*cos(w)))
    return Vector((0,0,0))


