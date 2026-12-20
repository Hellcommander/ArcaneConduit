from pathlib import Path
import sys,struct,json,re,zipfile,numpy as np
from PIL import Image,ImageDraw,ImageFont
D=Path(__file__).resolve().parent
root=D.parents[2]
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
import sf_mesh_weights as sw
src=root/'Build/FluxMotion'
o=src/'Digits'
base='meshes/actors/fluxstonegolem/'
files={base+'characterassets/'+p.name:p for p in [o/'skeleton.rig',o/'skeleton.nif']}
qa=json.loads((o/'qa.json').read_text())
assert len(qa)==102 and max(row['max_error'] for row in qa.values())<1e-5
assert 'Digit wrist checks complete' in (o/'wrist.log').read_text()
for k in qa:
    path=base+'animations/'+k+'.af'
    files[path]=o/path
marrow='--ossuary' in sys.argv
extra=['FluxSkeletonWarrior','FluxCrystalSkeleton'] if marrow else []
for name in ['FluxClayGolem','FluxIronGolem','FluxStoneGolem']+extra:
    raw=(o/(name+'.glb')).read_bytes()
    doc=json.loads(raw[20:20+struct.unpack_from('<I',raw,12)[0]])
    assert len(doc['skins'][0]['joints'])==40
    key=base+'mesh/'+(name+'_body/').lower()+(name+'_body.nif').lower()
    files[key]=o/key
    body=(o/key).read_bytes()
    ref,=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',body)
    geom='geometries/'+ref.decode().replace(chr(92),'/')+'.mesh'
    files[geom]=o/geom
    v=files[geom].read_bytes()
    s=sw.check(v)
    n=s['n_verts']
    ni=struct.unpack_from('<I',v,4)[0]
    assert ni%3==0 and np.frombuffer(v,'<u2',ni,8).max()<n<65536
    a=np.frombuffer(v,'<u2',s['n_weights']*2,s['weights_at']+4).reshape(n,-1,2)
    assert np.max(abs(a[:,:,1].sum(1,dtype=int)-65535))<=3
    assert set(a[:,:,0][a[:,:,1]>0].tolist())==set(range(35))
    print(name,n,ni//3)
assert len(files)==110+2*len(extra)
if marrow:
    assert 'Digit wrist checks complete' in (o/'wrist9.log').read_text()
    for model in extra:
        assert model+' 8720 joint checks passed' in (o/'joints.log').read_text()
    prior=src/'FluxMotion-v8-MO2.zip'
    if prior.exists():
        with zipfile.ZipFile(prior) as z:
            assert len(z.namelist())==110
            for key in z.namelist():assert files[key].read_bytes()==z.read(key),key
        print('All 110 v8 assets unchanged')

for p in o.glob('*.npz'):
    with np.load(p) as a:
        m=a['new']
        assert m.shape[1]==40
        if p.stem in ['idle','ready_idle','walkforward','walkbackward','jogforward','runforward']:
            assert np.allclose(m[0,20:],m[-1,20:],atol=.001),p
        if p.stem=='meleeattack_claw01':
            for i in range(20,40):
                h=18 if i<30 else 19
                assert np.allclose(m[15,i],m[15,h],atol=1e-4)
                assert np.linalg.norm(m[0,i]-m[0,h])>.1
frames=[Image.open(o/'curl'/('%03d.png'%j)).convert('RGB') for j in range(45)]
frames[0].save(o/'GripCycle.webp',save_all=True,append_images=frames[1:],duration=[66,67,67]*15,loop=0,quality=92)
sheet=Image.new('RGB',(1046,456),'#191f27')
draw=ImageDraw.Draw(sheet)
for i,(key,title) in enumerate([('Palm9','Relaxed grip'),('Palm15','Impact')]):
    draw.text((i*526+16,9),title,font=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',21),fill='#c1e7dc')
    sheet.paste(Image.open(o/('current'+key+'.png')),(526*i,42))
sheet.save(o/'FingerMotion.png')
def archive(tag,items):
    p=src/(('FluxMotion-v9-' if marrow else 'FluxMotion-v8-')+tag+'.zip')
    with zipfile.ZipFile(p,'w',zipfile.ZIP_DEFLATED,compresslevel=3) as z:
        for k,v in items.items():z.write(v,k)
    with zipfile.ZipFile(p) as z:
        assert len(z.namelist())==len(items)
        for k,v in items.items():assert z.read(k)==v.read_bytes()
    print(p.name,len(items),p.stat().st_size)
archive('MO2',files)
paths=[D/k for k in ['digits.py','digit_preview.py','digit_release.py','stone_export.py','motion_library.py','wrist_check.py','Digits.md']]
paths.extend([src/'skeleton.rig',src/'verification.json',o/'qa.json',o/'wrist.log',o/'FingerMotion.png',o/'GripCycle.webp'])
for glob in ['Flux*Golem.json','Flux*Surface_*.png']:paths.extend(src.glob(glob))
for glob in ['*.npz','*.blend','*.glb','*.json']:paths.extend(o.glob(glob))
if marrow:
    oss=root/'Build/FluxOssuary'
    frames=[]
    sheet=Image.new('RGB',(1046,916),'#171c22')
    draw=ImageDraw.Draw(sheet)
    for i,(key,title) in enumerate([('Warrior','Skeleton Warrior'),('Crystal','Crystal Skeleton')]):
        for j,(pose,desc) in enumerate([('9','Rest'),('15','Strike')]):
            x,y=i*526,j*460
            draw.text((x+16,y+9),title+'    /    '+desc,font=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',21),fill='#ace2e9' if i else '#e5cfaf')
            sheet.paste(Image.open(o/(key+pose+'.png')),(x,y+42))
    sheet.save(o/'SkeletonHands.png')
    for j in range(45):
        frame=Image.new('RGB',(1046,414),'#171c22')
        for i,key in enumerate(['Warrior','Crystal']):
            frame.paste(Image.open(o/(key+'Curl')/('%03d.png'%j)),(526*i,0))
        frames.append(frame)
    frames[0].save(o/'SkeletalGrip.webp',save_all=True,append_images=frames[1:],duration=[66,67,67]*15,loop=0,quality=92)
    assert Image.open(o/'SkeletalGrip.webp').n_frames==45
    paths.extend([D/'marrow.py',D/'marrow_check.py',o/'joints.log',o/'wrist9.log',o/'SkeletalGrip.webp',o/'SkeletonHands.png'])
    for model in extra:
        paths.append(oss/(model+'.json'))
        paths.extend(oss.glob(model+'_*Surface_*.png'))
archive('Source',{p.relative_to(root).as_posix():p for p in paths})
