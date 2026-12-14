"""Relink the matching local MadScience build into isolated staging after compiling the summon units."""
from pathlib import Path
import re,subprocess,os,hashlib,zipfile,shutil
root=Path(__file__).resolve().parents[3]
tree=root/'SFCoreFixes'
out=root/'Build/ElinConstruct'
dest=out/'Native/SFSE/Plugins'
dest.mkdir(parents=True,exist_ok=True)
dep=tree/'build/.deps/MadScience/windows/x64/releasedbg/MadScience.dll.d'
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
baseline=tree/'build/windows/x64/releasedbg/MadScience.dll'
def package_runtime(build):
    blob=build.read_bytes()
    assert all(s in blob for s in (b'Arc_Hazd_SV_Mine_',b'Arc_Hazd_SV_Turret_',b'Arc_EFSH_Cast_',b'Arc_NPC_ElinDreamGuardian',b'Arc_NPC_ElinShadowWraith',b'Arc_NPC_ElinStoneWraith',b'Arc_NPC_ElinBloodThrall',b'SFSEPlugin_Load',b'SFSEPlugin_Version'))
    path=out/'ElinPact-Runtime.zip'
    with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
        z.writestr('SFSE/Plugins/MadScience.dll',blob)
    with zipfile.ZipFile(path) as z:
        assert z.read('SFSE/Plugins/MadScience.dll')==blob
    print('Pact runtime SHA256',hashlib.sha256(blob).hexdigest())
if b'Arc_NPC_ElinDreamGuardian' in baseline.read_bytes():
    assert digest(baseline)==digest(root/'Build/Data/SFSE/Plugins/MadScience.dll')
    shutil.copy2(baseline,dest/baseline.name)
    package_runtime(baseline)
    raise SystemExit(0)
assert digest(baseline)==digest(root/'Data/SFSE/Plugins/MadScience.dll')
for name in ('compile.MadScience.pdb','commonlib-shared.pdb','commonlibsf.pdb'):
    shutil.copy2(baseline.parent/name,out/name)
parts=re.split(r'^\s*(files|values) = \{',dep.read_text(),flags=re.M)
sections=dict(zip(parts[1::2],parts[2::2]))
flags,objects=sections['values'],sections['files']
args=[x or y for x,y in re.findall(r'\[\[(.*?)\]\]|"([^"]+)"',flags)]
link=Path(args.pop(0))
assert link.name=='link.exe'
args=[x for x in args if not x.startswith('-pdb:')]
files=re.findall(r'\[\[(.*?)\]\]',objects)
changed=[Path(f).name for f in files if (tree/f).stat().st_mtime>dep.stat().st_mtime]==['the summon units.obj']
assert not any('out:' in x.lower() or 'implib:' in x.lower() for x in args)
dll=dest/'MadScience.dll'
rsp=out/'native.rsp'
args+=['/DLL','/INCREMENTAL:NO',f'/OUT:{dll}',f'/IMPLIB:{out}/MadScience.lib',f'/PDB:{out}/MadScience.pdb']
args.extend(f for f in files if f.endswith('.obj'))
rsp.write_text('\n'.join('"'+x+'"' for x in args))
vcvars=link.parents[6]/'Auxiliary/Build/vcvars64.bat'
assert vcvars.is_file(),vcvars
script=out/'link-native.cmd'
script.write_text(f'@call "{vcvars}" >nul || exit /b 1\n@"{link}" @"{rsp}" || exit /b 1\n')
subprocess.run([os.environ['COMSPEC'],'/d','/c',str(script)],cwd=tree,check=True)
def exports(path):
    data=subprocess.check_output([link.with_name('dumpbin.exe'),'/exports',path],text=True)
    return re.findall(r'^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(\S+)',data,re.M)
assert exports(baseline) and exports(baseline)==exports(dll)
assert all(s in dll.read_bytes() for s in (b'Arc_EFSH_Cast_',b'Arc_Hazd_SV_Mine_',b'Arc_Hazd_SV_Turret_'))
print('Base',digest(baseline),'new',digest(dll),exports(dll))
package_runtime(dll)



