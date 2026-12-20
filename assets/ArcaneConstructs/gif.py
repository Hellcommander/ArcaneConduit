import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from selection import stem,model,knight,skeletal,organic
from PIL import Image
from pathlib import Path
D=Path(__file__).resolve().parent
import sys
tree='--tree' in sys.argv
variants='--variants' in sys.argv
folder=D.parents[2]/'Build/FluxConstruct'/'low_load'/('treeframes' if tree else 'variantframes' if variants else 'frames')
target=D/('Treant.gif' if tree else 'Variants.gif' if variants else 'Construct.gif')
if '--pair' in sys.argv:
    folder=folder.parent/'pair'
    target=D/'Summons.gif'
if knight:folder=folder.parent/'knight';target=D/'DeathKnight.gif'
if skeletal:
    label=('bone_pair' if stem=='BoneGolem' else 'skeletons') if '--pair' in sys.argv else stem
    folder=folder.parent/label
    target=D/(label+'.gif')
if organic:
    label='undead_pact' if '--pair' in sys.argv else stem
    folder=folder.parent/label
    target=D/(label+'.gif')
images=[Image.open(folder/f'{i:03}.png').convert('RGB') for i in range(60)]
images[0].save(target,save_all=True,append_images=images[1:],duration=[70,60,70]*20,loop=0,disposal=2)
with Image.open(target) as check:print(check.n_frames,check.size)


from PIL import ImageSequence
with Image.open(target) as check:
    assert sum(f.info['duration'] for f in ImageSequence.Iterator(check))==4000
