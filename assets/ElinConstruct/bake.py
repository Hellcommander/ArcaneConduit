import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from selection import stem,model,knight,skeletal,organic
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(root/'Tools/unity2sf'))
import unity2sf
unity2sf.WORK_ROOT=root/'Build/ElinConstruct/work'
raise SystemExit(unity2sf.main(['convert',str(Path(__file__).with_name(model+'.glb')),'--mod','ElinGolemBake','--out',str(root/'Build/ElinConstruct/Bake'),'--no-collision']))
