"""Pack a small review sheet at Flux display scale, without normalizing body sizes."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import json,sys
w=Path(__file__).resolve().parents[3]/'Build/FluxConstruct'
root=w/'Backport'
data=json.loads((root/'actors.json').read_text())
examples=[('cat','Cat'),('bearCub','Bear cub'),('bear-brown','Brown bear'),('silverwolf','Silver wolf'),('cat-sabre','Sabre cat'),('FluxDreamGuardian','Guardian'),('FluxShadowWraith','Wraith'),('dragon','Dragon')]
im=Image.new('RGBA',(1180,1190),'#121e29')
pen=ImageDraw.Draw(im)
font=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',16)
pen.text((24,18),'CustomRaceClassCreator',font=ImageFont.truetype('C:/Windows/Fonts/georgia.ttf',28),fill='#f7e9cd')
pen.text((1152,32),'PAPERDOLLS   /   NATIVE SCALE',font=font,fill='#83cebf',anchor='ra')
for i,k in enumerate(['Rest','Step','Side','Strike','Cast']):
    pen.text((233+i*202,80),k,font=font,anchor='mm',fill='#83cebf')
for j,(key,title) in enumerate(examples):
    name=next(k for k in data if k.split('-objs')[0]==key)
    item=data[name]
    img=Image.open(root/item['folder']/'Paperdolls/Eight'/(item['key']+'.png'))
    a,b=img.width//15,img.height//8
    y=101+114*j+max(0,j-3)*27
    pen.line((26,y,1154,y),fill='#334152')
    pen.text((24,y+59),title,font=font,anchor='lm',fill='#f1dfc3')
    for i,(c,r) in enumerate([(14,0),(1,4),(3,2),(6,5),(10,4)]):
        cell=img.crop((a*c,b*r,a*(c+1),b*(r+1)))
        im.alpha_composite(cell,(233+202*i-a//2,y+(106 if j<4 else 174 if j==7 else 132)-b))
im.save(w/'FieldStudy.png')
