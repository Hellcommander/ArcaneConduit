from base import *
from math import pi,sin,cos
from scipy.spatial.transform import Rotation
from PIL import Image, ImageDraw,ImageFont,ImageOps
import hashlib,subprocess,zlib
import pbr_skin_generator as pbr
R=Path('Pack/Data')
def folder(k):
 p=R/k/'ArcaneConduit';p.mkdir(parents=True,exist_ok=True);return p
A=[];tau=2*pi
def rot(axis,ang):return Rotation.from_euler(axis,ang).as_matrix()
def put(m,c=0,M=np.eye(3),o=(0,0,0)):
 m.vertices=m.vertices@M.T+o
 A.append((m,c))
def ball(o,r,c=1,M=np.eye(3),sub=1):
 m=tm.creation.icosphere(subdivisions=sub);m.vertices*=r;put(m,c,M,o)
def polar(r,a,z=0):return np.array([r*cos(a),r*sin(a),z])
def unit(x):return x/np.linalg.norm(x,axis=-1,keepdims=True)
def sweep(p,w,c=0,k=7,flat=1,loop=False,M=np.eye(3),o=(0,0,0)):
 p=np.array(p,float);l=len(p)
 t=np.roll(p,-1,axis=0)-np.roll(p,1,axis=0)
 if not loop:t[0]=p[1]-p[0];t[-1]=p[-1]-p[-2]
 t=unit(t);u=np.eye(3)[np.argmin(abs(t[0]))];U=[]
 for b in t:
  u=unit(u-b*(u@b));U.append(u)
 U=np.array(U);V=np.cross(t,U)
 a=np.arange(k)*tau/k
 v=(p[:,None,:]+np.broadcast_to(w,(l,))[:,None,None]*(U[:,None,:]*np.cos(a)[None,:,None]+flat*V[:,None,:]*np.sin(a)[None,:,None])).reshape(-1,3)
 f=[]
 for i in range(l if loop else l-1):
  for j in range(k):
   b=i*k+j;d=i*k+(j+1)%k
   f.extend([[b,d,(d+k)%len(v)],[b,(d+k)%len(v),(b+k)%len(v)]])
 if not loop:
  for j in range(1,k-1):f.extend([[0,j+1,j],[(l-1)*k,(l-1)*k+j,(l-1)*k+j+1]])
 m=tm.Trimesh(v,f,process=False);assert m.is_volume
 put(m,c,M,o)
def ring(r,w,c=0,o=(0,0,0),M=np.eye(3),ratio=1,N=40):
 sweep([[r*cos(a),r*ratio*sin(a),0] for a in np.arange(N)*tau/N],w,c,8,loop=True,M=M,o=o)
def rod(a,b,r,c=0):sweep([a,b],r,c,8)
def around(n):return np.arange(n)*tau/n
X=rot('x',pi/2);Y=rot('y',pi/2)
def link(z,angle=0,c=0):
 M=rot('z',angle)@X
 ring(.23,.056,c,(0,0,z),M,1.78)
 for x in [-.23,.23]:
  ball(M@[x,0,.058]+[0,0,z],[.044,.059,.038],1,M,sub=0)
  rod(M@[x,-.065,0]+[0,0,z],M@[x,.065,0]+[0,0,z],.067,2)
def graviton():
 # Eight interleaved amethyst lobes around a dark central well
 ball([0,0,0],.29,0,sub=2)
 for j,a in enumerate(around(8)):
  t=np.linspace(-1,1,15)
  sweep([polar(.33*np.sqrt(1-u*u)+.045,a+u*.8,u*.46) for u in t],.022+.113*(1-t*t),1,5)
 for z in [-.4,.4]:ring(.215,.028,2,(0,0,z),N=24)
def capacitor():
 for a in around(6):
  sweep([polar(.145,a,-.47),polar(.241,a,-.17),polar(.241,a,.17),polar(.145,a,.47)],[.024,.108,.108,.024],1,5)
 for z in [-.34,0,.34]:ring(.28 if z else .37,.034,2,(0,0,z),N=24)
 rod([0,0,-.53],[0,0,.53],.115,0)
