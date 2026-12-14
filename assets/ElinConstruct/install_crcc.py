"""Verify and install this CRCC revision. Without --apply or --restore this is read-only."""
from pathlib import Path
import hashlib,json,sys,os,tempfile,shutil,time,argparse,subprocess
base=Path(__file__).resolve().parent
default=Path('E:/SteamLibrary/steamapps/common/Elin/Package/Mod/CustomRaceClassCreator')
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else None
def replace(src,dest):
    dest.parent.mkdir(exist_ok=True,parents=True)
    with tempfile.NamedTemporaryFile(dir=dest.parent,delete=False) as f:
        tmp=Path(f.name)
    try:
        shutil.copyfile(src,tmp)
        if digest(tmp)!=digest(src):raise ValueError(src)
        os.replace(tmp,dest)
    finally:
        tmp.unlink(missing_ok=True)
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mod',type=Path,default=default)
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--apply',action='store_true')
    mode.add_argument('--restore',type=Path,metavar='BACKUP')
    parser.add_argument('--core-only',action='store_true',help='Skip optional Bestiary replacements')
    args=parser.parse_args()
    mod=args.mod.resolve()
    if mod.name!='CustomRaceClassCreator' or not (mod/'CustomRaceClassCreator.csproj').is_file():
        raise SystemExit('Expected a CustomRaceClassCreator source installation at '+str(mod))
    if base.is_relative_to(mod):raise SystemExit('Extract outside the mod folder')
    game=mod.parents[2]
    def target(name):
        p=(game/name).resolve()
        if not (p.is_relative_to(mod) or p==game/'BepInEx/plugins/CustomRaceClassCreator.dll'):
            raise ValueError(p)
        return p
    if args.apply or args.restore:
        import psutil
        if any((p.info['name'] or '').lower()=='elin.exe' for p in psutil.process_iter(['name'])):
            raise SystemExit('Close Elin first')
    backup=args.restore or base/'Backups'/time.strftime('%Y%m%d-%H%M%S')
    rows=json.loads(((backup if args.restore else base)/'files.json').read_text())
    if args.core_only and not args.restore:
        rows={n:r for n,r in rows.items() if not r[0].startswith('Bestiary/')}
    todo=[]
    for n,(source,before,after) in rows.items():
        path=target(n)
        actual=digest(path)
        if actual not in (before,after):raise SystemExit('Local change preserved. Check '+str(path))
        if args.restore:
            if actual==before:continue
            src=backup/n
            if before is not None and digest(src)!=before:raise SystemExit('Bad backup '+n)
        else:
            src=base/source
            if digest(src)!=after:raise SystemExit('Bad package '+source)
            if actual==after:continue
        todo.append((n,src,path,actual))
    print('Verified',len(rows),'files.',len(todo),'changes for',mod)
    if not todo or not (args.apply or args.restore):return
    if not args.restore:
        backup.mkdir(parents=True,exist_ok=False)
        for n,src,path,actual in todo:
            if actual is not None:replace(path,backup/n)
        (backup/'files.json').write_text(json.dumps({n:rows[n] for n,*_ in todo},indent=1))
        print('Backup',backup)
    done=[]
    try:
        for n,src,path,actual in todo:
            if digest(path)!=actual:raise RuntimeError('Changed during install '+n)
            if args.restore and rows[n][1] is None:path.unlink()
            else:replace(src,path)
            done.append((n,path))
    except BaseException:
        if not args.restore:
            for n,path in reversed(done):
                if digest(path)==rows[n][2]:
                    if rows[n][1] is None:path.unlink()
                    else:replace(backup/n,path)
        raise
    print('Restored' if args.restore else 'Installed',len(done),'files')
if __name__=='__main__':main()
