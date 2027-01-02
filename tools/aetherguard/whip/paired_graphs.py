"""Build the optional combination animation archive in a separate stage."""
from pathlib import Path
import shutil
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import rig

base = rig.GAME / 'Build/AdaptiveSegments'
source = rig.GAME / 'Build/Aetherguard-Whip/Animations'
rig.WORK = base / 'Paired'
rig.DATA = rig.WORK / 'Data'
rig.DATA.mkdir(parents=True, exist_ok=True)
import graphs as g
import check_graphs
import motion

# Keep only linked entries and chain landings the packaged catalog can issue.
# A whole grip bank for every strike duplicates many unreachable clips.
packs = base/'Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets'
rows = []
for path in sorted(packs.iterdir()):
    if path.suffix not in ('.aeg', '.techniques'):
        continue
    for line in path.read_text(encoding='utf-8-sig').splitlines():
        row = [v.strip() for v in line.split('|')]
        rows.append(row[5:] if row[0]=='require' else row)
cues = {r[1]:r[3] for r in rows if r[0]=='move'}
links = {cues[r[4]] for r in rows if r[0]=='melee_link'}
landings = {cues[r[5]] for r in rows if r[0]=='route' and r[8]=='arrival'}
landings.update(r[3] for r in rows if r[0]=='move' and r[2]=='lunge')
for group,grip in g.link_groups.items():
    g.groups[group] = [tag for tag,cue,*_ in g.transitions(grip) if cue in links]
g.groups[g.CHAIN] = [tag for tag in g.groups[g.CHAIN] if tag.split('_',3)[-1] in landings]
assert all(g.groups.values())
for view in ('player','1stperson'):
    shutil.copyfile(source/(view+'.rig'),rig.WORK/(view+'.rig'))
    dest = motion.folder(view)
    for group,tags in g.groups.items():
        if group==g.REACTION and view=='1stperson':
            continue
        folder = g.partners.DEST if group==g.REACTION else dest
        folder.mkdir(parents=True,exist_ok=True)
        for tag in tags:
            for suffix in ('.af','.afx'):
                path = folder/(tag.lower()+suffix)
                shutil.copyfile(source/path.relative_to(rig.WORK),path)
g.build()
name = 'ArcaneConduit-Aetherguard - Main.ba2'
archive = rig.DATA/name
check_graphs.verify(g.dw.Archive(archive))
package = base/'AdaptiveSegments-Paired-MO2.zip'
with zipfile.ZipFile(base/'AdaptiveSegments-MO2.zip') as original:
    assert name in original.namelist()
    with zipfile.ZipFile(package,'w',zipfile.ZIP_DEFLATED,compresslevel=3) as out:
        for key in original.namelist():
            out.writestr(key,archive.read_bytes() if key==name else original.read(key))
    with zipfile.ZipFile(package) as check:
        assert check.namelist()==original.namelist()
        for key in check.namelist():
            assert check.read(key)==(archive.read_bytes() if key==name else original.read(key))
print('Verified',len(check.namelist()),'files in',package)
