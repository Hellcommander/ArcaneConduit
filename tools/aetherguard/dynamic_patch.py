"""Build immutable Aetherguard overrides from an MO2 profile or explicit providers."""
import argparse
import contextlib
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile

import compat
import animation_patch
import graphs as g
from rig import GAME, WORK, melee

MOD='ArcaneConduit-Aetherguard.esm'
BASE=WORK/'Stage/Data'/compat.ARCHIVE
CACHE=WORK/'Dynamic'
VANILLA=GAME/'Data/Starfield - Animations.ba2'
DUAL=GAME/'Data'/g.dw.ARCHIVE

def digest(data):
    return hashlib.sha256(data).hexdigest()

def profile(folder,mods,overwrite):
    def lines(name):
        return (folder/name).read_text(encoding='utf-8-sig').splitlines()
    # modlist is stored high to low, plugins is stored low to high.
    dirs=[]
    for row in reversed(lines('modlist.txt')):
        if not row.startswith('+'):
            continue
        name=row[1:]
        if not name or Path(name).name!=name or name in ('.','..'):
            raise ValueError('Invalid MO2 mod name: '+name)
        dirs.append(mods/name)
    active=[line[1:] for line in lines('plugins.txt') if line.startswith('*')]
    return dict(dirs=[str(p) for p in dirs],plugins=active,overwrite=str(overwrite))

def providers(request):
    roots=[GAME/'Data',*map(Path,request['dirs']),Path(request['overwrite'])]
    archives={}
    loose=[]
    for root in roots:
        if not root.is_dir():
            if root==roots[-1]:
                continue
            raise FileNotFoundError(root)
        if (root/compat.PREFIX).is_dir():
            loose.append(root)
        for p in root.glob('*.ba2'):
            archives[p.name.lower()]=p
    active=[]
    for plugin in request['plugins']:
        stem=Path(plugin).stem.lower()
        for suffix in (' - main.ba2',' - animations.ba2'):
            p=archives.get(stem+suffix)
            if p and p.name.lower() not in (compat.ARCHIVE.lower(),g.dw.ARCHIVE.lower(),VANILLA.name.lower()):
                active.append(p)
    return active+loose,archives.get(compat.ARCHIVE.lower())

def has_animation_data(path):
    # Avoid loading hundreds of thousands of texture or geometry entries.
    with path.open('rb') as f:
        magic,_,kind,count,offset=struct.unpack('<4sI4sIQ',f.read(24))
        if magic!=b'BTDX' or offset>path.stat().st_size:
            raise ValueError('Invalid BA2 header: '+str(path))
        if kind!=b'GNRL' or not count:
            return False
        f.seek(offset)
        return b'meshes/animtextdata/' in f.read().lower().replace(b'\\',b'/')

def snapshot(paths,stage):
    # Capture only files shared with the generated archive. This excludes
    # unrelated creature banks, SAM fragments and ordinary AF replacers.
    shared={k for k in stage.files if k.startswith(compat.PREFIX)}
    files={}
    history={}
    for source in paths:
        if source.is_dir():
            base=source/compat.PREFIX
            entries={p.relative_to(source).as_posix().lower():p for p in base.rglob('*') if p.is_file()}
            read=lambda key: entries[key].read_bytes()
        else:
            if not has_animation_data(source):
                continue
            archive=g.dw.Archive(source)
            entries=archive.files
            read=archive.read
        for key in sorted(shared.intersection(entries)):
            data=read(key)
            history.setdefault(key,[]).append(str(source))
            files[key]=data
    return files,history

class Snapshot:
    def __init__(self,files):
        self.mods=files
        if not any(k.startswith(compat.PREFIX+d+'/') for k in files for d in compat.BANKS):
            return
        self.base=g.dw.Archive(VANILLA)
        self.files=dict.fromkeys([*self.base.files,*files])

    def read(self,key):
        return self.mods[key] if key in self.mods else self.base.read(key)

