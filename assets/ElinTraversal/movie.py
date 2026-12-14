"""Assemble the guarded Blender renders at their sampled 30 Hz timestamps."""
from pathlib import Path
from PIL import Image
import zipfile
d=Path(__file__).resolve().parent
root=d.parents[2]
w=root/'Build/ElinTraversal'
durations=[]
for end in (24,15,44,64):
    for i in range(0,end,3):
        durations.append(round(min(3,end-i)*100/30)*10)
images=[]
for i in range(len(durations)):
    with Image.open(w/'preview'/f'{i:03}.png') as im:
        assert im.size==(640,384)
        images.append(im.convert('RGB'))
gif=w/'SummonMotion.gif'
images[0].save(gif,save_all=True,append_images=images[1:],duration=durations,loop=0,disposal=2)
with Image.open(gif) as im:
    assert im.n_frames==len(images)
    for n in range(im.n_frames):
        im.seek(n)
        im.load()
    print(im.n_frames,'frames',sum(durations),'ms')
with zipfile.ZipFile(w/'ElinTraversal-Source.zip','w',zipfile.ZIP_DEFLATED) as z:
    for p in [*d.glob('*.py'),d/'motion_probe.json',d/'README.md',w/'comparison.json',w/'comparison.csv',w/'contact.csv',w/'skin-poses.json']:
        z.write(p,p.relative_to(root))
with zipfile.ZipFile(w/'ElinTraversal-Source.zip') as z:
    assert z.testzip() is None
    print('Packaged',len(z.namelist()),'source and validation files')
