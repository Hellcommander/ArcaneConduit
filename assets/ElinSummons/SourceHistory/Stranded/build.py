import bpy, numpy as np, math,random,sys,json
from pathlib import Path
from math import sin,cos,pi,exp,radians
from mathutils import Vector
D=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
rng=random.Random(45)
bones={}
def bone(n,p,a,b): bones[n]=(p,a,b)
bone('Pelvis',None,(0,0,.9),(0,0,1.02))
bone('Spine','Pelvis',(0,0,1.02),(0,.018,1.245))
bone('Chest','Spine',(0,.018,1.245),(0,-.024,1.437))
bone('Neck','Chest',(0,-.024,1.437),(0,-.102,1.526))
bone('C_Head','Neck',(0,-.102,1.526),(0,-.112,1.71))
bone('Jaw','C_Head',(0,-.109,1.553),(0,-.194,1.491))
skin='skin';shirt='linen';pants='twill';boot='hide';rot='wound'
palette={skin:'938572',shirt:'53605e',pants:'374147',boot:'43352c',rot:'542728','socket':'342222','gum':'48272a','bone':'b6a583','eye':'b7b6a0','iris':'686957','black':'130e10','brass':'8d7750','edge':'635449','sole':'211f1e','nail':'887e68','hair':'332d29'}
V=[];F=[];W=[];M=[];C=[];UV=[]
def mix(a,b,t):
 t=min(1,max(0,t));t=t*t*(3-2*t)
 return {a:1-t,b:t}
def zone(z,bs):
 for a,b,h,w in bs:
  if z>h-w:return mix(b,a,(z-h+w)/(2*w))
 return bs[-1][1]
def torso(z):return zone(z,[('C_Head','Neck',1.519,.026),('Neck','Chest',1.46,.042),('Chest','Spine',1.244,.093),('Spine','Pelvis',1.017,.081)])
def add(v,w,m,c=1):
 V.append(tuple(v));W.append({w:1} if isinstance(w,str) else w);C.append((m,c))
def grid(n,l,fn,m,cut=None,wrap=True):
 start=len(V)
 for j in range(l):
  for i in range(n):fn(i,j)
 for j in range(l-1):
  for i in range(n if wrap else n-1):
   if cut and cut(i,j):continue
   a=start+j*n+i;b=start+j*n+(i+1)%n
   F.append((a,b,b+n,a+n));M.append(m)
   UV.extend([(i/n,j/l),((i+1)/n,j/l),((i+1)/n,(j+1)/l),(i/n,(j+1)/l)])
