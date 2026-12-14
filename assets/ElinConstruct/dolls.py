"""Bake animated 3D poses in south, west, east and north order at native CRCC dimensions."""
from pathlib import Path
import ctypes as ct,sys,json,numpy as np
from PIL import Image
E=Path(sys.argv[1])
out=Path(__file__).resolve().parents[3]/'Build/ElinConstruct'
render=ct.CDLL(str(out/'raster.dll')).render
render.argtypes=[ct.c_int]*3+[ct.c_void_p]*4
render.restype=None
resolve=ct.CDLL(str(out/'raster.dll')).resolve
resolve.argtypes=[ct.c_int,ct.c_int,ct.c_void_p,ct.c_void_p,ct.c_int,ct.c_void_p]
resolve.restype=None
def ramps(colors):
    # Cluster nearby source materials before expanding them into shade ramps.
    tones,counts=np.unique((colors/12).round().astype(int)*12,axis=0,return_counts=True)
    selected=[]
    for col in tones[np.argsort(-counts)]:
        if max(col)<54 or any(np.linalg.norm(col-c)<57 for c in selected):continue
        selected.append(col)
        if len(selected)==9:break
    result=[[31,24,38],[53,41,53],[255,241,206],[231,248,250]]
    for c in selected:
        for scale,bias in [(.41,[8,5,19]),(.69,[3,4,13]),(.96,[0,3,7]),(1.19,[9,5,4])]:
            result.append(scale*c+bias)
    return np.ascontiguousarray(np.clip(result,0,255),dtype='f4')
root=out/'Backport'
subset=set(sys.argv[2:])
catalog=json.loads((root/'actors.json').read_text()) if subset else {}
for p in sorted((out/'Samples').glob('*.npz'))+sorted((out/'Bestiary').glob('*.npz')):
    src=np.load(p)
    key=str(src['key'])
    if subset and key.split('-objs')[0] not in subset:continue
    catalog.pop(p.stem,None)
    variant=p.stem[4:] in ('ClayGolem','CrystalSkeleton','DreamGuardian','StoneWraith','BloodThrall','Ghoul','LesserDemon')
    folder='Variants/'+p.stem if variant else 'Overlay'
    if p.parent.name=='Bestiary':folder='Bestiary'
    target=root/folder
    walk=target/'Actor/PCC/crcc'/('pcc_body_'+key+'.png')
    act=target/'Paperdolls/Anim'/('anim_'+key+'.png')
    for file in (walk,act):file.parent.mkdir(exist_ok=True,parents=True)
    meta=(E/'Paperdolls/Anim'/act.with_suffix('.json').name).read_bytes()
    act.with_suffix('.json').write_bytes(meta)
    w,h=json.loads(meta)['cell']
    pad=0 if w==h else 2
    sheet=Image.new('RGBA',((w+2*pad)*4,h*4))
    actions=Image.new('RGBA',(w*10,h*4))
    xyz=src['xyz'].copy()
    # Preserve foot height across poses and align each rig on its own centre.
    x,y,z=xyz.transpose(2,0,1)
    poses=np.array([np.stack((a,-z-.13*b,-b+.13*z),axis=-1) for a,b in ((x,y),(y,-x),(-y,x),(-x,-y))])

    diagonal=target/'Paperdolls/Eight'/(key+'.png')
    diagonal.parent.mkdir(exist_ok=True,parents=True)
    # Positive image x points right. Rows are S W E N SE SW NE NW.
    q=.5**.5
    poses=np.concatenate((poses,np.array([np.stack((a,-z-.13*b,-b+.13*z),axis=-1) for a,b in (
        ((x-y)*q,(x+y)*q),((x+y)*q,(y-x)*q),((-x-y)*q,(x-y)*q),((y-x)*q,(-x-y)*q))])))
    size=2
    # Take only the original standing height, never source pixels or motion.
    ow,oh=w,h
    original=Image.open(E/'Actor/PCC/crcc'/walk.name)
    boxes=[original.crop((0,k*h,w+2*pad,(k+1)*h)).getbbox() for k in range(4)]
    target_px=max(bottom-top for left,top,right,bottom in boxes)
    if variant:target_px={'ElinGhoul':81,'ElinCrystalSkeleton':100,'ElinDreamGuardian':115,
        'ElinBloodThrall':94,'ElinLesserDemon':95,'ElinStoneWraith':144,'ElinClayGolem':137}[p.stem]
    span=float(2*np.abs(poses[...,0]).max())
    vertical=float(np.ptp(poses[...,1]))
    stance=max(float(np.ptp(r[14,:,1])) for r in poses[:4])
    scale=min(target_px/stance,246/span,246/vertical)
    w,h=[int(np.ceil((dim*scale+10)/8)*8) for dim in (span,vertical)]
    full=Image.new('RGBA',(w*15,h*8))
    shrink=min(1,ow/w,oh/h)
    fw,fh=round(w*shrink),round(h*shrink)
    poses*=size*scale
    poses[...,0]+=size*w*.5
    poses[...,1]+=size*(h-4)-poses[...,1].max()
    tri=np.ascontiguousarray(src['tri'],dtype='i4')
    rgb=np.ascontiguousarray(src['rgb'],dtype='f4')
    ramp=ramps(rgb)
    for j,row in enumerate(poses):
        hashes=[]
        for i,v in enumerate(row):
            v=np.ascontiguousarray(v,dtype='f4')
            buf=np.zeros((size*h,size*w,4),np.uint8)
            render(w*size,h*size,len(tri),v.ctypes.data,tri.ctypes.data,rgb.ctypes.data,buf.ctypes.data)
            native=np.zeros((h,w,4),np.uint8)
            resolve(w,h,buf.ctypes.data,ramp.ctypes.data,len(ramp),native.ctypes.data)
            frame=Image.fromarray(native)
            l,t,r,b=frame.getbbox()
            assert l*t>0 and r<w and b<h
            hashes.append(frame.tobytes())
            full.paste(frame,(i*w,j*h))
            if j>=4 or i==14:continue
            if shrink<1:frame=frame.resize((fw,fh),Image.Resampling.NEAREST)
            x0,y0=(ow-fw)//2,(j+1)*oh-fh
            if i<4:sheet.paste(frame,(i*(ow+2*pad)+pad+x0,y0))
            else:actions.paste(frame,((i-4)*ow+x0,y0))
        for a,b in ((0,4),(4,8),(8,12),(12,14)):
            assert len(set(hashes[a:b]))==b-a,(p,j,a)
    for i in range(15):
        assert len({full.crop((i*w,j*h,(i+1)*w,(j+1)*h)).tobytes() for j in range(8)})==8,(p,i)
    full.save(diagonal,compress_level=3)
    sheet.save(walk)
    actions.save(act)
    assert not any(c['key']==key and c['folder']==folder for c in catalog.values())
    catalog[p.stem]=dict(key=key,folder=folder,cell=[ow,oh],atlas=[w,h],targetHeight=target_px,standingHeight=round(stance*scale))
assert len(catalog)>=17
catalog=dict(sorted(catalog.items()))
(root/'actors.json').write_text(json.dumps(catalog,indent=2))
print(len(catalog),'rigs',sum(v['folder']=='Overlay' for v in catalog.values()),'direct replacements')

