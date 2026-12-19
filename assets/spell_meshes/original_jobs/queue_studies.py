from pathlib import Path
import os,sys,time,json,subprocess,hashlib
from PIL import Image
os.environ.setdefault('AAMT_GPU_HUB_DIR',str(Path.home()/'AppData/Local/AamtGpuHub'))
sys.path.insert(0,r'D:\games\Ai assisted toolkit\Tools\Shared')
from gpu_hub import gpu_job,gpu_clear,release_gpu_job
from sd_http_client import generate_image
from trellis_http_client import generate_mesh
import mesh_edit
root=Path(__file__).resolve().parent
os.chdir(root)
out=root/'FreshStudies'
out.mkdir(exist_ok=True)
def wait_clear():
 while not gpu_clear()[0]:time.sleep(15)
jobs=json.loads(Path('references.json').read_text(encoding='utf8'))
if '--check' in sys.argv:
 assert len({j['stem'] for j in jobs})==len(jobs)==15 and all(j['source'] for j in jobs)
 print('15 description records,',len([j for j in jobs if j['mode']=='solid']),'solid bases')
 sys.exit()
todo=[j for j in jobs if j['mode']=='solid' or '--effects' in sys.argv]
with gpu_job('Arcane Conduit SD - '+', '.join(j['stem'] for j in todo),timeout=None):
 wait_clear()
 for j in todo:
  if Path('pause').exists():sys.exit()
  name=j['stem'];ref=out/(name+'.png')
  stamp=out/(name+'.json')
  if stamp.exists() and json.loads(stamp.read_text(encoding='utf8'))!=j:raise ValueError('reference changed '+name)
  if not ref.exists():
   print('SD',name,flush=True)
   temp=out/(name+'-draft.png')
   generate_image(prompt=j['reference']+' Single isolated original 3D game asset. Solid opaque volume, studio lighting, neutral white seamless background, sharp silhouette, centered with generous margins.',negative_prompt='text, lettering, collage, multiple objects, cut off, cast shadow, background scene, human, motion blur, halo, glow, flames, smoke, pedestal',output_path=temp,width=768,height=768,steps=26,guidance_scale=5.5,seed=j['seed'])
   with Image.open(temp) as im: im.verify()
   stamp.write_text(json.dumps(j,indent=2),encoding='utf8')
   temp.replace(ref)
  assert stamp.exists()
release_gpu_job()
for j in todo:
 name=j['stem']
 if Path('pause').exists():break
 with gpu_job('Arcane Conduit TRELLIS - '+name,timeout=None):
  wait_clear()
  p=out/(name+'.glb')
  if not p.exists():
   temp=out/(name+'-raw.glb')
   generate_mesh(out/(name+'.png'),temp,resolution=512,mesh_simplify=5,texture_size=1024,seed=j['seed'],autostart=True)
   m=mesh_edit.load(temp)
   assert len(m.faces)>20 and min(m.extents)>0
   mesh_edit.preview(m,out/(name+'-views.png'))
   temp.replace(p)
 release_gpu_job()
 subprocess.run([sys.executable,'-B','fit.py',name],check=True)
