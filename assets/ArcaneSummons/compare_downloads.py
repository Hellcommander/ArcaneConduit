from pathlib import Path
import hashlib,json,zipfile,collections
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxMotion'
downloads=Path.home()/'Downloads'
entries={}
def sha(p):return hashlib.file_digest(p,'sha256').hexdigest()
for archive in sorted(downloads.glob('Flux*-Source*.zip'),key=lambda p:p.stat().st_mtime,reverse=True):
    with zipfile.ZipFile(archive) as z:
        for item in z.infolist():
            k=item.filename.replace(chr(92),'/')
            if k in entries or item.is_dir():continue
            p=(root/k).resolve()
            if root not in p.parents:continue
            if '/' not in k and (D.parent/'ArcaneConstructs'/k).exists():p=D.parent/'ArcaneConstructs'/k
            with z.open(item) as s:h=sha(s)
            if p.is_file():
                with p.open('rb') as s:status='same' if sha(s)==h else 'different'
            else:status='archive_only'
            entries[k]=[archive.name,status,h]
    print(archive.name,len(entries),flush=True)
(out/'source_comparison.json').write_text(json.dumps(entries,indent=2))
print(collections.Counter((v[1],k.split('/')[0] if '/' in k else 'top') for k,v in entries.items()))
