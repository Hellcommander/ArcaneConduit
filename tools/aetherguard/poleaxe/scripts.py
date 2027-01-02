"""Compile the grid adapter into the local overlay. Use the actual OSF UI dependency."""
import subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[4]
src=root/'ArcaneConduit/Papyrus/Source'
base=root/'Data/Scripts/Source'
stage=root/'Build/GravityPoleaxe'
dest=stage/'Data/Scripts'
dest.mkdir(parents=True,exist_ok=True)
imports=[src,base/'User',base/'Base',base]
imports.extend(root/'SFCoreFixes/plugins'/mod/'Papyrus/Source' for mod in ('DualWield','ModAssembly'))
imports.append(Path('D:/ModOrganizer/Starfield/mods/OSF UI - Web Interface Framework/Scripts/Source'))
assert any((d/'OSFUI.psc').exists() for d in imports), 'Install OSF UI with its script sources'
for script in ('arc_gyre','arc_conduitcontroller'):
    subprocess.run([root/'Tools/Papyrus Compiler/PapyrusCompiler.exe',src/(script+'.psc'),
        '-import='+';'.join(map(str,imports)),f'-output={dest}',f"-flags={base/'Starfield_Papyrus_Flags.flg'}",
        '-release','-final','-optimize'],cwd=dest,check=True)
