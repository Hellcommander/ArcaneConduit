"""Local MO2 plugin. Run the external build interpreter before Starfield launches."""
from pathlib import Path
import json
import subprocess
import mobase

if issubclass(mobase.IPluginFileMapper,mobase.IPlugin):
    MapperBase=mobase.IPluginFileMapper
else:
    class MapperBase(mobase.IPlugin,mobase.IPluginFileMapper):
        def __init__(self):
            mobase.IPlugin.__init__(self)
            mobase.IPluginFileMapper.__init__(self)


class AnimationMapper(MapperBase):
    def enabledByDefault(self):
        return True

    def name(self):
        return 'Starfield Animation Patcher'

    def author(self):
        return 'ArcaneConduit'

    def description(self):
        return 'Merge compatible animation changes in the current Starfield profile.'

    def version(self):
        return mobase.VersionInfo(2,0,0,mobase.ReleaseType.FINAL)

    def settings(self):
        return [mobase.PluginSetting('python','External Python 3.10+ interpreter',
                                     'D:/Python/Python314/python.exe')]

    def init(self,organizer):
        self.o=organizer
        self.files=[]
        self.o.onAboutToRun(self.prepare)
        self.o.onFinishedRun(self.finished)
        return True

    def isActive(self):
        return self.o.managedGame().gameShortName().lower()=='starfield'

    def finished(self,app,code):
        if Path(app).name.lower() in ('sfse_loader.exe','starfield.exe'):
            self.files=[]

    def prepare(self,app):
        self.files=[]
        if not self.isActive() or Path(app).name.lower() not in ('sfse_loader.exe','starfield.exe'):
            return True
        try:
            plugins=self.o.pluginList()
            active=[p for p in sorted(plugins.pluginNames(),key=plugins.priority)
                    if plugins.state(p)==mobase.PluginState.ACTIVE]
            equipped='arcaneconduit-aetherguard.esm' in {p.lower() for p in active}
            mods=self.o.modList()
            dirs=[]
            for name in mods.allModsByProfilePriority():
                if not mods.state(name)&mobase.ModState.ACTIVE:
                    continue
                mod=mods.getMod(name)
                if not mod or mod.isForeign() or mod.isBackup() or mod.isSeparator() or mod.isOverwrite():
                    continue
                dirs.append(str(mod.absolutePath()))
            request=dict(dirs=dirs,plugins=active,overwrite=str(self.o.overwritePath()))
            game=Path(self.o.managedGame().gameDirectory().absolutePath())
            builder=Path(__file__).with_name('animation_patch.py')
            if not builder.is_file():
                builder=game/'ArcaneConduit/tools/aetherguard/animation_patch.py'
            cache=game/'Build/StarfieldAnimationPatcher/Cache'
            options=['-I','-S']
            if equipped:
                builder=game/'ArcaneConduit/tools/aetherguard/dynamic_patch.py'
                cache=game/'Build/Aetherguard-Wear/Dynamic'
                options=[]
            executable=self.o.pluginSetting(self.name(),'python')
            result=subprocess.run([executable,*options,'-B','-X','utf8',str(builder),'--request'],cwd=game,
                                  input=json.dumps(request),capture_output=True,encoding='utf-8',
                                  creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0),timeout=420)
            if result.returncode:
                raise RuntimeError(result.stderr[-1400:])
            reply=json.loads(result.stdout)
            mapped=[]
            cache=cache.resolve()
            for key,src in reply['outputs'].items():
                source=Path(src).resolve(strict=True)
                if (not source.is_relative_to(cache) or not key.startswith('meshes/animtextdata/')
                        or '..' in Path(key).parts or ':' in key or not source.is_file()
                        or not source.as_posix().lower().endswith('/data/'+key)):
                    raise ValueError('Unexpected animation mapping: '+key)
                m=mobase.Mapping(source=str(source),destination=str(game/'Data'/key),
                                 is_directory=False,create_target=False)
                mapped.append(m)
            report=self.report_path(game)
            report.parent.mkdir(parents=True,exist_ok=True)
            report.write_text(json.dumps(reply,indent=2),encoding='utf-8')
            for key,reason in reply.get('conflicts',{}).items():
                print(self.name(),'using profile priority for',key,reason)
            self.files=mapped
            print(self.name(),reply['status'],len(mapped),'virtual overrides')
            return True
        except Exception as exc:
            from PyQt6.QtWidgets import QMessageBox
            QMessageBox.critical(None,self.name(),'Could not refresh the animation patch. '
                                 'No old overrides were reused.\n\n'+str(exc))
            return False

    def mappings(self):
        return list(self.files)

    def report_path(self,game):
        return game/'Build/StarfieldAnimationPatcher/last-run.json'

def createPlugin():
    return AnimationMapper()
