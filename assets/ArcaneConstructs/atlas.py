from pathlib import Path
from PIL import Image,ImageDraw
import json
w=Path(__file__).resolve().parents[3]/'Build/FluxConstruct'
root=w/'Backport'
actors=json.loads((root/'actors.json').read_text())
atlas=Image.new('RGBA',(10*108,12*111),'#152133')
pen=ImageDraw.Draw(atlas)
for i,(name,item) in enumerate(actors.items()):
    im=Image.open(root/item['folder']/'Paperdolls/Eight'/(item['key']+'.png'))
    x=i%10*108;y=i//10*111
    width=im.width//15
    height=im.height//8
    frame=im.crop((width,4*height,width*2,5*height))
    frame.thumbnail((104,96),Image.Resampling.NEAREST)
    atlas.alpha_composite(frame,(x+(108-frame.width)//2,y+96-frame.height))
    pen.text((x+54,y+102),name.split('-objs')[0].removeprefix('Flux'),anchor='mm',fill='#c5d5e8')
atlas.save(w/'Bestiary.png')
