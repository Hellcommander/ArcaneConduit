"""Pack prior generated atlases from Build/ElinConstruct/PreviousRigs next to new models."""
from pathlib import Path
from PIL import Image,ImageDraw
w=Path(__file__).resolve().parents[3]/'Build/ElinConstruct'
out=Image.new('RGBA',(1100,760),'#263341')
pen=ImageDraw.Draw(out)
for i,title in enumerate(['PREVIOUS','FRONT','TURN','SIDE','BACK']):
    pen.text((110+220*i,22),title,anchor='mm',fill='#c3d5dd')
for j,key in enumerate(['orc-warrior','ent-cold','ent-fire']):
    for i,row in enumerate([0,0,4,2,3]):
        src=w/('PreviousRigs' if i==0 else 'Backport/Bestiary/Paperdolls/Eight')
        im=Image.open(next(src.glob(key+'-*.png')))
        a,b=im.width//15,im.height//8
        f=im.crop((14*a,row*b,15*a,(row+1)*b))
        f=f.crop(f.getbbox())
        if not j:f=f.resize((2*f.width,2*f.height),Image.Resampling.NEAREST)
        out.alpha_composite(f,(110+220*i-f.width//2,235+244*j-f.height))
    pen.text((550,249+244*j),key.upper(),anchor='mm',fill='#ffcf86')
out.save(w/'PixelStudy.png')

# All octants clockwise, with an action row beneath the standing row.
out=Image.new('RGBA',(8*212,6*224),'#192532')
pen=ImageDraw.Draw(out)
for j,key in enumerate(['orc-warrior','ent-cold','ent-fire']):
    im=Image.open(next((w/'Backport/Bestiary/Paperdolls/Eight').glob(key+'-*.png')))
    a,b=im.width//15,im.height//8
    for i,row in enumerate([0,5,1,7,3,6,2,4]):
        for t,col in enumerate([14,[1,2,3,4,6,10,12,13][i]]):
            frame=im.crop((col*a,row*b,col*a+a,row*b+b))
            frame=frame.crop(frame.getbbox())
            if j==0:frame=frame.resize((frame.width*2,frame.height*2),Image.Resampling.NEAREST)
            x=106+i*212
            y=204+(2*j+t)*224
            out.alpha_composite(frame,(x-frame.width//2,y-frame.height))
            label=['S','SW','W','NW','N','NE','E','SE'][i] if not t else ['Walk 2','Walk 3','Walk 4','Windup','Strike','Cast','Hit','Recover'][i]
            pen.text((x,y+9),label,anchor='mm',fill='#9fdbdb' if not t else '#ffca85')
out.save(w/'EightViews.png')

# Pack matching poses at a common scale for joint review.
if (w/'ArmBaseline').is_dir():
    out=Image.new('RGBA',(1440,720),'#1b2633')
    pen=ImageDraw.Draw(out)
    for j,key in enumerate(['orc-warrior','ent-cold','ent-fire']):
        for i,(col,row,label) in enumerate([(14,0,'Previous'),(14,0,'Front'),(14,4,'Turn'),(1,2,'Step'),(6,4,'Strike'),(10,0,'Cast')]):
            path=w/('ArmBaseline' if i==0 else 'Backport/Bestiary/Paperdolls/Eight')
            im=Image.open(next(path.glob(key+'-*.png')))
            a,b=im.width//15,im.height//8
            cell=im.crop((col*a,row*b,col*a+a,row*b+b))
            cell=cell.crop(cell.getbbox())
            if not j:cell=cell.resize((cell.width*2,cell.height*2),Image.Resampling.NEAREST)
            x=120+i*240
            y=219+j*240
            out.alpha_composite(cell,(x-cell.width//2,y-cell.height))
            pen.text((x,y+10),label,anchor='mm',fill='#ffce95' if not i else '#b2d9d7')
    out.save(w/'Arms.png')

def arm_review():
    roster=['goblin-warrior','minotaur','skeleton-berserker','knight','troll','lich','mummy','imp','mech-basher']
    table=Image.new('RGBA',(1000,45+len(roster)*126),'#162432')
    draw=ImageDraw.Draw(table)
    for i,title in enumerate(['Previous','Rest','Walk','Strike','Cast','Recoil']):
        draw.text((175+150*i,22),title,fill='#8be0dc',anchor='mm')
    for j,key in enumerate(roster):
        path=next((w/'Backport/Bestiary/Paperdolls/Eight').glob(key+'-objs*.png'))
        prior=w/'ArmBaseline'/path.name
        if not prior.exists():return
        images=[Image.open(prior),Image.open(path)]
        bottom=159+j*126
        draw.text((9,bottom-50),key.split('-')[0].title(),fill='#f1d9ac',anchor='lm')
        draw.line((8,bottom+6,991,bottom+6),fill='#304352')
        frames=[]
        for i,(col,row) in enumerate([(14,4),(14,4),(1,0),(6,2),(10,4),(12,5)]):
            im=images[int(i!=0)]
            a,b=im.width//15,im.height//8
            f=im.crop((col*a,row*b,(col+1)*a,(row+1)*b))
            frames.append(f.crop(f.getbbox()))
        scale=min(139/max(f.width for f in frames),114/max(f.height for f in frames))
        for i,f in enumerate(frames):
            f=f.resize((round(f.width*scale),round(f.height*scale)),Image.Resampling.NEAREST)
            table.alpha_composite(f,(175+150*i-f.width//2,bottom-f.height))
    table.save(w/'ArmReview.png')
arm_review()
