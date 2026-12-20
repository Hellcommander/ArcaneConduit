from pathlib import Path
from PIL import Image
from zipfile import ZipFile,ZIP_DEFLATED
frames=[Image.open(Path('finished')/('%03d.png'%i)).convert('RGB') for i in range(0,96,2)]
frames[0].save('Stranded.webp',save_all=True,append_images=frames[1:],loop=0,duration=[83,83,84]*16,quality=93)
assert Image.open('Stranded.webp').n_frames==48
with ZipFile('Stranded-Source.zip','w',ZIP_DEFLATED) as z:
 for p in ['Stranded.blend','build.py','render.py','motion.py','validate.py','poses.py','package.py','README.txt','face.png','body.png','reach.png','jaw.png']:z.write(p)
with ZipFile('Stranded-Source.zip') as z:assert z.testzip()==None



