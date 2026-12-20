from PIL import Image
from pathlib import Path
D=Path(__file__).resolve().parent
import sys
tree='--tree' in sys.argv
variants='--variants' in sys.argv
folder=D.parents[2]/'Build/FluxSummons'/'low_load'/('treeframes' if tree else 'variantframes' if variants else 'frames')
target=D/('Treant.gif' if tree else 'Variants.gif' if variants else 'Motion.gif')
images=[Image.open(folder/f'{i:03}.png').convert('RGB') for i in range(60)]
images[0].save(target,save_all=True,append_images=images[1:],duration=[70,60,70]*20,loop=0,disposal=2)
with Image.open(target) as check:print(check.n_frames,check.size)
