"""Author Aetherguard .af tracks on both installed rigs. X right, Y forward, Z up."""
import json
import numpy as np
from scipy.spatial.transform import Rotation
from whip import techniques
from rig import load, WORK, DATA, SOURCE, melee

# Wrist centres relative to the standing COM projection, in centimetres.
# Lead-side coordinates. Each row includes the assisting hand, waist turn,
# forward inclination, travel, and closure of the lead hand (0 = open).
HANDS = {
    'eolgul_jireugi': ((6,60,146),(22,7,110),28,5,8,1),
    'momtong_jireugi': ((6,58,123),(22,4,110),29,8,7,1),
    'ollyeo_jireugi': ((5,34,144),(19,9,114),23,3,5,1),
    'eolgul_makgi': ((-6,21,168),(20,5,110),15,1,0,1),
    'arae_makgi': ((25,29,93),(22,6,109),18,5,1,1),
    'jab_high': ((7,57,148),(14,18,144),24,6,6,1),
    'punch_low': ((9,56,113),(10,17,147),29,15,8,1),
    'guard_high': ((12,23,154),(13,21,149),12,4,0,1),
    'guard_low': ((21,25,97),(9,22,142),18,9,2,1),
    'chain_lunge': ((14,61,138),(30,6,113),31,14,9,0),
    'long_punch': ((6,61,141),(12,27,119),33,10,9,1),
    'short_punch': ((3,38,116),(19,31,143),16,8,3,1),
    'forearm_turn': ((-19,29,145),(7,32,118),-14,7,-2,0),
    'frontale': ((19,31,151),(16,29,149),6,4,0,0),
    'porta_di_ferro': ((7,31,98),(12,23,101),17,9,-3,1),
    'oi_jodan': ((5,62,145),(23,8,113),29,7,10,1),
    'oi_chudan': ((5,60,119),(23,8,113),31,9,10,1),
    'uraken': ((21,49,152),(14,15,118),18,4,3,1),
    'jodan_uke': ((-9,18,165),(21,0,110),16,0,0,1),
    'gedan_barai': ((29,27,90),(21,0,109),20,6,2,1),
    'lead_straight': ((5,59,150),(13,15,148),26,7,7,1),
    'body_hook': ((-6,32,113),(11,16,147),39,13,4,1),
    'rising_elbow': ((13,12,166),(11,20,151),35,5,5,1),
    'high_shell': ((6,14,159),(7,15,157),8,9,-2,1),
    'parry_punch': ((4,54,125),(9,30,129),24,3,9,1),
    'punch_down': ((7,49,89),(22,24,104),27,19,8,1),
    'press': ((-8,41,127),(1,34,126),13,3,7,0),
    'push': ((17,49,134),(17,49,134),0,3,8,0),
    'roll_back': ((33,21,116),(-10,24,128),-32,1,-9,0),
    'ward_off': ((-3,34,135),(8,24,106),16,1,2,0),
    'brush_knee': ((29,19,92),(6,44,133),-21,5,6,0),
    'straight': ((2,48,137),(2,22,125),10,1,2,1),
    'rib_punch': ((4,46,113),(1,27,139),12,4,3,1),
    'second': ((1,50,134),(7,24,142),14,3,4,1),
    'third': ((3,55,141),(4,20,119),20,6,6,1),
    'step_punch': ((1,58,135),(6,26,130),18,4,10,1),
    'tan_sau': ((3,39,138),(1,22,123),8,1,0,0),
    'bong_return': ((4,53,139),(6,23,137),16,3,5,1),
    'pak_return': ((4,51,128),(7,22,142),15,4,4,1),
    'fut_sau': ((17,38,106),(4,27,132),11,3,1,0),
    'cloud_hands': ((33,33,143),(-4,29,108),-27,2,-4,0),
    'single_whip': ((18,53,139),(55,-14,133),31,3,8,0),
    'inward_blade': ((-6,39,145),(12,19,139),32,5,6,0),
    'palm_heel': ((7,49,119),(9,21,144),23,9,6,0),
    'rolling_block': ((-3,31,152),(8,25,119),14,3,-2,0),
    'low_circle': ((32,27,98),(4,23,142),-16,7,-2,0),
    'downward_blade': ((14,43,119),(11,19,145),26,12,8,0),
    'kwa_choi': ((18,46,149),(4,34,113),22,5,4,1),
    'jong_choi': ((6,35,117),(20,11,117),32,8,5,1),
    'crane_wing': ((29,28,153),(6,27,123),-8,4,-1,0),
    'kum_sao': ((3,36,103),(13,14,141),23,7,1,0),
    'level_elbow': ((-10,16,134),(11,14,150),45,8,5,1),
    'level_chop': ((-6,42,134),(18,7,115),34,5,5,0),
    'ping_choi': ((7,61,129),(23,4,112),30,6,9,1),
    'kup_choi': ((5,49,140),(8,22,130),37,12,7,1),
    'range_jab': ((4,55,149),(10,14,152),24,7,8,1),
    'rib_hook': ((-4,36,115),(8,17,151),42,14,5,1),
    'elbow_cover': ((3,10,162),(10,15,150),-11,8,-4,1),
    'low_shell': ((16,19,126),(7,14,148),21,17,-4,1),
    'overhand': ((-3,49,146),(9,16,151),43,17,8,1),
    'uppercut': ((4,33,150),(10,12,151),30,3,6,1),
    'shomen': ((5,48,137),(11,25,108),18,6,7,0),
    'chudan_tsuki': ((6,54,118),(14,13,121),24,5,8,1),
    'ikkyo_rise': ((13,39,151),(14,39,150),7,1,3,0),
    'low_receive': ((10,32,107),(9,26,130),-9,4,-3,0),
    'turning_draw': ((43,12,119),(-12,29,120),-44,1,-7,0),
}
# Ankle chamber and contact, hip yaw, toe elevation, support pivot and lean.
FEET = {
    'ap_chagi': ((12,13,52),(8,74,85),16,20,16,-8),
    'dollyeo_chagi': ((48,14,70),(0,67,137),57,-24,82,-24),
    'yeop_chagi': ((-4,24,62),(5,79,115),75,23,107,-23),
    'mireo_chagi': ((10,24,61),(9,82,105),14,33,17,-14),
    'kick_high': ((17,22,53),(9,75,120),24,16,23,-19),
    'kick_low': ((20,17,33),(10,65,42),23,2,12,-8),
    'knee': ((14,2,36),(10,19,69),19,-29,12,-7),
    'foot_sweep': ((38,22,20),(-21,47,15),28,1,13,6),
    'outer_reap': ((20,47,30),(21,-37,42),-20,-22,16,21),
    'mawashi_jodan': ((54,7,73),(4,66,139),59,-22,79,-27),
    'ashi_barai': ((38,28,24),(-27,46,16),37,0,27,3),
    'mae_geri': ((13,23,56),(8,79,102),18,22,18,-13),
    'teep': ((14,25,54),(9,82,106),15,34,19,-17),
    'inside_kick': ((43,9,37),(-17,61,47),47,-18,38,-9),
    'thai_knee': ((20,0,43),(15,21,79),26,-34,19,-14),
    'high_round': ((58,0,61),(-9,64,137),66,-31,88,-28),
    'shin_check': ((29,6,32),(33,12,51),-11,-16,4,-4),
    'heel_kick': ((18,18,56),(21,74,118),9,45,23,-8),
    'low_lotus': ((-25,34,47),(42,52,51),-43,4,39,-5),
    'front_kick': ((9,19,44),(6,73,84),11,23,7,-6),
    'stomp': ((12,27,45),(10,55,21),9,10,6,-4),
    'golden_rooster': ((15,4,36),(12,16,74),13,-27,8,1),
    'side_thrust': ((-2,25,65),(6,78,113),73,24,105,-22),
    'low_turn': ((36,12,40),(-4,60,39),43,-14,37,-6),
    'crescent': ((52,24,83),(-17,55,137),32,23,39,-12),
    'snap_kick': ((13,12,58),(6,77,99),15,5,14,-7),
    'low_side': ((2,25,49),(8,61,43),62,16,76,-11),
    'probe_kick': ((13,19,47),(11,79,94),19,18,13,-12),
    'outer_thigh': ((48,7,49),(-10,62,54),50,-22,53,-9),
    'head_round': ((52,5,73),(-6,63,138),59,-26,86,-27),
    'knee_wheel': ((18,15,32),(19,55,53),-26,17,20,-12),
    'ankle_prop': ((17,19,24),(21,48,21),-32,10,19,-14),
    'small_reap': ((5,30,20),(-19,39,16),17,0,12,4),
    'large_reap': ((-2,39,23),(41,15,17),-24,-5,23,9),
}
# Additional wrist waypoints, at 42% of the approach. The second hand can
# cover, pull or counterbalance on its own path. Recovery goes back directly.
SETUP = {
    'ollyeo_jireugi': ((19,16,115),(9,24,133)),
    'cloud_hands': ((-15,35,106),(12,32,143)),
    'single_whip': ((-16,26,123),(36,29,137)),
    'golden_rooster': ((17,22,104),(-5,32,142)),
    'inward_blade': ((36,16,153),(1,29,130)),
    'palm_heel': ((17,12,104),(2,30,139)),
    'downward_blade': ((21,13,175),(3,33,131)),
    'kwa_choi': ((-12,19,137),(4,35,140)),
    'jong_choi': ((22,11,96),(4,28,138)),
    'level_elbow': ((18,24,131),(8,22,144)),
    'level_chop': ((43,10,131),(6,32,119)),
    'ping_choi': ((19,9,113),(2,33,134)),
    'kup_choi': ((29,19,171),(2,33,122)),
    'rib_hook': ((36,16,110),(9,14,148)),
    'overhand': ((33,20,168),(8,14,149)),
    'uppercut': ((18,19,116),(9,15,148)),
    'shomen': ((7,21,173),(12,30,117)),
    'chudan_tsuki': ((19,9,110),(6,33,135)),
    'turning_draw': ((-5,42,129),(23,37,125)),
}
KICK_HANDS = {
    'ap_chagi': ((17,26,130),(9,19,148)),
    'dollyeo_chagi': ((42,8,119),(6,17,150)),
    'yeop_chagi': ((27,22,137),(9,16,146)),
    'mireo_chagi': ((13,32,132),(10,19,146)),
    'golden_rooster': ((9,32,152),(32,13,95)),
    'side_thrust': ((33,20,135),(7,15,144)),
    'low_side': ((24,31,132),(19,9,116)),
    'crescent': ((29,13,118),(5,21,145)),
    'snap_kick': ((5,37,116),(17,9,118)),
    'outer_thigh': ((27,14,139),(7,16,151)),
    'head_round': ((48,-4,122),(6,16,153)),
    'knee_wheel': ((35,9,129),(1,41,145)),
    'ankle_prop': ((38,7,112),(2,38,147)),
    'small_reap': ((2,43,144),(23,26,113)),
    'large_reap': ((30,40,133),(1,34,120)),
}
ROUND = {'mawashi_jodan','high_round','inside_kick','outer_thigh','head_round','low_turn','dollyeo_chagi'}
SIDE_KICKS = {'side_thrust','low_side','yeop_chagi'}
WIND = {
    'uraken':(-15,19,139), 'body_hook':(37,14,112), 'rising_elbow':(17,29,150),
    'parry_punch':(23,15,112), 'punch_down':(19,12,128), 'press':(0,25,121),
    'push':(18,19,124), 'roll_back':(-8,42,136), 'chain_lunge':(24,4,138),
}
def moves():
    for path in sorted((SOURCE/'Combat/Movesets').glob('*.aeg')):
        for row in path.read_text().splitlines():
            if row.startswith('move|'):
                _,_,kind,cue,hit,end,*_ = row.split('|')
                yield cue,kind,int(hit),int(end)

