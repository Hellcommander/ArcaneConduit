"""Exercise update, priority and virtual mapping with local mod fixtures."""
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace as NS
from unittest.mock import patch
from zipfile import ZipFile

import dynamic_patch as dp

def test_profile(instance,tmp):
    profile=tmp/'profiles/Fixture'
    profile.mkdir(parents=True)
    mods=tmp/'mods'
    shift=mods/'SHiFT'
    installed=instance/'mods/SHiFT - Combat Reimagined'
    (profile/'plugins.txt').write_text('')
    (profile/'modlist.txt').write_text('+SHiFT\n')
    def run():
        return dp.build(dp.profile(profile,mods,tmp/'overwrite'),cache=tmp/'cache')
    def replace(version):
        archive=sorted((instance/'downloads').glob('SHiFT - Combat* '+version+' *.zip'))[-1]
        with ZipFile(archive) as z:
            for name in z.namelist():
                if name.startswith('BSA/MandatoryLoose/') and name.endswith('.agx'):
                    key=name.split('/',2)[2].lower()
                    assert key.startswith(dp.melee.GRAPHS) and '..' not in Path(key).parts
                    path=shift/key
                    path.parent.mkdir(parents=True,exist_ok=True)
                    path.write_bytes(z.read(name))
                    os.utime(path,(1700000000,1700000000))
    replace('1.1.3')
    first=run()
    assert len(first['rebuilt'])==4 and run()['status']=='cached'
    replace('1.2.0')
    second=run()
    stable=dp.melee.GRAPHS+'1stperson_melee.agx'
    assert set(second['rebuilt'])==set(first['outputs'])-{stable}
    for k,path in second['outputs'].items():
        assert (shift/k).read_bytes()==(installed/k).read_bytes()
        assert (path==first['outputs'][k])==(k==stable)
        if k.endswith('_melee.agx'):
            assert b'Aetherguard_Chain' in Path(path).read_bytes()
    print('SHiFT 1.1.3 to installed 1.2.0 with preserved dates: three rebuilt, one reused')
    req=dict(dirs=[str(installed)],plugins=['SHiFT.esm'],overwrite=str(tmp/'overwrite'))
    files,history=dp.snapshot(dp.providers(req)[0],dp.g.dw.Archive(dp.BASE))
    assert set(files)==set(second['outputs'])
    assert all(len(v)==2 and v[-1]==str(installed) for v in history.values())
    stride=instance/'mods/Stride - Dynamic Movement and Camera'
    phone=instance/'mods/StarPhone Pro Max'
    key=dp.melee.GRAPHS+'player_gun.agx'
    for order,winner in [([installed,stride],stride),([stride,installed],installed)]:
        req['dirs']=list(map(str,[*order,phone]))
        out=dp.build(req,cache=tmp/'cache')
        assert out['sources'][key][-1]==str(winner) and dp.melee.g.TABLE in out['outputs']
        assert key not in out['conflicts']
        result=dp.compat.ET.fromstring(Path(out['outputs'][key]).read_bytes())
        ids={n.findtext('guid') for n in result.findall('node')}
        for mod in order:
            assert {n.findtext('guid') for n in dp.compat.ET.parse(mod/key).findall('node')} <= ids
    (shift/key).write_bytes(b'not XML')
    try:
        run()
    except dp.compat.ET.ParseError:
        pass
    else:
        raise AssertionError('Invalid graph accepted')
    replace('1.2.0')
    assert run()['status']=='cached'
    (profile/'modlist.txt').write_text('-SHiFT\n')
    assert run()['outputs']=={}
    print('Verified archive/loose precedence, both Stride orders, StarPhone, malformed input and disable')

def test_mapper(instance,tmp):
    stub=NS(IPlugin=type('Plugin',(),{}),IPluginFileMapper=type('FileMapper',(),{}),
            Mapping=NS,ModState=NS(ACTIVE=2),PluginState=NS(ACTIVE=1))
    with patch.dict(sys.modules,{'mobase':stub}):
        import mo2_aetherguard
        mapper=mo2_aetherguard.createPlugin()
        mapper.report_path=lambda game:tmp/'mock-run.json'
    dirs=[dp.BASE.parent,instance/'mods/SHiFT - Combat Reimagined']
    names=['SHiFT.esm',dp.MOD]
    plugins=NS(pluginNames=lambda:names,priority=names.index,state=lambda p:1)
    mods=NS(allModsByProfilePriority=lambda:dirs,state=lambda x:2,
            getMod=lambda p:NS(isForeign=lambda:False,isSeparator=lambda:False,
                isBackup=lambda:False,isOverwrite=lambda:False,absolutePath=lambda:str(p)))
    game=NS(gameShortName=lambda:'Starfield',gameDirectory=lambda:NS(absolutePath=lambda:str(dp.GAME)))
    callbacks=[]
    assert mapper.init(NS(onAboutToRun=callbacks.append,onFinishedRun=callbacks.append,
              pluginList=lambda:plugins,modList=lambda:mods,managedGame=lambda:game,
              overwritePath=lambda:str(tmp/'overwrite'),pluginSetting=lambda *args:sys.executable))
    prepare,finished=callbacks
    assert prepare('CreationKit.exe') and not mapper.mappings()
    assert prepare('sfse_loader.exe') and len(mapper.mappings())==4
    for m in mapper.mappings():
        assert Path(m.source).is_file() and Path(m.destination).is_relative_to(dp.GAME/'Data')
        assert not m.is_directory and not m.create_target
    finished('sfse_loader.exe',0)
    assert not mapper.mappings()
    names.remove(dp.MOD)
    dirs.remove(dp.BASE.parent)
    dirs.append(instance/'mods/Stride - Dynamic Movement and Camera')
    assert prepare('Starfield.exe') and len(mapper.mappings())==1
    assert b'Aetherguard_' not in Path(mapper.mappings()[0].source).read_bytes()
    dirs.pop()
    assert prepare('Starfield.exe') and not mapper.mappings()
    print('MO2 fixture: Aetherguard, standalone SHiFT + Stride, then SHiFT alone without stale mappings')

if __name__=='__main__':
    instance=Path(sys.argv[1])
    with tempfile.TemporaryDirectory(dir=dp.WORK) as folder:
        test_profile(instance,Path(folder))
        test_mapper(instance,Path(folder))
