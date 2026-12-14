import sys,struct,numpy as np
from pathlib import Path
D=Path(__file__).resolve().parent
sys.path.insert(0,str(D.parents[1]/'tools'))
from conduit_aster import co
cs=co.cs

indices={}
for arc in sorted((D.parents[2]/'Data').glob('Starfield - Meshes*.ba2')):
 idx=co.archive_index(arc)
 indices.update({k:(arc,v) for k,v in idx.items() if k.startswith('geometries/') or 'bigbang' in k or 'orionrifle' in k})
def raw(k):
 arc,info=indices[k]
 return co.ba2.extract_one(arc,*info)
def shapes(f):
 def walk(i,base):
  ty,g=f.blocks[i]
  if ty not in ['NiNode','BSGeometry']:return
  o=16+4*struct.unpack_from('<I',g,4)[0]
  t=struct.unpack_from('<13f',g,o)
  M=np.eye(4); M[:3,3]=t[:3]; M[:3,:3]=np.reshape(t[3:12],(3,3))*t[12]
  M=base@M
  if ty=='NiNode':
   for ch in cs.Node.parse(g).children:
    if ch>=0:yield from walk(ch,M)
   return
  name=f.strings[struct.unpack_from('<I',g)[0]]
  at=cs.mesh_slots_at(g)
  k='geometries/'+g[at+17:at+58].decode().replace(chr(92),'/')+'.mesh'
  if k not in indices:return
  m=cs.conduit_slim.Mesh(raw(k))
  pts=(m.positions()@M[:3,:3].T+M[:3,3])*1000
  yield name,pts,m.triangles()
 yield from walk(0,np.eye(4))
f=cs.NifFile(raw('meshes/weapons/bigbang/bigbang_receiver.nif'))
from PIL import Image,ImageDraw,ImageFont
import trimesh
aa=3
fs=1.95
s=trimesh.load(D/'Body.glb',process=False)
big=list(shapes(f))
orion=list(shapes(cs.NifFile(raw('meshes/weapons/orionrifle/orionrifle_grip.nif'))))
new=[(k,m.vertices[:,[0,2,1]]*[1000,-1000,1000]+co.HAND_SHIFT*1000,m.faces) for k,m in s.geometry.items() if k.startswith('grip__')]
canvas=Image.new('RGB',(1200*aa,480*aa),'#111a2a')
draw=ImageDraw.Draw(canvas)
def label(x,y,t,c='#eeeef2',size=20):
 draw.text((x*aa,y*aa),t,font=ImageFont.truetype('arial.ttf',size*aa),fill=c)
label(25,16,'Starfield    /    Grip alignment in the character animation frame',size=25)
label(25,53,'Side view    •    Identical scale    •    Crosses mark the WEAPON origin',size=16,c='#9daebf')
def mask(parts):
 im=Image.new("L",(380*aa,320*aa))
 ink=ImageDraw.Draw(im)
 for n,v,t in parts:
    a=(v[:,1:]*[fs,-fs]+[129,108])*aa
    for tri in a[t]:ink.polygon([tuple(i) for i in tri],fill=255)
 return im
for i,(name,parts,color) in enumerate([('Big Bang',big,'#cba671'),('Orion',orion,'#8c9ec3'),('Arcane Conduit',new,'#5bcada')]):
 x=10+400*i
 panel=Image.new('RGB',(380*aa,320*aa),'#1a2638')
 m=mask(parts)
 panel.paste(color,mask=m)
 d2=ImageDraw.Draw(panel)
 for z in range(0,320,8):
    d2.line((129*aa,z*aa,129*aa,(z+4)*aa),fill='#445066',width=aa)
 for x0,y0,x1,y1 in [(119,108,139,108),(129,98,129,118)]:
    d2.line((x0*aa,y0*aa,x1*aa,y1*aa),fill='#ffffff',width=2*aa)
 canvas.paste(panel,(x*aa,95*aa))
 label(x+16,428,name,color,22)
 for h in (-40,-55):
    pix=np.where(np.asarray(m)[round((108-h*fs)*aa)]>0)[0]
    runs=np.split(pix,np.where(np.diff(pix)>1)[0]+1)
    primary=min((a for a in runs if len(a)>8),key=lambda a:abs(a.mean()/aa-129))
    print(name,h,round((primary.mean()/aa-129)/fs,1))
canvas.resize((1200,480),Image.Resampling.LANCZOS).save(D/'Grip-alignment.png')