def unit(v):
    return v / np.linalg.norm(v)

def rot(axis, deg):
    return Rotation.from_euler(axis,deg,degrees=True).as_matrix()

def frame(x, y):
    x = unit(x)
    z = unit(np.cross(x,y))
    return np.column_stack((x,np.cross(z,x),z))

def solve(origin, goal, pole, lengths, sign):
    a,b = lengths
    line = goal-origin
    distance = np.clip(np.linalg.norm(line),abs(a-b)+.015,a+b-.002)
    x = unit(line)
    along = (a*a-b*b+distance*distance)/(2*distance)
    elbow = along*x + np.sqrt(a*a-along*along)*unit(pole-x*np.dot(x,pole))
    return frame(elbow,sign*(distance*x-elbow)*-1),frame(distance*x-elbow,sign*elbow)

def blend(x):
    t = np.clip(x,0.,1.)
    return t*t*(3-2*t)

def arc(seq,values,t):
    return np.array([np.interp(t,seq,col) for col in zip(*values)])

# Swing recovery and preparation for the return. A knife keeps the elbow
# close, a sword follows through across the body, and impact weapons settle
# lower. A long weapon keeps the torso centered over the support leg.
WEAPON_STANCES={
    '':       (16,13,.038,.012,.034),
    'Knife':  ( 8, 7,.023,.016,.021),
    'Sword':  (24,20,.033,.010,.043),
    'Impact': (21,16,.045,.035,.048),
    'Long':   (11, 8,.012,.022,.026),
}

