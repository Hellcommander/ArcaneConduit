"""Stage only. Synchronize the installed main archive with finished weapon and link art."""
from pathlib import Path
import hashlib, json, re, struct, sys
import ba2_pack

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "Data"
ARCHIVE = "ArcaneConduit - Main.ba2"
def sha(b):
    return hashlib.sha256(b).hexdigest()

def build(dest):
    dest.mkdir(parents=True,exist_ok=True)
    src = DATA / ARCHIVE
    dst = dest / ARCHIVE
    if dst.resolve() == src.resolve():
        raise ValueError("choose a staging directory")
    before = sha(src.read_bytes())
    entries = dict(ba2_pack.read(src))
    names = {key.lower().replace("\\","/"):key for key in entries}
    assert len(names)==len(entries)
    changes = {}
    def sync(path):
        key = path.relative_to(DATA).as_posix().lower()
        name = names.setdefault(key,key)
        blob = path.read_bytes()
        if entries.get(name)!=blob:
            changes[name] = "update" if name in entries else "add"
            entries[name] = blob
        return blob
    folder = DATA / "Meshes/ArcaneConduit"
    models = sorted(p for p in folder.glob("*.nif") if p.stem.lower().startswith(("weap_magitech_", "weap_conduit", "fx_chain_")))
    assert len([p for p in models if p.stem.startswith("weap_magitech_")])==6
    spell = (DATA/"ArcaneConduit_SpellVisuals.esm").read_bytes()
    required = set(re.findall(rb"ArcaneConduit\\fx_chain_\w+\.nif",spell,re.I))
    assert required and all(DATA.joinpath("Meshes",x.decode()) in models for x in required)
    refs = set()
    for model in models:
        blob = sync(model)
        if model.stem.startswith("weap_magitech_"):
            nodes = json.loads(model.with_suffix(".flp.json").read_text())["segments"]
            for part in nodes:
                assert part["node"].encode() in blob
                if not model.stem.endswith("launcher") and part["node"]!="Seg_00":
                    assert ("ARC_NP_"+part["node"]).encode() in blob, model
        for match in re.finditer(rb"[0-9a-f]{20}\\[0-9a-f]{20}",blob):
            mesh = DATA/"geometries"/(match.group().decode()+".mesh")
            b = sync(mesh)
            count, vertices = struct.unpack_from("<II",blob,match.start()-16)
            assert struct.unpack_from("<II",b)==(2,count) and count%3==0
            assert struct.unpack_from("<I",b,16+count*2)[0]==vertices
            refs.add(str(mesh.relative_to(DATA)))
    assert before==sha(src.read_bytes())
    ba2_pack.write(list(entries.items()),dst)
    assert ba2_pack.read(dst)==list(entries.items())
    report = dict(base=before,candidate=sha(dst.read_bytes()),models=len(models),
        references=len(refs),activator_paths=len(required),entries=len(entries),changes=changes)
    (dest.parent/"packing.json").write_text(json.dumps(report,indent=2))
    print({k:v for k,v in report.items() if k!="changes"},len(changes),"changes")

if __name__=="__main__":
    build(Path(sys.argv[1]))