def oval(w,m,p,r,c=1,n=20,tilt=0):
 def f(i,j):
  a=2*pi*i/n;t=pi*(j/(n//2)-.5)*.998
  x=r[0]*sin(a)*cos(t);y=-r[1]*cos(a)*cos(t);z=r[2]*sin(t)
  add((p[0]+x*cos(tilt)-z*sin(tilt),p[1]+y,p[2]+z*cos(tilt)+x*sin(tilt)),w,m,c)
 grid(n,n//2+1,f,m)
def tube(w,m,pts,r,c=1,n=9):
 def f(i,j):
  t=(Vector(pts[min(j+1,len(pts)-1)])-Vector(pts[max(j-1,0)])).normalized()
  u=t.cross(Vector((0,1,0)) if abs(t.y)<.93 else Vector((1,0,0))).normalized()
  a=2*pi*i/n
  add(Vector(pts[j])+(u*cos(a)+t.cross(u)*sin(a))*(r[j] if isinstance(r,list) else r),w[j] if isinstance(w,list) else w,m,c)
 grid(n,len(pts),f,m)
def loft(rows,m,w,edit=None,n=48,k=4,cut=None):
 rows=np.array(rows,float)
 def f(i,j):
  h=min(j//k,len(rows)-2);t=j/k-h
  a,b,d,e=rows[max(0,h-1)],rows[h],rows[h+1],rows[min(len(rows)-1,h+2)]
  z,x,y,r,s=b+.5*t*(d-a+t*(2*a-5*b+4*d-e+t*(3*(b-d)+e-a)))
  q=2*pi*i/n
  v=(x+r*sin(q),y-s*cos(q),z)
  x,y,z,col=edit(*v,q) if edit else (*v,1)
  add((x,y,z),w(z) if callable(w) else w,m,col)
 grid(n,(len(rows)-1)*k+1,f,m,cut)
def mid(rows):return [(z,0,y,r,s) for z,y,r,s in rows]
def G(t):return exp(-t*t)
def face(x,y,z,a):
 u=abs(x);v=max(0,cos(a));eye=G((u-.032)/.022)*G((z-1.59)/.015)
 brow=G((u-.032)/.03)*G((z-1.608-.15*u)/.009)
 cheek=G((u-.047)/.021)*G((z-1.569)/.012)
 hollow=G((u-.045)/.017)*G((z-1.536)/.028)
 grim=G((u-.026-.44*(1.552-z))/.003)*G((z-1.534)/.027)
 y+=v*(.014*eye-.009*brow-.008*cheek+.013*hollow+.003*grim+.001*sin(693*z+5*sin(35*x))*G((z-1.625)/.017))
 y-=.005*v*G((z-1.604)/.016)*G(x/.016)
 y+=.004*v*G((z-1.516)/.007)*G(x/.031)
 return x,y,z,1-v*(.67*eye+.31*hollow+.3*grim+.23*G((z-1.518)/.013))
H='C_Head';J='Jaw'
loft(mid([(1.471,-.158,.002,.003),(1.477,-.155,.022,.034),(1.489,-.139,.039,.056),(1.502,-.131,.047,.061),(1.516,-.126,.052,.062),(1.526,-.126,.054,.069),(1.541,-.119,.057,.075),(1.558,-.113,.064,.079),(1.577,-.107,.071,.082),(1.59,-.104,.07,.084),(1.611,-.103,.074,.089),(1.637,-.1,.077,.09),(1.665,-.094,.075,.082),(1.693,-.093,.059,.065),(1.709,-.093,.035,.041),(1.714,-.093,.001,.001)]),skin,lambda z:mix(J,H,(z-1.509)/.021),face,112,8)
loft(mid([(1.541,-.195,.003,.003),(1.549,-.199,.013,.012),(1.556,-.2,.015,.016),(1.566,-.195,.011,.014),(1.595,-.172,.013,.016),(1.605,-.174,.014,.016),(1.612,-.179,.016,.007),(1.621,-.17,.014,.005)]),skin,H)
def gap(i,j):
 t=i/32-1;f=j/8
 add((.031*t,-.197+.018*t*t,1.516+(.021*f-.0105)*max(.01,1-t*t)**.54+.0012*sin(5*t)),mix(J,H,(f-.12)/.76),'black',.29)
grid(33,9,gap,'black',wrap=False)
for s in [-1,1]:
 oval(H,skin,(s*.013,-.198,1.551),(.008,.009,.006),.76)
 oval(H,'black',(s*.011,-.205,1.548),(.005,.002,.0027),1,16,.37*s)
 oval(H,'socket',(s*.032,-.174,1.59),(.017,.004,.008),.78)
 oval(H,'eye',(s*.032,-.174,1.59),(.011,.011,.006),.87,32)
 oval(H,'iris',(s*.032,-.1845,1.59),(.0047,.0009,.0046),1,24)
 oval(H,'eye',(s*.032,-.1853,1.59),(.002,.0004,.002),.6)
 for sign in [-1,1]:
  pts=[]
  for i in range(25):
   t=i/24;pts.append((s*(.016+.033*t),-.1785-.0074*sin(pi*t)+.004*t,1.589+.002*t+sign*(.005 if sign>0 else .004)*sin(pi*t)))
  tube(H,skin,pts,[.001+.002*sin(pi*i/24) for i in range(25)],.62)
  if sign<0:tube(H,skin,[(x,y+.0007,z-.005) for x,y,z in pts],.0015,.55)
 oval(H,skin,(s*.071,-.101,1.567),(.011,.016,.029),.82)
 oval(H,rot,(s*.08,-.102,1.568),(.003,.01,.019),1)
 tube(H,skin,[(s*.076,-.102+.011*cos(i*.23),1.569+.023*sin(i*.23)) for i in range(29)],.003,.84)
for sign,w in [(1,H),(-1,J)]:
 pts=[]
 for i in range(41):
  t=i/20-1;pts.append((.031*t,-.198+.018*t*t,1.516+sign*.011*max(.01,1-t*t)**.54+.0012*sin(t*5)))
 tube([mix(J,H,.5+sign*.5*(1-abs(i/20-1)**5)) for i in range(41)],'gum',pts,[.0017+.0024*sin(i*pi/40) for i in range(41)],.63)
 for i in range(-4,5):
  if (i,sign) in [(2,1),(-3,-1),(-2,1)]:continue
  t=i/4.6
  oval(w,'bone',(t*.029,-.197+.017*t*t,1.516+sign*(.007-.003*t*t+rng.uniform(-.001,.001))),(.0032,.002,rng.uniform(.004,.0055)),rng.uniform(.52,.94),14,rng.uniform(-.24,.24))
body=mid([(.91,0,.12,.081),(1.02,.006,.123,.08),(1.093,.015,.115,.074),(1.145,.023,.13,.086),(1.207,.023,.149,.099),(1.27,.02,.155,.109),(1.33,.014,.163,.114),(1.385,.002,.18,.099),(1.416,0,.178,.078),(1.442,-.004,.112,.064),(1.462,-.017,.067,.059),(1.486,-.047,.054,.051),(1.516,-.083,.051,.051),(1.553,-.102,.048,.058)])
def ribs(x,y,z,a):
 t=sin(194*z+abs(x)*44)*G((z-1.222)/.1)*G((abs(x)-.092)/.067)
 v=G((z-1.406-.12*abs(x))/.008)*G((abs(x)-.084)/.063)
 return x+.003*t*sin(a),y-(.005*t+.006*v)*cos(a),z,.89+.1*t+.11*v
skin_start=len(V)
loft(body,skin,torso,ribs,96,7)
def cloth(x,y,z,a):
 h=sin(103*z+4*sin(a*3+z*9))*.003+.002*sin(13*a+8*z)
 if z<1.085:z+=((1.085-z)/.051)**2*(.024*sin(a*6)+.012*sin(21*a)+.007*cos(41*a)+.046*cos(a-1))
 return x+h*sin(a),y-h*cos(a),z-.006*G((z-1.449)/.014),.88+22*h
def tear(i,j):
 a=(i+.5)*2*pi/112
 return j>55 or (j>46+8*cos(a*2)+2*sin(5*a) and (abs(sin(a))>.81 or abs(sin(a))<.63+.01*cos(a))) or ((i-12)/8)**2+((j-26+sin(i)*2)/14)**2<1+.22*sin(j*3+i) or (i>91 and i<99 and abs(j-14)<5+3*sin(i)) or (i%17==2 and j<6+i%7)
startcloth=len(V)
loft([(max(1.034,z),x,y,r+.008,s+.009) for z,x,y,r,s in body[1:10]]+[(1.443,0,0,.118,.017)],shirt,torso,cloth,112,8,tear)
from collections import Counter,defaultdict
edges=Counter()
for poly,m in zip(F,M):
 if m==shirt:
  for i,j in zip(poly,poly[1:]+poly[:1]):edges[tuple(sorted((i,j)))]+=1
adj=defaultdict(list)
for (i,j),num in edges.items():
 if num==1:adj[i].append(j);adj[j].append(i)
for step in range(7):
 changes={}
 for i,lst in adj.items():
  v=Vector(V[i])
  if len(lst)==2:
   changes[i]=v.lerp((Vector(V[lst[0]])+Vector(V[lst[1]]))*.5,.53 if v.z>1.26 else .16)
 for i,v in changes.items():V[i]=tuple(v)
for s in [-1,1]:
 def strap(i,j):
  u=i/12-.5
  x=.104+.046*u
  v=min(j,60-j)
  peak=1.44-(x-.112)*.34
  t=v/30
  z=1.354+(peak-1.354)*sin(t*pi/2)
  y=.004+(.128-.29*x)*(-cos(j*pi/60))*(1-.06*t*t)
  add((s*x,y,z+.007),torso(z),shirt,.92+.06*cos(u*46))
 grid(13,61,strap,shirt,wrap=False)
loft(mid([(.79,0,.07,.049),(.848,0,.147,.102),(.91,0,.165,.119),(.985,0,.15,.103),(1.031,0,.134,.091),(1.034,0,.115,.081)]),pants,'Pelvis')
loft(mid([(.974,0,.155,.107),(.979,0,.157,.109),(1.013,0,.15,.103),(1.017,0,.143,.099)]),boot,'Pelvis')
tube('Pelvis','brass',[(-.032,-.11,.978),(.032,-.11,.978),(.032,-.11,1.013),(-.032,-.11,1.013),(-.032,-.11,.978)],.004)
for s in [-1,1]:
 suffix='.R' if s<0 else '.L'
 A,B,P,T,L,Q=[i+suffix for i in ['UpperArm','ForeArm','Hand','Thigh','Shin','Foot']]
 bone(A,'Chest',(.172*s,0,1.395),(.234*s,-.022,1.105))
 bone(B,A,bones[A][2],(.252*s,-.145,.871))
 bone(P,B,bones[B][2],(.251*s,-.183,.784))
 bone(T,'Pelvis',(.087*s,0,.9),(.11*s,-.047,.49))
 bone(L,T,bones[T][2],(.125*s,.015,.105))
 bone(Q,L,bones[L][2],(.125*s,-.147,.04))
 def arm(z):return zone(z,[('Chest',A,1.425,.042),(A,B,1.105,.061),(B,P,.871,.031)])
 def side(rows):return [(z,s*x,y,r,d) for z,x,y,r,d in rows]
 def muscle(x,y,z,a):
  f=.0024*sin(5*a+z*12)+.001*sin(9*a-4*z)
  return x+sin(a)*f,y-cos(a)*f,z,.91+f*21
 loft(side([(.77,.25,-.18,.014,.024),(.793,.252,-.183,.021,.043),(.831,.25,-.166,.027,.045),(.872,.252,-.145,.025,.031),(.935,.25,-.11,.03,.039),(1.025,.243,-.065,.046,.054),(1.069,.237,-.041,.044,.05),(1.108,.234,-.02,.038,.043),(1.152,.229,-.02,.041,.047),(1.22,.216,-.018,.048,.058),(1.29,.198,-.006,.05,.06),(1.357,.183,-.003,.067,.074),(1.395,.176,0,.065,.076),(1.423,.166,0,.05,.056),(1.441,.155,0,.02,.026),(1.444,.149,0,.001,.001)]),skin,arm,muscle,48,5)
 for j in range(5):
  p=Vector((s*.252,-.213+.019*j,.794+.004*sin(j)))
  if j==4:p=Vector((s*.24,-.201,.843))
  parent=P
  for k in range(3):
   n=['Index','Middle','Ring','Little','Thumb'][j]+str(k+1)+suffix
   q=p+Vector((s*[-.003,-.011,-.014][k],.002*(j-1.7),-[.041,.024,.018][k]))*[1,1.08,.99,.82,1][j]
   if j==4:q=p+Vector((-s*.009,-.012,-.023))
   bone(n,parent,p.copy(),q.copy())
   r=[.010,.009,.0076][k]*(1.18 if j==4 else 1)
   tube(n,skin,[p,p.lerp(q,.4),q],[r,r*.91,r*.87],.85,14)
   oval(n,skin,q,(r*.92,)*3,.72,14)
   if k==2:oval(n,'nail',q+Vector((.005*s,0,.004)),(.003,.005,.007),.77,12,-s*.6)
   p=q;parent=n
 def leg(z):return zone(z,[('Pelvis',T,.908,.089),(T,L,.49,.068),(L,Q,.105,.035)])
 def fold(x,y,z,a):
  f=(.006*sin(119*z+3*sin(3*a+z*8))+.003*sin(201*z-3*a))*(.34+G((z-.5)/.065)+G((z-.23)/.052)+G((z-.81)/.074))
  return x+f*sin(a),y-f*cos(a),z,.86+f*23
 loft(side([(.17,.125,0,.053,.05),(.206,.125,0,.061,.061),(.25,.126,.006,.065,.064),(.354,.12,.003,.07,.077),(.436,.113,-.029,.063,.069),(.49,.11,-.047,.064,.074),(.553,.107,-.034,.065,.073),(.68,.096,-.019,.082,.092),(.789,.091,0,.092,.108),(.876,.082,0,.084,.108),(.922,.071,0,.074,.092)]),pants,leg,fold,56,6)
 for m,rows in [('sole',[(.003,-.057,.071,.15),(.012,-.057,.076,.153),(.034,-.057,.076,.153),(.041,-.057,.071,.15)]),(boot,[(.036,-.057,.073,.15),(.065,-.057,.074,.147),(.086,-.054,.068,.133),(.111,-.014,.059,.093),(.143,.004,.056,.069),(.196,.005,.062,.069),(.207,.004,.067,.076),(.218,.004,.065,.071)])]:
  loft([(z,s*.125,y,r,d) for z,y,r,d in rows],m,leg)
 for i in range(6):
  y=-.132+.014*i;z=.097+i*.012
  for h in (-1,1):tube(Q,'edge',[(s*.125-.036*h,y,z),(.125*s,y+.002,z+.012),(.125*s+.036*h,y+.014,z+.012)],.003)
 for j in range(5):
  oval(Q,'sole',(.125*s,-.173+.054*j,.006),(.063,.018,.006),.74)
for s in [-1,1]:
 for i in range(1):
  z=1.008
  tube('Pelvis','edge',[(s*.018,-.107,z-.008),(s*.018,-.108,z)],.0013) if i==0 else None
bpy.ops.object.armature_add(enter_editmode=True)
rig=bpy.context.object;rig.name='Stranded'
eb=rig.data.edit_bones;eb.remove(eb[0])
for name,(parent,a,b) in bones.items():
 u=eb.new(name);u.head=a;u.tail=b
 if parent:u.parent=eb[parent]
 u.align_roll(Vector((0,1,0)))
bpy.ops.object.mode_set(mode='OBJECT')
mesh=bpy.data.meshes.new('Castaway')
mesh.from_pydata(V,[],F);mesh.update()
ob=bpy.data.objects.new('Castaway',mesh);scene.collection.objects.link(ob)
ob.parent=rig;ob.modifiers.new('Deform','ARMATURE').object=rig
groups={k:ob.vertex_groups.new(name=k) for k in bones}
for i,w in enumerate(W):
 for k,v in w.items():
  if v>0:groups[k].add([i],v,'REPLACE')
uv=mesh.uv_layers.new()
uv.data.foreach_set('uv',np.array(UV,'f').ravel())
x,y,z=np.array(V).T
X=np.stack([x,y,z],axis=1)
gen=np.random.default_rng(41)
def noise(fr):
 result=np.zeros(len(x))
 for i in range(7):result+=np.sin(X@gen.normal(size=3)*fr+gen.uniform(0,6.28))
 return result*.54
mask=np.array([m==skin for m,c in C])
rgb=np.array([tuple(bytes.fromhex(palette[m])) for m,c in C])/255
rgb*=np.array([c for m,c in C])[:,None]
rgb*=(.97+.048*noise(63)+.052*noise(187)+.033*noise(483)+.035*gen.normal(size=len(x)))[:,None]
stain=np.maximum(0,noise(52)*.53+noise(172)*.25+.22*noise(443)-.22)
for cx,cy,cz,r in [(-.043,-.17,1.548,.041),(.029,-.17,1.598,.025),(.18,-.048,1.368,.085),(-.24,-.083,1.064,.059),(.082,-.07,1.212,.124),(0,-.19,1.495,.034)]:
 stain+=np.exp(-((x-cx)**2+(y-cy)**2+(z-cz)**2)/r**2)*1.6
scalp=(z>1.63+.037*np.cos(29*x)-.35*(y+.18)+.005*noise(116))&(z>1.588)&mask
rgb[scalp]*=(.63+.035*gen.normal(size=scalp.sum()))[:,None]
stain[np.array([m in ['eye','iris','bone','gum'] for m,c in C])]=0
rgb*=np.exp(-np.outer(stain*np.where(mask,.84,.52),[.28,.63,.53]))
rgb=np.clip(rgb,0,1)**2.2
attr=mesh.color_attributes.new(name='COLOR_0',type='FLOAT_COLOR',domain='POINT')
attr.data.foreach_set('color',np.column_stack((rgb,np.ones(len(x)))).astype('f').ravel())
mesh.color_attributes.active_color_index=0
for m in palette:
 mat=bpy.data.materials.new(m);mat.use_nodes=True;mesh.materials.append(mat)
 nt=mat.node_tree;bs=nt.nodes.get('Principled BSDF')
 bs.inputs['Roughness'].default_value=.36 if m in ['eye','iris'] else .78
 vc=nt.nodes.new('ShaderNodeVertexColor');vc.layer_name='COLOR_0';vc.location=(-600,120)
 nt.links.new(vc.outputs[0],bs.inputs['Base Color'])
 if m in [skin,pants,shirt,boot]:
  size=512
  yy,xx=np.mgrid[:size,:size]
  a=gen.normal(0,.044,(size,size))
  if m in [shirt,pants]:a+=.085*np.sin((xx+yy)*pi/2)
  a+=.02*np.sin(xx*pi/8)*np.sin(yy*pi/16)
  im=bpy.data.images.new(m+' grain',size,size)
  im.colorspace_settings.name='Non-Color'
  im.pixels.foreach_set(np.stack([.5+np.roll(a,1,1)-a,.5+np.roll(a,1,0)-a,np.ones_like(a)*.99,np.ones_like(a)],axis=-1).astype('f').ravel())
  im.pack()
  tex=nt.nodes.new('ShaderNodeTexImage');tex.image=im;tex.location=(-850,-230)
  norm=nt.nodes.new('ShaderNodeNormalMap');norm.location=(-485,-240)
  norm.inputs['Strength'].default_value=.45
  nt.links.new(tex.outputs[0],norm.inputs['Color']);nt.links.new(norm.outputs[0],bs.inputs['Normal'])
for poly,m in zip(mesh.polygons,M):poly.use_smooth=True;poly.material_index=list(palette).index(m)
scene.render.fps=24;scene.frame_start=0;scene.frame_end=96
from mathutils import Euler,Matrix
for frame in range(0,97,2):
 t=frame*pi/48;reach=(.5-.5*cos(t))**2
 def pose(k,a=0,b=0,c=0):
  pb=rig.pose.bones[k];r=pb.bone.matrix_local.to_3x3()
  q=(r.transposed()@Euler(tuple(map(radians,[a,b,c]))).to_matrix()@r).to_quaternion()
  if pb.rotation_quaternion.dot(q)<0:q.negate()
  pb.rotation_quaternion=q;pb.keyframe_insert('rotation_quaternion',frame=frame)
 pose('Spine',5+5*reach,2*sin(t),3*sin(t))
 pose('Chest',4+2*sin(2*t),-2*sin(t),-5*reach)
 pose('Neck',2,-6+3*sin(t),7*cos(t))
 pose(H,-7-8*reach+3*sin(3*t),-5,6*sin(t+.3))
 pose(J,2+8*reach+3*sin(2*t))
 for s in [-1,1]:
  side='.R' if s<0 else '.L'
  pose('UpperArm'+side,-17-40*reach-12*s*reach+4*sin(t+s),-6*s,-s*6)
  pose('ForeArm'+side,-10-6*reach+5*sin(2*t+s),3*s)
  pose('Hand'+side,14+12*reach+5*sin(t),s*5)
  for j,n in enumerate(['Index','Middle','Ring','Little','Thumb']):
   for k in range(1,4):pose(n+str(k)+side,0,s*(6+2*j+5*sin(t+j)-6*reach) if j<4 else -s*(6+5*reach+2*sin(t)),0)
  pose('Thigh'+side,-s*2)
  pose('Shin'+side,s*2)
 rig.pose.bones['Pelvis'].location.x=.015*sin(t)
 rig.pose.bones['Pelvis'].keyframe_insert('location',frame=frame)
scene.frame_set(0)
bpy.ops.object.select_all(action='DESELECT');ob.select_set(True);rig.select_set(True)
bpy.context.view_layer.objects.active=rig
bpy.ops.wm.save_as_mainfile(filepath=str(D/'Stranded.blend'))
bpy.ops.export_scene.gltf(filepath=str(D/'Stranded.glb'),use_selection=True,export_format='GLB',export_animations=True,export_animation_mode='SCENE',export_vertex_color='ACTIVE',export_frame_range=False)
exec((D/'render.py').read_text())