def pose(rig, cue, lead, t, weapon_link=False, grip='', free_arm=False, cast=None, weight=1.):
    names,parents,bind,rest = rig
    side = 1 if lead=='R' or (cue=='chain_lunge' and not free_arm) else -1
    style,name = cue.split('_',2)[1:] if cue.startswith('ag_') else ('base',cue)
    if style=='thai' and name=='knee':
        name='thai_knee'
    tai = style=='tai'
    kick = name in FEET
    lash = techniques.sample(name,t,'C_Hips' not in names) if name in techniques.paths else None
    w = blend(t) if t<=1 else blend((2-t)*1.22)
    wind = np.sin(np.pi*min(1,t))**2
    up = blend(t*1.85) if t<=1 else blend((2-t)*1.65)
    if kick:
        chamber,goal,yaw,tilt,pivot,lean=FEET[name]
        if name in KICK_HANDS:
            a,h=KICK_HANDS[name]
        elif tai:
            a,h=((53,17,139),(52,18,133)) if name=='heel_kick' else ((-10,37,105),(29,27,116))
        elif name in ('knee','thai_knee'):
            a,h=(16,33,141),(17,34,134)
        elif name in ROUND:
            a,h=(51,1,118),(3,20,148)
        elif name in ('foot_sweep','outer_reap'):
            a,h=(-11,32,133),(29,29,139)
        else:
            a,h=(17,21,147),(10,17,148)
        travel,closed=0,int(not tai and style not in ('gate','turn','hap'))
    elif lash is not None:
        a=lash[:3]
        h=(23,13,124)
        yaw,lean,travel,closed=lash[3],6,lash[6],1
    else:
        a,h,yaw,lean,travel,closed=HANDS[name]
    turn=side*(9+(yaw-9)*w-7*wind)
    counter=name in ('bong_return','pak_return')
    wing=0.
    if counter and t<=1:
        # Turn with the interception, settle back over the centreline,
        # then extend. The interception itself has no damage event.
        wing=blend(t/.34)*blend((.68-t)/.34)
        turn=side*(9+(yaw-9)*w-31*wing)
    shift=np.array([-.151*side*up if kick else .021*side*w,
                    -.074*up if kick else .01*travel*w-.024*wind,
                    -.092+(.059*up if kick else -.029*w)-.012*wind])
    if lash is not None:
        turn=side*yaw
        shift[0]=side*(9-yaw)*.00085
        shift[1]=travel*.01
        shift[2]=-.092-.003*abs(travel)
    if weapon_link:
        # Carry the swing into the chamber, then load the next cut. Both
        # offsets vanish at impact. Apply before IK so the pivot stays planted.
        entry=1-blend(t/.84)
        recovery=blend((t-1.)/.76)
        # Yaw in degrees, forward travel, dip and lateral weight transfer
        # in metres. Leave the authored contact pose and frame untouched.
        start,finish,forward,dip,lateral=WEAPON_STANCES[grip]
        turn+=side*(-start*entry+finish*recovery)
        shift+=np.array([-lateral*side if kick else .53*lateral*side,forward,-dip])*entry
        shift+=np.array([-.65*lateral*side,.58*forward,-.75*dip])*recovery
    shift*=weight  # apply before leg IK so the support foot stays planted
    # For a standalone offhand action solve from the unmodified shoulder.
    # Stripping the torso tracks after solving would rotate the goal away.
    if free_arm:
        assert not kick and not weapon_link
        shift[:]=0
        turn=lean=0.
    world={}
    local={}
    def get(n):
        if n not in world:
            i=names.index(n)
            world[n]=get(names[parents[i]])@bind[i] if parents[i]>=0 else bind[i].copy()
        return world[n]
    def setrot(n,R):
        m=get(n)
        local[n]=m[:3,:3].T@R
        m[:3,:3]=R
    get('COM')[:3,3]+=shift
    for n,k in [('C_Spine',.36),('C_Spine1',.61),('C_Spine2',.85),('C_Chest',1.),('C_Neck',.52),('C_Head',.15)]:
        torso=turn*.78 if name in SIDE_KICKS or style=='turn' else (-turn*.45 if kick else turn)
        setrot(n,rot('z',torso*k)@rot('x',-lean*w*k)@rest[names.index(n)][:3,:3])
    if 'C_Hips' in names:
        setrot('C_Hips',rot('z',turn*(1 if kick else .52))@rest[names.index('C_Hips')][:3,:3])
    for s,label in [(-1,'L_'),(1,'R_')]:
        active=s==side
        if free_arm and not active:
            continue
        if not free_arm and 'C_Hips' in names:
            foot=label+'Foot'
            ankle=np.array([.175*s,.122 if active else -.117,.116])
            angle=-s*(-6 if active else 12)
            pitch=0
            roll=0
            if kick and active:
                ankle=arc([0,.51,1,1.48,2],[ankle,np.array(chamber)*[.01*s,.01,.01],
                    np.array(goal)*[.01*s,.01,.01],np.array(chamber)*[.01*s,.01,.01],ankle],
                    (blend(t*2)/2 if t<.5 else .5+blend(2*t-1)/2) if t<=1 else 2-(blend((2-t)*2)/2 if t>1.5 else .5+blend(3-2*t)/2))
                angle+=turn*.56
                pitch=tilt*w-21*wind
                if name in ROUND:
                    roll=s*64*w
                elif name in SIDE_KICKS:
                    roll=s*76*w
                    angle-=s*48*w
                elif name in ('knee_wheel','ankle_prop','small_reap'):
                    roll=s*39*w
                    angle+=s*38*w
            elif kick:
                angle-=s*pivot*up
            thigh,calf=label+'Thigh',label+'Calf'
            pole=rot('z',angle)@np.array([.13*s,1.,.4+up*(1.35 if active else 0)])
            if kick and active and (name in ROUND or name in SIDE_KICKS):
                pole=np.array([s*1.5*up,1.-.6*up,.4+.8*up])
            hip,knee=solve(get(thigh)[:3,3],ankle,pole,(.45781,.37679),-1)
            setrot(thigh,hip)
            setrot(calf,knee)
            setrot(foot,rot('z',angle+14*s)@rot('x',pitch)@rot('y',roll)@rest[names.index(foot)][:3,:3])
        start=(13,30,131) if tai or style=='turn' else ((10,26,143) if active else (13,18,141))
        goal_hand=a if active else h
        pre=WIND.get(name,start) if active else ((-9,37,135) if name=='parry_punch' else start)
        if tai and kick:
            pre=(-6,24,128 if active else 119)
        xyz=np.array(start)*(1-w)+np.array(goal_hand)*w
        if counter and active and t<=1:
            guard,intercept,recover=(((3,39,138),(1,31,122),(6,24,148)) if name=='bong_return'
                                    else ((17,38,106),(-12,33,132),(7,27,130)))
            xyz=arc([0,1,2,3],[guard,intercept,recover,goal_hand],
                    blend(t/.34)+blend((t-.34)/.34)+blend((t-.68)/.32))
        elif name in SETUP and t<=1:
            mid=np.array(SETUP[name][0 if active else 1])
            # Quadratic through the setup point. Ease the ends without
            # stopping at the setup or reversing through it on recovery.
            u=blend(.42)
            bend=(mid-(1-u)*np.array(start)-u*np.array(goal_hand))/(u*(1-u))
            xyz+=w*(1-w)*bend
        elif name not in SETUP:
            xyz+=wind*(np.array(pre)-xyz)
        if lash is not None and active:
            xyz=a
        if cast is not None:
            assert free_arm and name=='chain_lunge'
            # Open the hand while firing, then flex the elbow under load.
            # The braced pose is also frame zero of every mixed arrival.
            xyz=arc([0,1,2,3,4],np.array([[20,19,134],[23,22,139],[19,37,142],
                                          [14,46,141],[18,38,136]]),cast)
        wrist=xyz*[.01*s,.01,.01]
        bi,fore,hand=label+'Biceps',label+'Forearm',label+'Wrist'
        pole=np.array([s*(.23 if style in ('wing','tai') else .55),-.18-max(0,1.35-wrist[2])*2,-1.])
        if active and name=='rising_elbow':
            pole+=np.array([.42*s*wind-.22*s*w,1.75*w,.69*w])
        if active and name in ('body_hook','rib_hook'):
            pole+=w*np.array([s,0,.86])
        if active and name in ('level_elbow','elbow_cover'):
            pole+=w*np.array([.6*s,1.55,1.06])
        if active and name=='bong_return':
            pole+=wing*np.array([s,.46,1.62])
        upper,lower=solve(get(bi)[:3,3],wrist,pole,(.271015,.239701),-s)
        setrot(bi,upper)
        # Distribute pronation over the forearm and keep the wrist straight.
        palm=0 if (tai and not active) or (name=='kwa_choi' and not active) else closed
        if counter and active and t<=1:
            palm=blend((t-.64)/.24)
        if name=='single_whip' and not active:
            palm=.68*w
        if counter and active:
            twist=wing*(58 if name=='bong_return' else 24)
        elif name in ('tan_sau','ward_off','turning_draw','uppercut','jong_choi','ollyeo_jireugi'):
            twist= -54*w
        elif name=='cloud_hands':
            twist=(67 if active else -45)*w
        elif name=='kum_sao' or (name=='kwa_choi' and not active):
            twist=78*w
        else:
            twist=(56*w if active and palm and style!='wing' and not kick else 0)
        if cast is not None:
            palm=float(np.interp(cast,[0,2,3,4],[.7,.15,.08,.65]))
            twist=float(np.interp(cast,[0,2,3,4],[12,42,55,30]))
        if lash is not None and active:
            twist=lash[4]
        dorsal=rot('y',-s*twist)@np.array([s,0.,.08])
        lower=frame(lower[:,0],np.cross(dorsal,lower[:,0]))
        setrot(fore,lower)
        reach=(name=='push' or (name=='brush_knee' and not active)
               or (active and name in ('single_whip','palm_heel')))
        if lash is not None and active:
            setrot(hand,lower@rot('z',s*lash[5]))
        elif reach:
            target=frame(np.array([s*.06,.23,1.]),np.array([-1.,0.,0.]))
            delta=Rotation.from_matrix(lower.T@target).as_rotvec()
            setrot(hand,lower@Rotation.from_rotvec(w*delta).as_matrix())
        else:
            setrot(hand,lower)
        for finger in ['Index','Middle','Ring','Pinky']:
            for j,angle in enumerate([42,56,28]):
                bone=label+finger+(str(j) if j else '')
                if bone in names:
                    local[bone]=rot('y',angle*palm-(23 if j==0 else 11)*(1-palm))
        local[label+'Thumb1']=rot('y',palm*21)
    if free_arm:
        return {n:r for n,r in local.items() if n.startswith(lead+'_')},None
    return local,shift

