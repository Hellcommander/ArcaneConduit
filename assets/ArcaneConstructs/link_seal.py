"""Relink the matching local MadScience build into isolated staging after compiling the summon units."""
from pathlib import Path
import re,subprocess,os,hashlib,zipfile,shutil
root=Path(__file__).resolve().parents[3]
tree=root/'SFCoreFixes'
out=root/'Build/FluxConstruct'
dest=out/'SealRuntime/SFSE/Plugins'
dest.mkdir(parents=True,exist_ok=True)
dep=tree/'build/.deps/MadScience/windows/x64/releasedbg/MadScience.dll.d'
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
baseline=root/'Build/Data/SFSE/Plugins/MadScience.dll'
parts=re.split(r'^\s*(files|values) = \{',dep.read_text(),flags=re.M)
sections=dict(zip(parts[1::2],parts[2::2]))
flags,objects=sections['values'],sections['files']
args=[x or y for x,y in re.findall(r'\[\[(.*?)\]\]|"([^"]+)"',flags)]
link=Path(args.pop(0))
assert link.name=='link.exe'
args=[x for x in args if not x.lower().lstrip('-/').startswith(('pdb:', 'debug','incremental'))]
files=re.findall(r'\[\[(.*?)\]\]',objects)
for name in ['ImportedSpellRuntime.cpp','Targeting.cpp','VmBridge.cpp']:
    source=tree/'../ArcaneConduit/MadScience/plugins/ArcaneConduit/src'/name
    obj,=[tree/f for f in files if f.endswith('ArcaneConduit\\src\\'+name+'.obj')]
    if name=='Targeting.cpp':assert obj.stat().st_mtime >= source.stat().st_mtime,source
assert not any('out:' in x.lower() or 'implib:' in x.lower() for x in args)
dll=dest/'MadScience.dll'
rsp=out/'native.rsp'
args+=['/DLL','/INCREMENTAL:NO',f'/OUT:{dll}',f'/IMPLIB:{out}/MadScience.lib','/DEBUG:NONE']
for name in ['ImportedSpellRuntime.cpp','VmBridge.cpp']:
    i,=[i for i,f in enumerate(files) if f.endswith('ArcaneConduit\\src\\'+name+'.obj')]
    depfile=tree/files[i].replace('.objs','.deps')
    data=Path(str(depfile)+'.d').read_text().split('values = {')[1].split('depfiles =')[0]
    flags=[x or y for x,y in re.findall(r'\[\[(.*?)\]\]|"([^"]+)"',data)]
    cl=Path(flags.pop(0))
    flags=[x for x in flags if not x.startswith(('-Yu','-Fp','-Fd','-Zi','-FS','/cgthreads'))]
    obj=out/(name+'.obj')
    cmd=out/'compile-order.cmd'
    vc=cl.parents[6]/'Auxiliary/Build/vcvars64.bat'
    cmd.write_text(f'@call "{vc}" >nul || exit /b 1\n@'+subprocess.list2cmdline([str(cl),*flags,'/cgthreads2','/c','/Fo'+str(obj),'../ArcaneConduit/MadScience/plugins/ArcaneConduit/src/'+name])+'\n')
    subprocess.run([os.environ['COMSPEC'],'/d','/c',str(cmd)],cwd=tree,check=True)
    files[i]=str(obj)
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
assert all(x in dll.read_bytes() for x in (b'Arc_NPC_FluxFireElemental',b'Arc_NPC_FluxSpiritGuide',b'Arc_NPC_FluxEchoSpirit'))



