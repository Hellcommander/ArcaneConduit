"""Validate the full Shark against the original hull, then stage skin and shell."""
import re
import shutil
import sys
from pathlib import Path
import shark_body_collision as shell
from mesh_parts import verify_parts

here=Path(__file__).resolve().parent
out=here/'output/SharkActor'
stage=shell.nc.sfpaths.STAGE
verify='--verify' in sys.argv
from shark_actor_model import actor_model, recess_pads
source=(out/shell.BODY).read_bytes()
body=actor_model(source)
verify_parts(shell.nc.NifFile(body),out,{'LivingShark_Body':116130})

def copy(src,dest):
    if not verify:
        dest.parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(src,dest)
    assert src.read_bytes()==dest.read_bytes(),dest

pad, fitted = recess_pads(shell.nc.NifFile(body),out)
for name in re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',body):
    path=Path(name.decode()+'.mesh')
    if path == pad.relative_to('geometries'):
        if not verify:
            (stage/pad).parent.mkdir(exist_ok=True, parents=True)
            (stage/pad).write_bytes(fitted)
        assert (stage/pad).read_bytes()==fitted
    else:
        copy(out/'geometries'/path,stage/'Geometries'/path)
from growth import fit
model=shell.nc.NifFile(body)
import struct
model.blocks=[(t,b) for t,b in model.blocks if t!='BSGeometry' or
              model.strings[struct.unpack_from('<i',b)[0]].split('_Part')[0] in ('LivingShark_Body','View_Front')]
tri=shell.nc.nif_triangles(model,render=True)[0]@shell.ACTOR_FRAME.T
rig=stage/shell.SKELETON
updated=fit(rig.read_bytes(),tri,True)
assert fit(updated,tri,True)==updated
data,report=shell.build(updated,source,thickness=.3)
if not verify and updated!=rig.read_bytes():
    rig.write_bytes(updated)
assert updated==rig.read_bytes()
if not verify:
    (stage/shell.SHELL).write_bytes(data)
assert (stage/shell.SHELL).read_bytes()==data
if not verify:
    (stage/shell.BODY).write_bytes(body)
assert (stage/shell.BODY).read_bytes()==body
copy(out/'LivingShark_Full.blend',here.parents[1]/'art/living_ships/scSpaceShark/creature/LivingShark_Full.blend')
print(report['pieces'],'collision pieces verified')