def folder(view):
    return DATA/'meshes/actors/human'/('_1stperson' if view=='1stperson' else '')/'animations/aetherguard'

def encode(api,rig,path,dest,tag,poses):
    names,parents,bind,rest=rig
    last=len(poses)-1
    tracks=[]
    for i,n in enumerate(names):
        if n=='COM' and poses[0][1] is not None:
            channels={'Translation':[(f,s) for f,(_,s) in enumerate(poses)]}
        elif n in poses[0][0]:
            q=Rotation.from_matrix(np.stack([p[n] for p,_ in poses])).as_quat()
            for f in range(1,len(q)):
                if q[f-1]@q[f]<0:
                    q[f]*=-1
            channels={'Rotation':list(enumerate(q))}
        else:
            continue
        tracks.append((n.encode(),i,channels))
    dst=dest/(tag.lower()+'.af')
    melee.af.write_clip(api,path,dst,tag.encode(),tracks,last)
    dst.with_suffix('.afx').write_text(f'<root><is_state>1</is_state><tag>{tag}</tag><filename>{dst.name}</filename></root>\n')
    _,decoded,limit=melee.af.read_clip(api,path,dst)
    assert limit==last and len(decoded)==len(tracks)
    world=np.broadcast_to(bind,(last+1,len(names),4,4)).copy()
    for (name,i,c),(name2,j,d) in zip(tracks,decoded):
        assert (name,i)==(name2,j) and c.keys()==d.keys()
        for k in c:
            vals=np.array([v for _,v in d[k]])
            expected=np.array([v for _,v in c[k]])
            assert [f for f,_ in d[k]]==list(range(last+1))
            if k=='Rotation':
                dots=abs(np.sum(vals*expected,axis=1))
                assert dots.min()>.99999,(tag,name,dots.argmin(),dots.min(),vals[dots.argmin()],expected[dots.argmin()])
                world[:,i,:3,:3]=bind[i][:3,:3]@Rotation.from_quat(vals).as_matrix()
            else:
                assert np.max(abs(vals-expected))<.000251
                world[:,i,:3,3]+=vals
    for i,p in enumerate(parents):
        if p>=0:
            world[:,i]=world[:,p]@world[:,i]
    assert np.isfinite(world).all()
    return world,len(tracks)

def build(view):
    api=melee.qc._api()
    rig=load(view)
    names,parents,bind,rest=rig
    path=WORK/(view+'.rig')
    dest=folder(view)
    dest.mkdir(parents=True,exist_ok=True)
    manifest={}
    for cue,kind,hit,end in moves():
        for lead in 'LR':
            tag='Aetherguard_'+lead+'_'+cue
            last=round(.03*end) if end else 12
            contact=round(.03*hit) if hit else (6 if end else 0)
            def time(f):
                if kind=='guard':
                    return 1.
                return f/contact if f<=contact else 1+(f-contact)/(last-contact)
            poses=[pose(rig,cue,lead,time(f)) for f in range(last+1)]
            world,track_count=encode(api,rig,path,dest,tag,poses)
            if view=='player':
                cache=WORK/'motion'
                cache.mkdir(exist_ok=True)
                np.save(cache/(tag+'.npy'),world.astype('f'))
            manifest[tag]=dict(contact=contact,last=last,tracks=track_count,kind=kind)
    (WORK/(view+'-clips.json')).write_text(json.dumps(manifest,indent=2))
    print(view,len(manifest),'clips decoded and verified')

if __name__=='__main__':
    for v in ('player','1stperson'):
        build(v)
