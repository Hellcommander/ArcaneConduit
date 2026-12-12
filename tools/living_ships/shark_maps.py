"""Bake periodic cord fibres and the six membrane panels from editable patterns."""
import numpy as np
from PIL import Image
from pathlib import Path
dest=Path(__file__).resolve().parent/'output/livingships_task1'
v,u=np.mgrid[0:512,0:512]/511
v=1-v
def write(name,data):
    Image.fromarray(np.clip(data,0,255).astype('uint8')).save(dest/(name+'.png'))
p='scSpaceShark_KittenPod_'
rim=np.exp(-np.minimum.reduce([u,1-u,v,1-v])*90)
branch=np.exp(-70*np.abs(abs(u-.5)-.24*(1-v)-.03*np.sin(14*v)))
line=np.exp(-60*abs(u-.5))
fibre=.5+.5*np.sin(92*u+4*np.sin(v*15+3*u))
light=np.clip(.84*rim+.36*branch+.27*line+.02*fibre,0,1)
rgb=np.stack([27+65*light,90+65*v+84*light,119+56*v+80*light],2)
alpha=100+24*light
write(p+'color',np.dstack([rgb,alpha]))
write(p+'opacity',alpha)
write(p+'glow',light[:,:,None]*[16,192,218])
write(p+'rough',53+28*light+6*fibre)
phase=2*np.pi*(u*5+v*2)
vein=(.5+.5*np.cos(phase+.36*np.sin(2*np.pi*(v*3-u*2))))**10
thread=.5+.5*np.sin(2*np.pi*(27*u-4*v)+.7*np.sin(phase))
rib=(.5+.5*np.cos(2*np.pi*v*4))**9
write('KittenTether_color',np.array([19,46,63])+vein[:,:,None]*[31,128,132]+thread[:,:,None]*[12,21,26]+rib[:,:,None]*[16,22,24])
write('KittenTether_glow',vein[:,:,None]*[5,115,142])
