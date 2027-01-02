"""Tileable whip maps. U wraps the shaft, V repeats every 20 cm."""
from pathlib import Path
import numpy as np
from PIL import Image
import json, struct, subprocess

def build(work,files):
    n=1024
    v,u=np.indices((n,n),dtype='f')/n
    rng=np.random.default_rng(37)
    grain=rng.normal(0,1,u.shape).astype('f')
    brush=rng.normal(0,1,(n,1)).astype('f')
    def line(x,width):
        return np.clip(1.5-abs((x+.5)%1-.5)/width,0,1)
    def wave(x):
        return np.cos(2*np.pi*x)
    channel=4*u+.32*wave(v)
    rail=line(channel,.064)
    chevron=line(8*v+abs((channel)%1-.5)*.78,.037)
    border=line(channel-.11,.018)+line(channel+.11,.018)
    a,b=wave(16*u+24*v),wave(16*u-24*v)
    braid=np.maximum(a,b)*.65+np.minimum(a,b)*.35
    facet=abs(wave(4*u+v))*.6+abs(wave(3*v-2*u))*.4
    seam=line(8*v,.022)
    trace=rail+chevron*(1-rail)
    gallery=[]
    for mat,base,shade,height,rough in [
        ('solid',(166,164,186),.85-.62*rail+.25*border-.09*seam+.026*brush,
         -.9*rail+.32*border-.55*seam+.035*brush,.31+.19*rail+.045*brush),
        ('smoked',(48,41,59),.78+.26*braid-.3*seam,
         1.25*braid-.85*seam,.63-.16*braid),
        ('enamel',(68,55,81),.93-.26*chevron-.48*rail+.07*border,
         -.42*chevron-.8*rail+.28*border,.21+.16*trace),
        ('crystal',(157,54,248),.48+.52*facet,
         2.5*facet,.27-.16*facet),
        ('energy',(12,200,237),.71+.26*trace+.03*wave(12*v),
         .32*trace,.24-.12*trace)]:
        stem='aw_lash_'+mat+'_'
        color=(shade+.012*grain)[...,None]*np.array(base)
        if mat=='enamel':
            color+=border[...,None]*[118,112,125]+chevron[...,None]*[42,15,67]
        elif mat=='crystal':
            color+=np.maximum(0,(facet-.82)*5)[...,None]*[72,88,24]
        color=np.clip(color,0,255).astype('uint8')
        h=height+.025*grain
        dx,dy=[(np.roll(h,1,i)-np.roll(h,-1,i))*.5 for i in (1,0)]
        normal=np.stack([dx,dy,np.ones_like(dx)],axis=-1)
        normal/=np.linalg.norm(normal,axis=-1,keepdims=True)
        maps={'color':(color,'BC7_UNORM_SRGB',99),
              'normal':(np.round((normal+1)*127.5).astype('uint8'),'BC5_UNORM',83),
              'rough':(np.clip((rough+.017*grain)*255,0,255).astype('uint8'),'BC4_UNORM',80)}
        path='Materials/ArcaneConduit/aw_whip_'+mat+'.mat'
        material=json.loads(files[path])
        for obj in material['Objects']:
            for component in obj.get('Components',[]):
                if component['Type']=='BSMaterial::LayeredEmissivityComponent':
                    data=component['Data']
                    level={'crystal':'2.2','energy':'1.5'}.get(mat,'0')
                    data.update(Enabled='true' if level!='0' else 'false',LuminousEmittance=level)
        files[path]=json.dumps(material,indent=2).encode()
        for suffix,(pixels,fmt,code) in maps.items():
            name=stem+suffix
            src=work/(name+'.png')
            Image.fromarray(pixels).save(src)
            subprocess.run([r'D:\decompilers\DirectXTex\texconv.exe','-nogpu','-y','-nologo',
                '-dx10','-m','0','-f',fmt,'-o',str(work),str(src)],check=True,stdout=subprocess.DEVNULL)
            raw=src.with_suffix('.dds').read_bytes()
            assert raw[:4]==b'DDS ' and struct.unpack_from('<I',raw,128)[0]==code
            assert struct.unpack_from('<I',raw,28)[0]==11
            files['Textures/ArcaneConduit/'+name+'.dds']=raw
            key=('conduit_v3_'+suffix+'.dds').encode()
            new=(name+'.dds').encode()
            assert key in files[path] or new in files[path]
            files[path]=files[path].replace(key,new)
        gallery.append(np.concatenate([color[:320],maps['normal'][0][:160],
            np.repeat(maps['rough'][0][:160,:,None],3,axis=2)],axis=0)[:,:384])
    Image.fromarray(np.hstack(gallery)).resize((960,320),Image.Resampling.LANCZOS).save(work/'Maps.png')