def basalt(i,h,a):
 rng=np.random.default_rng(37510+i)
 k=5+i%3
 q=around(k)+rng.uniform(-.16,.16,k)
 r=rng.uniform(.104,.194,k)
 foot=np.array([polar(b,t) for t,b in zip(q,r)])
 crown=foot*[.68,.79,1]+[.14,0,h]
 crown[:,2]+=foot[:,0]*.62+rng.uniform(-.05,.05,k)
 M=rot('z',a);o=polar(.57,a)
 for lo,hi,c in [(0,.39,0),(.39,.437,1),(.437,.81,0),(.81,.839,2),(.839,1,0)]:
  section=lambda t:foot*(1-t)+crown*t
  put(tm.convex.convex_hull(np.vstack([section(lo),section(hi)])),c,M,o)
def build():

 link(0);yield 'fx_chain_link',.16
 for i in range(8):link((i-3.5)*.68,i*pi/2)
 yield 'fx_chain_span',.984
 ring(.155,.048,2,(0,0,.68),X)
 rod((0,0,.54),(0,0,-.61),[.068,.115])
 rod((-.42,0,.35),(.42,0,.35),.055,2)
 for z in [-.47,-.36,.24,.43]:ring(.101,.026,1,(0,0,z))
 for i in [-1,1]:
  sweep([[0,0,-.55],[i*.27,0,-.5],[i*.5,0,-.33],[i*.65,0,-.04],[i*.66,0,.09]],[.1,.09,.069,.115,.004],2,5)
  ball([i*.42,0,.35],.079,1)
 ball([0,0,-.56],[.176,.15,.22],1)
 for a in around(4):
  sweep([polar(.102,a+z*2,z) for z in np.linspace(-.43,.25,16)],.014,1,5)
 for side in [-1,1]:
  sweep([[side*.64,0,.074],[side*.53,0,-.056],[side*.465,0,-.11]],[.013,.061,.004],2,4)
  ball([side*.25,0,.35],[.03,.088,.088],0)
 yield 'fx_anchor_swing',1.12
 graviton()
 for a in around(8):
  M=rot('z',a)@rot('y',.45*cos(4*a))
  sweep([[.52,0,-.3],[.65,0,-.16],[.68,0,.14],[.53,0,.31]],[.04,.17,.15,.02],0,5,M=M)
  ball(M@[.77,0,0],.072,2)
 yield 'fx_flail_core',.46
 for a in around(3):
  sweep([polar(r,a+q,z) for r,q,z in [(.015,0,-1),(.19,0,-.4),(.08,2,-.5),(.17,2,.24),(.12,0,.12),(.002,0,1)]],[.006,.045,.032,.075,.048,.003],1 if a else 2,4)
 for a in around(3):
  sweep([polar(r,a,z) for r,z in [(.14,-.28),(.35,-.17),(.22,-.064),(.34,.095)]],[.032,.022,.018,.003],1,4)
 yield 'proj_arcing_bolt',.74
 capacitor()
 for i in range(2):
  ring(.62,.064,0,(0,0,.24*(-1)**i))
  for a in around(6)+i*.52:
   s=(-1)**i;sweep([polar(.62,a,.23*s),polar(.52,a,.45*s),polar(.19,a,.63*s)],[.08,.095,.015],2,5)
 yield 'fx_electric_charge',.51
 for i,a in enumerate(around(13)):
  h=.36+.55*(.5+.5*sin(i*23))
  basalt(i,h,a)
  sweep([polar(.18,a,.03),polar(.54,a,.14),polar(.95,a,h*.74)],[.01,.05,.005],1,5)
 ring(.46,.04,2);yield 'fx_groundburst',3
 for magnetic in (True,False):
  for a in around(3 if magnetic else 2):
   t=np.linspace(0,1,72)
   p=[polar(.09+.61*u**1.6,a+u*(9 if magnetic else 14),u*1.7) for u in t]
   sweep(p,.006+(.105 if magnetic else .071)*np.sin(t*pi)**.65,0 if magnetic else 1,6,.44)
   sweep([polar(.104+.64*u**1.6,a+u*(9 if magnetic else 14)+.34,u*1.7) for u in t],.004+.018*np.sin(t*pi),1 if magnetic else 2,5)
   if magnetic:
    for j in range(18,71,12):ball(p[j],[.13,.07,.06],2,rot('z',a+j/71*9))
  yield ('fx_magnetic_twister',3.3) if magnetic else ('fx_mini_twister',1.15)
 sweep([[0,0,-1],[0,0,-.64],[0,0,.52],[0,0,1]],[.009,.056,.034,.002],1,6)
 for a in around(3):
  sweep([polar(.14,a,-1),polar(.074,a,-.7),polar(.025,a,-.31)],[.003,.048,.006],2,4)
 for z,w in [(-.68,.066),(-.56,.057),(-.42,.053)]:ring(w,.011,2,(0,0,z),N=12)
 for a in around(3):sweep([polar(.033,a,.27),polar(.079,a,.47),polar(.011,a,.83)],[.015,.028,.002],1,4)
 yield 'proj_spectral_needle',.44
 for r in [.33,.86,1]:ring(r,.029,2,M=X)
 ball([0,0,0],[.3,.105,.3],1,sub=2)
 for a in around(12):
  sweep([[.33,0,0],[.51,.04,.07],[.76,.1,.09],[.96,.12,0]],[.02,.117,.155,.022],0,5,.4,M=rot('y',a))
 for a in around(12):
  M=rot('y',a)
  ball(M@[.924,-.046,0],[.055,.045,.093],1,M)
  sweep([[.43,-.032,.045],[.61,-.05,.12],[.84,-.03,.08]],[.009,.022,.004],1,4,M=M)
 yield 'fx_reflect_energy',1.32
 for a in around(5):
  t=np.linspace(0,1,42)
  sweep([polar(.17+.92*u,a+u*4.3,-.35*(1-u)**2) for u in t],.008+.136*np.sin(t*pi),1 if a==0 else 0,6,.55)
 ring(.21,.028,2,(0,0,-.31))
 for a in around(5):
  sweep([polar(.14+.88*u,a+u*4.3+.4,-.35*(1-u)**2+.076) for u in t],.004+.022*np.sin(t*pi),2,5)
 yield 'fx_shadow_vortex',3.2
 for i in [-1,1]:
  for j in range(4):ring(.19+j**1.5*.111,.025,2 if j==3 else 1,(0,0,i*(.11+j*.154)),N=24)
  for a in around(6):sweep([polar(.08,a,0),polar(.24,a,.31*i),polar(.76,a,.57*i)],[.014,.032,.053],0,5)
 for a in around(6):
  ball(polar(.764,a,.57),.061,0)
  ball(polar(.764,a,-.57),.061,0)
 ball([0,0,0],[.144,.144,.18],1)
 yield 'fx_shrinkwarp',1.3
 for a in around(6):
  t=np.linspace(0,1,26)
  sweep([polar(.28+.76*u,a+u*1.96,.12*sin(u*5)) for u in t],.009+.109*np.sin(pi*t),0,6)
  sweep([polar(.65,a,0),polar(.43,a,-.33),polar(.63,a,-.29),polar(.31,a,-.65-.21*cos(a*3))],[.065,.042,.037,.003],1,4)
 for a in around(6):
  sweep([polar(.48,a,-.26),polar(.65,a+.23,-.36),polar(.59,a+.34,-.4),polar(.74,a+.46,-.59)],[.028,.023,.02,.003],2,4)
 ring(.32,.04,1)
 yield 'fx_storm',4
 ring(.295,.063,2,(0,0,-.37));ring(.193,.023,1,(0,0,-.39))
 for a in around(6):
  sweep([polar(.26,a,-.37),polar(.51,a,-.1),polar(.5,a,.17),polar(.33,a,.46)],[.055,.092,.063,.008],0,6)
  ball(polar(.51,a,.16),.075,1)
 for a in around(6):
  sweep([polar(.51,a,.16),polar(.405,a,.206),polar(.32,a,.089)],[.037,.045,.003],2,5)
  sweep([polar(.26,a,-.32),polar(.31,a+.53,-.12),polar(.26,a+1.047,-.32)],[.024,.021,.024],1,5)
 yield 'fx_catch_projectile',.78
 for s in [-1,1]:
  sweep([[.17*s,-1,.13],[.32*s,-.54,.05],[.26*s,.48,.05],[.09*s,.99,.24]],[.008,.103,.124,.006],2,6,.55)
  sweep([[.28*s,-.6,.08],[.48*s,-.83,.14],[.52*s,-1,.21]],[.08,.059,.003],1)
 for y in [-.39,.34]:rod([-.3,y,.05],[.3,y,.05],.043)
 ring(.22,.04,1)
 for j in range(7):
  y=-.48+.145*j
  sweep([[-.27,y,.065],[0,y+.12,.08],[.27,y,.065]],[.021,.049,.021],0 if j%2 else 1,5)
 yield 'fx_surface_ride',1.45

