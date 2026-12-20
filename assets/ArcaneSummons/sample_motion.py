import sys,json
from pathlib import Path
D=Path(__file__).resolve().parent
sys.path.insert(0,str(D))
import motion
out=D.parents[2]/'Build/FluxMotion'
samples={}
for k,(key,n,h,yaw) in json.loads((out/'spec.json').read_text()).items():
    data=[]
    for f in range(n+1):
        u=f/n
        if key in ('Attack','Swipe','Cast','Slam'):
            assert 0<h<n
            u=.43*f/h if f<=h else .43+.57*(f-h)/(n-h)
        if key in ('Look','Idle'):u=(u*max(1,round(n/105)))%1
        if key.startswith(('Left','Right')):
            goal=motion.bank[key][2]
            assert abs(yaw[-1]-goal)<.1,(k,yaw[-1])
            # Time each step to the actual turn, including its easing.
            u=max(0,min(1,yaw[f]/goal))
        try:rot,pos=motion.pose(key,u,yaw[f])
        except Exception:print(k,f,u);raise
        def native(s):return s[-1]+'_'+s[:-2] if '.' in s else s
        data.append([list(pos),{native(s):[q.x,q.y,q.z,q.w] for s,q in rot.items()},{b:list(motion.shoulder(key,u,s)) for b,s in [("R_Arm",-1),("L_Arm",1)]}])
    samples[k]=data
(out/'poses.json').write_text(json.dumps(samples))
