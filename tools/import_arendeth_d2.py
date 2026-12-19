"""Import Arendeth's local source art and build optional Conduit grid templates.
Run with the D2RMM mods folder as argument. --install also writes new live templates.
"""
import argparse
from d2_references import CONTENT, REFERENCE, BODIES
from d2_knife_arts import knife_templates
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re

AC = Path(__file__).resolve().parents[1]
OUT = AC / "assets/ArendethD2"
PLUGIN = AC / "MadScience/plugins/ArcaneConduit"
LIVE = AC.parent / "Data/SFSE/Plugins/ArcaneConduit"
RECIPES = {
    "DruidEarthMagic": {
        "Crystal Shards": ("Rimeshard", "Shard Burst"),
        "Jagged Earth": ("Ferro-Shard Bolt", "Stone Spikes"),
        "Earth Tremor": ("Mass Driver Pellet", "Quakefield"),
    },
    "WarlockRiftcaller": {
        "Rift Bolt": ("Void Needle", "Darkwell"),
        "Event Horizon": ("Micro-Singularity Pellet", "Singularity"),
        "Spatial Compression": ("Mass Driver Pellet", "Gravity Well"),
        "Reality Fracture": ("Void Needle", "Temporal Fracture"),
        "Dimensional Collapse": ("Micro-Singularity Pellet", "Vacuum Collapse"),
    },
    "DruidWeatherMagic": {
        "Lightning Rod": ("Arcbolt", "Thunderfield"),
        "Black Ice": ("Rimeshard", "Glacial Snare"),
        "Sheet Lightning": ("Stormfork", "Stormweb"),
        "Diamond Dust": ("Rimeshard", "Cryobloom"),
    },
    "SorceressSecondPages": {"Gale Burst": ("Shearwind", "Gustbloom")},
    "AssassinAlchemyTools": {"Cluster Flask": ("Acid Grenade", "Cluster Seed")},
}
TRIGGERS = {"Shard Burst", "Cluster Seed"}

def slug(name):
    return "".join(c if c.isalnum() else "_" for c in name.lower()).strip("_")

def encode(obj):
    return (json.dumps(obj, ensure_ascii=False, indent=2) + "\n").encode()

