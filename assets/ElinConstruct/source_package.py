from pathlib import Path
from zipfile import ZipFile,ZIP_DEFLATED
from roster import models,routes
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/ElinConstruct'
dest=out/'ElinSummons-Actors-Source.zip'
with ZipFile(dest,'w',ZIP_DEFLATED) as z:
    for p in sorted(D.iterdir()):
        if p.is_file() and (p.suffix in ['.py','.md','.json','.blend','.glb','.png'] or p.name in ['DeathKnight.gif','Summons.gif','skeletons.gif','undead_pact.gif','bone_pair.gif']):
            z.write(p,p.relative_to(root))
with ZipFile(dest) as z:
    assert z.testzip() is None
    print(dest.name,len(z.namelist()),dest.stat().st_size)
with ZipFile(out/'ElinSummons-Actors-Test.zip') as z:
    assert z.testzip() is None
    for p in z.namelist():
        assert z.read(p)==(out/'Combined/Data'/p).read_bytes()
