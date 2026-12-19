from shapes import *
from fit import target
import os
folder=Path('ExportTest')
folder.mkdir(exist_ok=True)
os.chdir(folder)
p=Path('FreshStudies');p.mkdir(exist_ok=True)
name='fx_flail_core'
m,_=target(name)
uv=np.random.default_rng(118).uniform(0,1,(len(m.vertices),2))
m.visual=tm.visual.TextureVisuals(uv=uv,image=Image.new('RGB',(16,16),'cyan'))
m.export(p/(name+'.glb'))
(p/(name+'.json')).write_text(json.dumps(dict(stem=name)))
for script in [['fit.py',name],['build.py'],['verify.py']]:
 subprocess.run([sys.executable,'-B','../'+script[0],*script[1:]],check=True)