def build(request,extra=(),cache=CACHE,live=False):
    if live and MOD.lower() not in {p.lower() for p in request['plugins']}:
        return animation_patch.build(GAME,request,extra,cache/'Standalone')
    if not __debug__:
        raise RuntimeError('Animation validation requires Python assertions')
    paths,installed=providers(request)
    if live and (not installed or digest(installed.read_bytes())!=digest(BASE.read_bytes())):
        raise ValueError('The active Aetherguard archive must match the staged build')
    stage=g.dw.Archive(BASE)
    # The stage already contains DualWield. Resolve external providers first,
    # then apply Aetherguard once to the resulting graphs and banks.
    paths=[p for p in animation_patch.providers(GAME,request) if p.name.lower()!=DUAL.name.lower()]
    merged,shared,conflicts=animation_patch.resolve(GAME,[*paths,*extra],cache/'Standalone')
    files,history=snapshot([*paths,*extra],stage)
    history.update(shared)
    for key in list(merged):
        if key in stage.files:
            files[key]=merged.pop(key)
    outputs=animation_patch.publish(merged,cache/'Standalone')
    if not files:
        return dict(status='merged' if outputs else 'clean',outputs=outputs,sources=history,conflicts=conflicts)
    # Content hashing catches an in-place mod update even if a mod manager
    # preserves the name, length and timestamp. Include code and base changes.
    inputs={'archive':digest(BASE.read_bytes())}
    for script in ('dynamic_patch.py','compat.py','graphs.py','check_graphs.py','rig.py','chain.py','links.py','motion.py','boots.py','partners.py'):
        src=Path(__file__).with_name(script)
        inputs[src.name]=digest(src.read_bytes())
    for archive in (VANILLA,DUAL):
        stat=archive.stat()
        inputs[archive.name]=[stat.st_size,stat.st_mtime_ns]
    # Graphs are independent. V2/V4 and V5/list edits must be built together.
    # Replacing one gun graph should never regenerate thousands of banks.
    groups={}
    for k,data in files.items():
        group='banks' if any(k.startswith(compat.PREFIX+d+'/') for d in compat.BANKS) else k
        groups.setdefault(group,{})[k]=data
    rebuilt=[]
    for group,subset in sorted(groups.items()):
        signature={**inputs,**{k:digest(v) for k,v in subset.items()}}
        root,items,new=cached(stage,subset,signature,cache)
        if new:
            rebuilt.append(group)
        for rel in items:
            outputs[rel]=str(root/'Data'/rel)
    return dict(status='built' if rebuilt else 'cached',outputs=outputs,sources=history,
                conflicts=conflicts,rebuilt=rebuilt)

def cached(stage,files,inputs,cache):
    key=digest(json.dumps(inputs,sort_keys=True).encode())
    root=cache/key
    if root.exists():
        manifest=json.loads((root/'manifest.json').read_text('utf-8'))
        outputs=manifest['outputs']
        if manifest['inputs']!=inputs or not set(files)<=set(outputs)<=set(stage.files):
            raise ValueError('Unexpected cache manifest: '+str(root))
        for k,h in outputs.items():
            if digest((root/'Data'/k).read_bytes())!=h:
                raise ValueError('Modified cached override: '+k)
        return root,outputs,False
    out=compat.compose([],sources=Snapshot(files),stage=stage)
    if not set(files)<=set(out)<=set(stage.files):
        raise ValueError('Patch escaped the Aetherguard file set')
    cache.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        pending=Path(tmp)/'pending'
        pending.mkdir()
        for k,v in out.items():
            path=pending/'Data'/k
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(v)
            assert path.read_bytes()==v
        outputs={k:digest(v) for k,v in out.items()}
        (pending/'manifest.json').write_text(json.dumps(dict(inputs=inputs,outputs=outputs),
                                            indent=2,sort_keys=True),encoding='utf-8')
        pending.rename(root)
    return root,outputs,True

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--request',action='store_true',help='Read live MO2 state as JSON on stdin')
    parser.add_argument('--profile',type=Path,help='MO2 profile folder')
    parser.add_argument('--json',action='store_true',help='Include full paths for every mapping')
    parser.add_argument('--mods',type=Path)
    parser.add_argument('--overwrite',type=Path)
    parser.add_argument('--source',action='append',type=Path,default=[],help='Extra loose root or general BA2, last wins')
    args=parser.parse_args()
    if args.request:
        req=json.load(sys.stdin)
    elif args.profile:
        instance=args.profile.parent.parent
        req=profile(args.profile,args.mods or instance/'mods',args.overwrite or instance/'overwrite')
    elif args.source:
        req=dict(dirs=[],plugins=[],overwrite=str(WORK/'DynamicEmpty'))
    else:
        parser.error('Supply --profile or --source')
    with contextlib.redirect_stdout(sys.stderr):
        reply=build(req,args.source,live=args.request)
    if args.request or args.json:
        print(json.dumps(reply,indent=2))
    else:
        print(reply['status'],len(reply['outputs']),'overrides')
        for key,reason in reply['conflicts'].items():
            print('Priority fallback',key,reason)
        for item in reply.get('rebuilt',[]):
            print('Rebuilt',item)
        for path,providers_ in reply['sources'].items():
            if path.endswith(('.agx','.xtbl')):
                print(path,'<-',providers_[-1])
        for path in sorted({p[-1] for p in reply['sources'].values() if p}):
            print(path,sum(bool(p) and p[-1]==path for p in reply['sources'].values()),'winning files')

if __name__=='__main__':
    main()
