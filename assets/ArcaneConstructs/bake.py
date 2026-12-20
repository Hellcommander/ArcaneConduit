import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from selection import stem,model,knight,skeletal,organic
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(root/'Tools/unity2sf'))
import unity2sf
unity2sf.WORK_ROOT=root/'Build/FluxConstruct/work'
# The converter derives runtime material names from the input stem.
import shutil
source=Path(__file__).with_name(model.replace('Flux','Arcane',1)+'.glb')
staged=unity2sf.WORK_ROOT/'input'/ (model+'.glb')
staged.parent.mkdir(parents=True,exist_ok=True)
shutil.copyfile(source,staged)
raise SystemExit(unity2sf.main(['convert',str(staged),'--mod','FluxGolemBake','--out',str(root/'Build/FluxConstruct/Bake'),'--no-collision']))
