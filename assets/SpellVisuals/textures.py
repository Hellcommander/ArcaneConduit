from pathlib import Path
import numpy as np
import json,zlib,subprocess,sys
from PIL import Image
root=Path(__file__).resolve().parents[3]
out=root/'Build/SpellVisuals'
png=out/'png'
sub='ArcaneConduit/Runes'
mat=out/'Data/Materials'/sub
dds=out/'Data/Textures'/sub
for p in (png,mat,dds): p.mkdir(exist_ok=True,parents=True)
template=(Path(__file__).with_name('energy.template')).read_text()
jobs=json.loads((out/'jobs.json').read_text())
if '--missing' in sys.argv:
    jobs=[j for j in jobs if any(not (dds/(j['tag']+'_'+k+'.dds')).exists() for k in 'cner')]
    if not jobs:sys.exit(0)
v,u=(np.mgrid[:128,:128]+.5)/128
v=v*4
lane=v.astype(int)
y=v-lane-.5
def save(tag,suffix,value):
    Image.fromarray(np.clip(value*255,0,255).astype('uint8')).save(png/f'{tag}_{suffix}.png',compress_level=1)
for j in jobs:
    tag=j['tag']
    rng=np.random.default_rng(int(tag[1:],16)+int(tag.startswith('h')))
    color=np.array(j['color'])
    phase=rng.uniform(0,6.28,4)[lane]
    a=2*np.pi*(u*rng.integers(2,8,4)[lane])+phase
    wave=y-.21*np.sin(a)
    veins=np.exp(-380*wave**2)+.6*np.exp(-610*(wave+.34*np.sin(a))**2)
    ticks=np.maximum(0,np.cos(3*a+np.abs(y)*11))**9
    light=np.clip(.16+.28*np.cos(y*4)**2+.63*veins+.34*ticks,0,1)
    save(tag,'c',color*(.28+.7*light[:,:,None])+.32*veins[:,:,None])
    save(tag,'e',light)
    save(tag,'r',.72-.55*light)
    dy,dx=np.gradient(light)
    save(tag,'n',np.stack([.5-dx*.58,.5+dy*.58,np.ones_like(dx)],axis=2))
    raw=template
    for i,obj in enumerate(json.loads(template)['Objects']):
        old=obj.get('ID')
        if old:raw=raw.replace(old,'res:%08X:'%zlib.crc32(tag.encode()+bytes([i]))+':'.join(old.split(':')[2:]))
    for k,s in [('color','c'),('normal','n'),('rough','r'),('opacity_energy','e')]:
        raw=raw.replace('conduit_v3_'+k+'.dds','Runes\\\\'+tag+'_'+s+'.dds')
    data=json.loads(raw.replace('conduit_v3',tag))
    data['Filename']=fr'MATERIALS\ArcaneConduit\Runes\{tag}.mat'
    for obj in data['Objects']:
        for comp in obj.get('Components',[]):
            d=comp['Data']
            if 'FirstLayerTint' in d:
                d['FirstLayerTint']['Data']['Value']['Data'].update({k:f'{x:.5f}' for k,x in zip('xyz',color)})
            if 'MaterialOverallAlpha' in d:d['MaterialOverallAlpha']='0.48' if j.get('hazard') else '0.78'
    (mat/(tag+'.mat')).write_text(json.dumps(data,indent=2))
for key,fmt in [('c','BC7_UNORM_SRGB'),('n','BC5_UNORM'),('e','BC4_UNORM'),('r','BC4_UNORM')]:
    files=out/f'{key}.txt'
    files.write_text(''.join(j['tag']+'_'+key+'.png\n' for j in jobs))
    with (out/f'{key}.log').open('w') as log:
        subprocess.run([sys.argv[1],'-nologo','-nogpu','-singleproc','-y','-dx10','-m','0','-f',fmt,*(['-srgb','-bc','q'] if key=='c' else []),'-o',dds,'-flist',files],cwd=png,stdout=log,stderr=subprocess.STDOUT,check=True)
    print(key,flush=True)


