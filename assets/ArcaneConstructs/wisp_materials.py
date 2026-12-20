import sys
from pathlib import Path
from wisp_roster import wisp_names
root=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(root/'Tools/unity2sf'))
import unity2sf
out=root/'Build/FluxConstruct/Wisps'
unity2sf.WORK_ROOT=out/'work'
for name in wisp_names:
    if '--familiar' in sys.argv and name!='FluxFamiliar':continue
    if '--scanner' in sys.argv and name!='FluxScannerDrone':continue
    assert unity2sf.main(['convert',str(out/(name+'.glb')),'--mod','FluxWisps','--out',str(out/'Bake'),'--no-collision'])==0
