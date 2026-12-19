"""Prepare authoring candidates only. The review report never activates an in-game asset."""
from shapes import *
import itertools
from scipy.spatial.transform import Rotation
root=Path('FreshStudies')
def mask(v,f,axes):
 im=Image.new('1',(96,96));draw=ImageDraw.Draw(im)
 p=np.rint((v[:,axes]+.5)*89+3).astype(int)
 for tri in p[f]:draw.polygon([tuple(x) for x in tri],fill=1)
 return np.asarray(im)
def projections(v,f):
 normalized=(v-(v.min(0)+v.max(0))/2)/np.ptp(v,axis=0)
 return [mask(normalized,f,a) for a in [[0,2],[1,2],[0,1]]]
def target(name):
 for n,size in build():
  if n==name:return tm.util.concatenate([m for m,c in A]),size
  A.clear()
 raise KeyError(name)
def clean(m):
 m.update_faces(m.nondegenerate_faces(height=1e-6)&m.unique_faces())
 m.remove_unreferenced_vertices()
 # Connect by coincident position, including UV seams. Keep substantial detached features.
 _,inverse=np.unique(m.vertices.round(6),axis=0,return_inverse=True)
 edges=inverse[m.edges]
 import scipy.sparse as sp
 _,labels=sp.csgraph.connected_components(sp.coo_matrix((np.ones(len(edges)),edges.T),shape=(inverse.max()+1,)*2),directed=False)
 ids=labels[inverse[m.faces[:,0]]]
 areas=np.bincount(ids,weights=m.area_faces)
 m.update_faces(areas[ids]>.003*areas.sum());m.remove_unreferenced_vertices()
 return m
def orient(m,goal):
 goalm=projections(goal.vertices,goal.faces);best=None
 # Evaluate the principal source axes against the intended spell envelope.
 raw=projections(m.vertices,m.faces)
 for M in Rotation.create_group('O').as_matrix().round():
  v=m.vertices@M.T
  aspect=np.ptp(v,axis=0)/goal.extents
  if aspect.max()/aspect.min()>2.4:continue
  scores=[]
  for j,axes in enumerate([[0,2],[1,2],[0,1]]):
   a,b=abs(M[axes]).argmax(1)
   r=raw[{(0,2):0,(1,2):1,(0,1):2}[tuple(sorted([a,b]))]]
   if a>b:r=r.T
   if M[axes[0],a]<0:r=np.fliplr(r)
   if M[axes[1],b]<0:r=np.flipud(r)
   scores.append(float((r&goalm[j]).sum()/(r|goalm[j]).sum()))
  score=float(np.mean(scores)-.08*np.log(aspect.max()/aspect.min()))
  if best is None or score>best[0]:best=(score,M,scores)
 return best
def prepare(name):
 p=root/(name+'.glb')
 meta=json.loads((root/(name+'.json')).read_text())
 assert meta['stem']==name
 goal,size=target(name)
 m=clean(mesh_edit.load(p));best=orient(m,goal)
 rpt=dict(subject=name,sha256=hashlib.sha256(p.read_bytes()).hexdigest(),faces=len(m.faces),status='needs different silhouette')
 if best:
  score,M,scores=best;rpt.update(score=score,view_iou=scores)
  if score>=.47 and min(scores)>.24 and len(m.faces)<19000:
   v=m.vertices@M.T
   v=(v-(v.max(0)+v.min(0))/2)/np.ptp(v,axis=0)
   if name=='proj_spectral_needle':v[:,:2]*=np.clip(1-.57*np.maximum(v[:,2],0)*2,.43,1)[:,None]
   if name=='fx_flail_core':
    radius=np.linalg.norm(v,axis=1,keepdims=True)
    v*=.72+.28*.50/np.maximum(radius,.25)
   if name=='fx_electric_charge':
    angle=.34*v[:,2]
    v[:,0],v[:,1]=v[:,0]*np.cos(angle)-v[:,1]*np.sin(angle),v[:,1]*np.cos(angle)+v[:,0]*np.sin(angle)
   if name=='fx_chain_link':
    v[:,1]*=.89
   if name=='fx_anchor_swing':
    v[:,1]*=.94+.05*np.cos(v[:,2]*np.pi*2)
   v*=goal.extents/goal.extents.max()
   v-=(v.min(0)+v.max(0))/2;v*=size/np.ptp(v,axis=0).max()
   m.vertices=v@rot('x',-pi/2).T
   m._cache.clear()
   assert np.isfinite(m.vertices).all()
   out=root/(name+'-edited.glb');m.export(out)
   reread=mesh_edit.load(out);assert len(reread.faces)==len(m.faces)
   mesh_edit.preview(reread,root/(name+'-edited-views.png'))
   rpt.update(status='inspect edited candidate',candidate=out.name)
 (root/(name+'-review.json')).write_text(json.dumps(rpt,indent=2))
 print(rpt)
if __name__=='__main__':prepare(sys.argv[1])

def replace_if_close(name,parts):
 # Never substitute a procedural model for a missing or rejected TRELLIS output.
 base='fx_chain_link' if name=='fx_chain_span' else name
 report=root/(base+'-review.json')
 if not report.exists():return None
 r=json.loads(report.read_text())
 if 'candidate' not in r:return None
 p=root/r['candidate']
 if hashlib.sha256((root/(base+'.glb')).read_bytes()).hexdigest()!=r['sha256']:raise ValueError('outdated review')
 m=mesh_edit.load(p);m.vertices=m.vertices@rot('x',pi/2).T
 parts.clear()
 if name=='fx_chain_span':
  if len(m.faces)*8>21000:return None
  for i in range(8):put(m.copy(),0,rot('z',i*pi/2),(0,0,(i-3.5)*.117))
 else:put(m,0)
 return str(p)
