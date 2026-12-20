from pathlib import Path
import sys,zipfile,json,os
os.environ['OPENBLAS_NUM_THREADS']='1'
import numpy as np
d=Path(__file__).resolve().parent
root=d.parents[2]
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
import anim_offsets_gen as off,ba2_pack as ba,kitten_gaits as g
w=root/'Build/FluxTraversal'
with zipfile.ZipFile(w/'FluxTraversal-MO2.zip') as z,zipfile.ZipFile(root/'Build/FluxSummons/FluxSummons-MO2.zip') as src:
    for k in src.namelist():
        if k.endswith('Main.ba2'):
            (w/'before.ba2').write_bytes(src.read(k))
            (w/'after.ba2').write_bytes(z.read(k))
        else:assert z.read(k)==src.read(k),k
before=dict(ba.read(w/'before.ba2'))
after=dict(ba.read(w/'after.ba2'))
assert before.keys()==after.keys()
names={r['clip'] for r in json.loads((w/'comparison.json').read_text())}
assert len(names)==102
changed=[k for k in before if before[k]!=after[k]]
assert all('animationoffsets' in k.lower() or Path(k).stem.lower() in names for k in changed)
print(len(changed),'changed archive members')
api=off.api()
def pose(k,last):
    member,=[m for m in after if Path(m).name.lower()==k+'.af']
    p=w/'verify.af'
    p.write_bytes(after[member])
    _,tracks,n=g.read_clip(api,w/'summon.rig',p)
    return {b:(ch['Translation'][last][1],ch['Rotation'][last][1]) for b,i,ch in tracks if b!=b'Root'}
for a,b in [('jumprunforward','jumprunforwardfall'),('jumptraversal','jumprunforwardfall'),('jumprunforwardfall','jumprunforwardfallloop'),('jumprunforwardfallloop','jumprunland'),('jumprunland','runforward'),('runforward','jumprunforward'),('ready_runforward_start','runforward'),('relaxed_walkforward_start','walkforward')]:
    x,y=pose(a,-1),pose(b,0)
    shift=max(np.linalg.norm(np.subtract(x[k][0],y[k][0])) for k in x)
    angle=max(2*np.arccos(np.clip(abs(np.dot(x[k][1],y[k][1]))/(np.linalg.norm(x[k][1])*np.linalg.norm(y[k][1])),0,1)) for k in x)
    print(a,b,round(shift*1000,3),'mm',round(np.degrees(angle),3),'degrees')
    assert shift<.001 and angle<.01


# Compare packed metadata directly against the graph's vanilla archive.
import anim_textdata as at
from xml.etree import ElementTree as ET
base='meshes/actors/quadrupedc/animations/'
arc=at.sfpaths.DATA/at.VANILLA
refs={n[1][len(base):]:n for n in at.ba2.iter_names(arc,(base,))}
def read(k):
    n=refs[k]
    return at.ba2.extract_one(arc,n[2],n[3],n[4])
records=off.parse(next(v for k,v in after.items() if 'animationoffsets' in k.lower()))['records']
table={Path(r['path']).name.lower():r for r in records}
assert len(table)==29
checks=contacts=0
for path,data in after.items():
    if not path.lower().endswith('.af'):continue
    k=Path(path).stem.lower()
    if k in ('walkforward','walkbackward','jogforward','runforward'):continue
    metadata=after[path+'x']
    assert metadata==read(k+'.afx'),k
    assert off.header_frames(data)==off.header_frames(read(k+'.af')),k
    checks+=1
    if k.startswith(('melee','fire')):
        xml=ET.fromstring(metadata)
        hits={ev.findtext('name').lower():int(ev.findtext('frame')) for ev in xml.iter('event')}
        markers={name.lower():round(t*30) for t,name in table[k]['E']}
        for tag in (('weaponfire',) if k.startswith('fire') else ('prehitframe','weaponswing','hitframe')):
            assert markers[tag]==hits[tag],(k,tag,markers,hits)
        contacts+=1
assert checks==98 and contacts==20,(checks,contacts)
print('Verified',checks,'reference timelines and',contacts,'attack event sets')
for group in (['idle','ready_idle','relaxed_idle']+['relaxed_idle_flavor0'+str(i) for i in range(1,5)],
              [k for k in names if k.startswith(('melee','fire','critical','stagger'))]):
    for k in group:
        a,b=pose('idle',0),pose(k,0)
        c=pose(k,-1)
        for bone in a:
            if bone==b'Root':continue
            for v in (b,c):
                assert np.linalg.norm(np.subtract(a[bone][0],v[bone][0]))<.001,(k,bone)
                assert abs(np.dot(a[bone][1],v[bone][1]))>.9999,(k,bone)
print('Return-to-idle checks passed')

# Include the editable generator and a compact comparison for every slot.
import csv
rows=json.loads((w/'comparison.json').read_text())
with (w/'comparison.csv').open('w',newline='',encoding='utf-8') as fp:
    out=csv.writer(fp)
    out.writerow(['Slot','Old frames','Base frames','New frames','Base X (m)','Base Y (m)','New X (m)','New Y (m)','New yaw (deg)','Events by frame'])
    for r in sorted(rows,key=lambda r:r['clip']):
        out.writerow([r['clip'],r['old_frames'],r['vanilla_frames'],r['frames'],*r['vanilla_m'][:2],*r['travel_m'][:2],r['heading_deg'],' | '.join(f'{i} {name}' for name,i in r['events'])])
with zipfile.ZipFile(w/'FluxTraversal-Source.zip','w',zipfile.ZIP_DEFLATED) as z:
    for p in [*d.glob('*.py'),d/'README.md',w/'comparison.json',w/'comparison.csv']:
        z.write(p,p.relative_to(root))
with zipfile.ZipFile(w/'FluxTraversal-Source.zip') as z:
    assert z.testzip() is None
    print('Source verified',z.namelist())