def add(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        if path.read_bytes() != data:
            raise FileExistsError(f"Existing file differs: {path}")
    else:
        with path.open("xb") as f:
            f.write(data)
    if path.read_bytes() != data:
        raise IOError(path)

def keys(folder, section):
    text = (folder/"ArcaneConduit.ini").read_text(encoding="utf-8-sig")
    body = re.split(r"(?m)^\[" + section + r"\]\s*$", text)[1].split("\n[")[0]
    return {s.split("=")[0].strip() for s in body.splitlines() if "=" in s and not s.startswith(";")}

def templates(mods, folders):
    result = {}
    for mod, skills in RECIPES.items():
        if mod not in CONTENT:  # Preserve pre-existing templates outside this conversion.
            continue
        for name, (root, payload) in skills.items():
            if mod not in mods:
                raise ValueError(mod)
            uid = "arendeth_" + slug(name)
            chain = [(1, root), (4, payload)] if payload in TRIGGERS else [(1, root), (4, "OnImpact"), (1, payload)]
            cells = [dict(x=2, y=i, type=t, key=k) for i,(t,k) in enumerate(chain)]
            result[uid] = dict(schema="arcane-conduit-template", version=1, id=uid,
                name=name, description=f"{root} releases {payload} on impact. Adapted from {mod}.",
                author="Arendeth", tags=["Arendeth",mod], width=5, height=5, activeBank=0,
                banks=[dict(index=0,cells=cells)])
    result["arendeth_spatial_compression"]["description"] = "Mass Driver Pellet opens a four-second gravity well on impact. It shrinks to half its radius, pulling enemies inward and crushing tightly packed groups."
    result["arendeth_dimensional_collapse"]["description"] = "Hit an enemy to open a rift pair. Shoot the black hole or hit another enemy before it closes to detonate the entrance. Power rises from 50% to 100% with age."
    pair = json.loads((PLUGIN/"Templates/arendeth_rift_pair.json").read_bytes())
    result[pair["id"]] = pair
    from d2_disasters import disasters
    result.update(disasters())
    result.update(knife_templates())
    for folder in folders:
        allowed = {1:keys(folder,"Spells"),3:keys(folder,"Modifiers"),4:keys(folder,"Triggers")}
        for doc in result.values():
            for cell in doc["banks"][0]["cells"]:
                if "recipe" in cell: continue
                if cell["key"] not in allowed[cell["type"]]:
                    raise ValueError((folder,cell))
    return result

def selected(p):
    # Only UI art and design metadata supplement the HD model inventory.
    if any("legacy" in part.lower() for part in p.parts):
        return False
    if p.name in {"DESIGN.md", "README.md"} and len(p.parts) == 1:
        return True
    return p.match("dev/briefs*.json") or any(p.match(pattern) for pattern in (
        "dev/art/emblem/*.png", "dev/art/scene/*.png", "dev/icons/*.png", "dev/icon_art/*.png"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mods",type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--install",action="store_true")
    mode.add_argument("--index-only",action="store_true")
    args = parser.parse_args()
    mods = {}
    for p in sorted(args.mods.glob("*/mod.json")):
        if p.parent.name not in CONTENT | REFERENCE: continue
        try:
            meta = json.loads(p.read_bytes())
        except (UnicodeError, ValueError):
            print("Skipping malformed metadata", p)
            continue
        if meta.get("author") == "Arendeth":
            mods[p.parent.name] = meta.get("version")
    missing = (CONTENT | REFERENCE) - mods.keys()
    if missing: raise ValueError(f"Missing D2RMM sources: {sorted(missing)}")
    folders = [PLUGIN,LIVE] if args.install else [PLUGIN]
    docs = templates(mods,folders)
    files = {}
    for mod in mods:
        base = args.mods/mod
        for p in sorted(base.rglob("*")):
            if mod in BODIES and p.suffix.lower() in {".glb",".fbx"}:
                continue  # Use reviewed hd/character inputs through d2_native.
            if selected(p.relative_to(base)) and p.is_file() and p.resolve().is_relative_to(base.resolve()):
                rel = p.relative_to(args.mods).as_posix()
                data = p.read_bytes()
                add(OUT/rel,data)
                files[rel] = sha256(data).hexdigest()
    briefs = {}
    for p in sorted((OUT/"SkillPageIcons/dev").glob("briefs*.json")):
        for rows in json.loads(p.read_bytes())["classes"].values():
            for row in rows:
                if row["mod"] in mods:
                    key = (row["mod"],row["key"])
                    if key not in briefs or p.name == "briefs.json":
                        briefs[key] = dict(row,source=p.name)
    from d2_native.hd_references import inventory
    hd = inventory(args.mods)
    cards = []
    for mod, rows in hd.items():
        for row in rows:
            paths = [row[k] for k in ("model", "skeleton", "animations", "stateMachine") if k in row]
            links = [(args.mods / mod / path).resolve().as_uri() for path in paths]
            cards.append([mod, row["name"], "HD " + row["kind"], links, " | ".join(paths)])
    used = set()
    for (mod,name),row in briefs.items():
        paths = [f"SkillPageIcons/dev/art/{style}/{slug(name)}.png" for style in ("scene","emblem")]
        art = [p for p in paths if p in files]
        used.update(art)
        cards.append([mod,name,"Skill",art," ".join(str(row.get(k,"")) for k in ("subject","color","scene"))])
    for rel in files:
        if rel in used:
            continue
        p = Path(rel)
        kind = {".glb":"Model",".fbx":"Model",".mp4":"Motion",".gif":"Motion",".md":"Design",".json":"Recipe"}.get(p.suffix,"Art")
        cards.append([p.parts[0],p.stem,kind,[rel],rel])
    for uid,doc in docs.items():
        mod = doc["tags"][1]
        art = next((c[3] for c in cards if c[:2]==[mod,doc["name"]]),[])
        if not art:
            art = [p for p in files if p.startswith(mod+"/dev/") and p.endswith("/"+uid[9:]+".png")]
        if not art:
            raise ValueError("No matching skill art for "+uid)
        cards.insert(0,[mod,doc["name"],"Spell Grid",art,doc["description"]])
    (OUT/"hd_references.json").write_bytes(encode(hd))
    manifest = dict(hdReferences="hd_references.json", versions=mods,sha256=files,skills=list(briefs.values()),templates=list(docs))
    (OUT/"manifest.json").write_bytes(encode(manifest))
    (OUT/"index.html").write_text(PAGE.replace("/*DATA*/",json.dumps(cards).replace("<",r"\u003c")),encoding="utf8")
    if args.index_only:
        print(len(files), "UI and design files,", sum(map(len, hd.values())), "HD models")
        return
    for folder in folders:
        for uid,doc in docs.items():
            data = (PLUGIN/"Templates/arendeth_rift_pair.json").read_bytes() if uid=="arendeth_rift_pair" else encode(doc)
            add(folder/"Templates"/(uid+".json"),data)
    print(len(mods),"authored mods,",len(briefs),"unique briefs,",len(docs),"templates",Counter(Path(p).suffix for p in files))

PAGE = """<!doctype html><meta charset="utf-8"><title>Arcane Conduit · Arendeth</title>
<style>body{margin:4%;background:#101821;color:#e2edf5;font:16px system-ui}input,select,button{padding:10px;margin:4px;background:#203446;color:white;border:1px solid #648398}main{display:grid;grid-template-columns:repeat(auto-fill,minmax(265px,1fr));gap:16px;margin:18px 0}article{background:#192632;padding:16px;overflow-wrap:anywhere}a,small{color:#8ce1d8}img{max-width:48%;height:126px;object-fit:contain}a:only-child img{max-width:100%}h3{margin:10px 0}p{color:#bdcdd8}</style>
<h1>Arcane Conduit · Arendeth HD references</h1><p>HD links open local D2RMM assets. Skill illustrations are UI references.</p>
<input id="q" placeholder="Search skills and files"><select id="mod"></select><select id="kind"></select>
<button id="prev">Previous</button><button id="next">Next</button> <span id="count"></span><main id="grid"></main>
<script>
const cards=/*DATA*/;
const [q,mod,kind,prev,next,count,grid]=['q','mod','kind','prev','next','count','grid'].map(id=>document.getElementById(id));
let start=0;
for(const [el,i,label] of [[mod,0,'All mods'],[kind,2,'All types']]){
 el.add(new Option(label,''));
 for(const v of [...new Set(cards.map(c=>c[i]))].sort())el.add(new Option(v,v));
}
function render(){
 const rows=cards.filter(c=>(!mod.value||mod.value===c[0])&&(!kind.value||kind.value===c[2])&&c.join(' ').toLowerCase().includes(q.value.toLowerCase()));
 grid.replaceChildren();prev.disabled=!start;next.disabled=start+48>=rows.length;
 count.textContent=(rows.length?start+1:0)+'–'+Math.min(start+48,rows.length)+' of '+rows.length;
 for(const [m,n,k,paths,desc] of rows.slice(start,start+48)){
 const card=document.createElement('article');grid.append(card);
 function put(tag,t){const el=document.createElement(tag);card.append(el);el.textContent=t;return el}
 put('small',m+' · '+k);put('h3',n);const box=put('div','');
 for(const p of paths){const a=document.createElement('a');box.append(a);a.href=p.startsWith('file:///')?p:p.split('/').map(encodeURIComponent).join('/');a.target='_blank';
 if(/\\.(png|gif|webp)$/i.test(p)){const img=new Image();img.src=a.href;img.alt=n;a.append(img)}else a.textContent=p.split('/').pop()}
 if(!paths.length)put('small','Brief only');put('p',desc);
 }}
for(const el of [q,mod,kind])el.oninput=()=>{start=0;render()};
prev.onclick=()=>{start-=48;render()};next.onclick=()=>{start+=48;render()};render();
</script>"""
if __name__=="__main__":
    main()
