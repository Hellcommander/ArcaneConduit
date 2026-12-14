"""Build one MO2 overlay. Compare every compressed stream against staging."""
from audit_world import ba,norm,audit,texture_names,out,root
import zlib,struct,subprocess,zipfile,hashlib,json
data=out/'Data'
pack=out/'Packed'
pack.mkdir(exist_ok=True)
stem='ArcaneConduit_SpellVisuals'
main=pack/(stem+' - Main.ba2')
tex=pack/(stem+' - Textures.ba2')
for key,digest in json.loads((out/'inputs.json').read_text()).items():
    assert hashlib.sha256((root/'Data'/key).read_bytes()).hexdigest()==digest,key
entries=[(p.relative_to(data).as_posix().lower(),p.read_bytes()) for sub in ('Meshes','geometries') for p in sorted((data/sub).rglob('*')) if p.is_file()]
assert len(entries)==2*len(json.loads((out/'jobs.json').read_text()))
import csv
for manifest in ('particle-audit.csv','cast-audit.csv'):
  with (out/manifest).open(newline='') as f:
    for row in csv.DictReader(f):
        payload=(out/row['System']).read_bytes()
        assert hashlib.sha256(payload).hexdigest()==row['SHA256']
        entries.append((norm(row['System']),payload))
assert len({k for k,v in entries})==len(entries)
ba.write(entries,main)
assert [(norm(k),v) for k,v in ba.read(main)]==entries
del entries
tmp=pack/'pending.ba2'
tmp.unlink(missing_ok=True)
subprocess.run([root/'Tools/Archive2/Archive2.exe',data/'Textures',f'-c={tmp}',f'-r={data}','-f=DDS'],stdout=subprocess.DEVNULL,check=True)
names=list(texture_names(tmp))
assert set(names)=={norm(str(p.relative_to(data))) for p in (data/'Textures').rglob('*.dds')}
assert len(names)==len(set(names))
with tmp.open('rb') as f:
    f.seek(32)
    for name in names:
        header=f.read(24)
        chunks=header[13]
        assert chunks==1 and header[20]==8
        off,size,raw,lo,hi,end=struct.unpack('<QIIHHI',f.read(24))
        pos=f.tell()
        f.seek(off)
        payload=zlib.decompress(f.read(size)) if size else f.read(raw)
        f.seek(pos)
        dds=(data/name).read_bytes()
        assert lo==0 and hi==7 and len(payload)==raw and payload==dds[148:] and header[21]==dds[128],name
tmp.replace(tex)
audit()
target=out/'ArcaneConduit-SpellEffects-MO2.zip'
with zipfile.ZipFile(target,'w',zipfile.ZIP_DEFLATED,compresslevel=4) as z:
    for p in [main,tex,out/'World'/(stem+'.esm')]:z.write(p,p.name)
    for folder in (out/'World',data):
        for p in (folder/'SFSE').rglob('*.ini'):z.write(p,p.relative_to(folder))
    for p in (data/'Materials').rglob('*.mat'):z.write(p,p.relative_to(data))
with zipfile.ZipFile(target) as z:
    assert z.testzip() is None and len(z.namelist())==len(names)//4+5
    print('Checked',len(names),'texture payloads and',len(z.namelist()),'MO2 files')
