"""Explicit, non-destructive raw-asset pipeline. No donor/game archives scanned."""
from pathlib import Path, PurePosixPath
import hashlib
import json
import re
import shutil
import subprocess
from assets.contract import glb_report, normalize_json
from shared.incremental import key as cache_key

SCRIPT = Path(__file__).resolve().with_name("blender_convert.py")
MODEL_EXT={".blend",".glb",".gltf",".fbx",".obj"}
TEX_EXT={".png",".tga",".dds",".jpg",".jpeg",".tif",".tiff"}
FORMATS={"albedo":"BC7_UNORM_SRGB","normal":"BC5_UNORM","mask":"BC7_UNORM","emissive":"BC7_UNORM_SRGB"}


def relative(s):
    if not isinstance(s,str) or not s or "\\" in s or ":" in s or s.startswith("/") or any(p in (".","..","") for p in s.split("/")):
        raise ValueError("Invalid relative asset path "+str(s))
    return Path(*PurePosixPath(s).parts)


def raw_path(root,s):
    p=(root/relative(s)).resolve()
    if not p.is_relative_to(root) or not p.is_file():
        raise ValueError("Missing or escaping raw asset "+s)
    return p


def hash_file(p):
    h=hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda:f.read(1024*1024),b""): h.update(chunk)
    return h.hexdigest()


def scan_candidates(raw):
    if not raw.is_dir(): raise ValueError("Raw asset root is not a directory")
    result=[]
    for p in sorted(raw.rglob("*")):
        if p.is_symlink() or not p.is_file() or not p.resolve().is_relative_to(raw): continue
        ext=p.suffix.lower()
        if ext not in MODEL_EXT|TEX_EXT|{".nif",".mesh",".hkx",".rig",".anims",".mat",".physics",".json"}: continue
        result.append({"source":p.relative_to(raw).as_posix(),"kind":"model" if ext in MODEL_EXT|{".nif",".mesh"} else "texture" if ext in TEX_EXT else "inspect",
                       "sha256":hash_file(p),"rights":"unreviewed"})
    return {"version":1,"candidates":result,"note":"Review provenance and choose target paths in an asset manifest before conversion."}


def asset_jobs(manifest, raw, out, targets, args):
    if manifest.get("version")!=1 or not isinstance(manifest.get("assets"),list):
        raise ValueError("Invalid raw assets manifest")
    jobs=[]; seen=set(); output_paths=set()
    for row in manifest["assets"]:
        uid=row["id"]
        if not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,63}",uid) or uid in seen:
            raise ValueError("Invalid/duplicate asset ID "+uid)
        seen.add(uid)
        if row.get("rights") not in ("original","permission"):
            raise ValueError("Asset not cleared for port: "+uid)
        original=raw_path(raw,row["source"])
        kind=row["kind"]
        if kind not in ("model","texture","skeleton","animation","material","physics","vfx"):
            raise ValueError("Unknown asset kind "+kind)
        for target in targets:
            src=original
            cfg=row.get(target)
            if cfg is None: continue
            rel=relative(cfg["path"])
            folder=out/target
            work=folder/"work"/uid
            namespace=folder/("Data" if target=="skyrim" else "source/archive")
            dest=namespace/rel
            if str(dest).casefold() in output_paths: raise ValueError("Output collision "+str(rel))
            output_paths.add(str(dest).casefold())
            job={"id":uid,"target":target,"kind":kind,"source":str(src),"sha256":hash_file(src),
                 "output":str(dest),"status":"planned","steps":[]}
            def command(argv,output):
                job["steps"].append({"command":[str(x) for x in argv],"output":str(output)})
            def copy(src,dest):
                job["steps"].append({"copy":[str(src),str(dest)],"output":str(dest)})
            def blender(output,fmt):
                command([args.blender,"--background","--python-exit-code","1","--python",SCRIPT,"--",
                         "--source",src,"--output",output,"--format",fmt,
                         "--kind",kind,"--nif-options",json.dumps(cfg.get("nifOptions",{}))],output)
            # Explicit external adapters can decode owned Starfield resources and
            # encode target-specific formats. No arbitrary commands from manifest.
            dependencies=[raw_path(raw,p) for p in row.get("dependencies",[])]
            if cfg.get("seed"): dependencies.append(raw_path(raw,cfg["seed"]))
            job["dependencies"]={str(p.relative_to(raw)):hash_file(p) for p in dependencies}
            if src.suffix.lower() not in MODEL_EXT and kind in ("model","skeleton","animation"):
                adapter=getattr(args,"starfield_decoder",None)
                if not adapter:
                    job["status"]="needs-starfield-decoder"
                    jobs.append(job); continue
                decoded=work/"decoded.glb"
                command([adapter,"--kind",kind,"--source",src,"--raw-root",raw,"--output",decoded],decoded)
                src=decoded
            if kind=="model":
                if src.suffix.lower() not in MODEL_EXT: raise ValueError("Raw model format unsupported "+uid)
                if target=="skyrim":
                    if dest.suffix.lower()!=".nif" or rel.parts[0].lower()!="meshes":
                        raise ValueError("Skyrim models must target meshes/*.nif")
                    blender(dest,"nif")
                else:
                    if dest.suffix.lower()!=".mesh": raise ValueError("Cyberpunk model target must be .mesh")
                    inter=folder/"source/raw"/rel.with_suffix(".glb")
                    blender(inter,"glb")
                    if not cfg.get("seed"):
                        job["status"]="needs-authored-redengine-resource"
                    else:
                        seed=raw_path(raw,cfg["seed"])
                        if seed.suffix.lower()!=".mesh": raise ValueError("Expected own .mesh seed")
                        copy(seed,dest)
                        command([args.wolvenkit,"import","-p",inter,"-o",dest.parent,"--keep"],dest)
            elif kind in ("skeleton","animation"):
                ext=(".nif" if kind=="skeleton" else ".hkx") if target=="skyrim" else (".rig" if kind=="skeleton" else ".anims")
                if dest.suffix.lower()!=ext: raise ValueError("Expected "+ext)
                inter=work/(kind+".glb")
                blender(inter,"glb")
                job["status"]="needs-target-rig-animation-adapter"
                adapter=getattr(args,target+"_encoder",None)
                if adapter:
                    command([adapter,"--kind",kind,"--source",inter,"--raw-root",raw,"--output",dest],dest)
                    job["status"]="planned"
            elif kind in ("material","physics"):
                if src.suffix.lower()!=".json":
                    job["status"]="needs-portable-"+kind+"-description"
                else:
                    neutral=work/(kind+".json")
                    job["steps"].append({"normalize":kind,"source":str(src),"output":str(neutral)})
                    adapter=getattr(args,target+"_encoder",None)
                    if adapter:
                        command([adapter,"--kind",kind,"--source",neutral,"--raw-root",raw,"--output",dest],dest)
                    else:
                        job["status"]="needs-target-"+kind+"-adapter"
            elif kind=="texture":
                if src.suffix.lower() not in TEX_EXT: raise ValueError("Unsupported texture format "+uid)
                if row.get("role") not in FORMATS: raise ValueError("Texture role must be explicit")
                if target=="skyrim":
                    if dest.suffix.lower()!=".dds" or rel.parts[0].lower()!="textures":
                        raise ValueError("Skyrim textures must target textures/*.dds")
                    dds=dest
                else:
                    if dest.suffix.lower()!=".xbm": raise ValueError("Cyberpunk texture target must be .xbm")
                    dds=folder/"source/raw"/rel.with_suffix(".dds")
                # texconv names the output after the input stem.
                local=work/(dds.stem+src.suffix.lower())
                copy(src,local)
                command([args.texconv,"-y","-f",FORMATS[row["role"]],"-o",dds.parent,local],dds)
                if target=="cyberpunk":
                    if not cfg.get("seed"):
                        job["status"]="needs-authored-redengine-resource"
                    else:
                        seed=raw_path(raw,cfg["seed"])
                        if seed.suffix.lower()!=".xbm": raise ValueError("Expected own .xbm seed")
                        copy(seed,dest)
                        command([args.wolvenkit,"import","-p",dds,"-o",dest.parent,"--keep"],dest)
            else:
                job["status"]="needs-target-authoring"
                job["detail"]="Export rig/animation, shader graph or VFX with a target-specific adapter; no binary relabeling."
            jobs.append(job)
    return jobs


def run_jobs(jobs,out,previous=None):
    outputs={}
    old={}
    if previous:
        try:
            old=json.loads((previous/"assets-report.json").read_text())
        except (OSError,ValueError):
            old={}
    for job in jobs:
        # Cache key includes source/dependency bytes, adapter executable bytes
        # where accessible, options and converter source. Temp path is normalized.
        cmds=[]
        tools={}
        for step in job["steps"]:
            # Replace the JSON-escaped path, including escaped Windows separators.
            encoded_out = json.dumps(str(out))[1:-1]
            cmds.append(json.dumps(step,sort_keys=True).replace(encoded_out,"$OUT"))
            if "command" in step:
                exe=step["command"][0]
                resolved=shutil.which(exe)
                tools[exe]=hash_file(Path(resolved)) if resolved and Path(resolved).is_file() else None
        job["cacheKey"]=cache_key({"source":job["sha256"],"deps":job.get("dependencies",{}),
             "steps":cmds,"tools":tools,"pipeline":hash_file(Path(__file__)),"blender":hash_file(SCRIPT),
             "contract":hash_file(Path(__file__).with_name("contract.py"))})
        job["reused"]=False
        # Reuse whole jobs only if all expected outputs, including intermediate
        # products, are present and unchanged. Unresolved jobs stay unresolved.
        old_job=next((j for j in old.get("assets",[]) if j.get("id")==job["id"] and
                      j.get("target")==job["target"] and j.get("cacheKey")==job["cacheKey"]),None)
        expected={Path(s["output"]).relative_to(out).as_posix() for s in job["steps"]}
        prior={o["path"]:o for o in old.get("outputs",[]) if o.get("asset")==job["id"] and o.get("target")==job["target"]}
        if old_job and expected and expected==set(prior) and all(tools.values()):
            try:
                if all(raw_path(previous.resolve(),k).is_file() and hash_file(raw_path(previous.resolve(),k))==prior[k]["sha256"] for k in expected):
                    for k in expected:
                        dest=out/relative(k);dest.parent.mkdir(parents=True,exist_ok=True)
                        shutil.copyfile(raw_path(previous.resolve(),k),dest)
                        outputs[k]=prior[k]
                    job["status"]=old_job["status"]
                    job["reused"]=True
                    if "glbInspection" in old_job: job["glbInspection"]=old_job["glbInspection"]
                    continue
            except (ValueError,OSError,KeyError): pass
        for step in job["steps"]:
            p=Path(step["output"])
            p.parent.mkdir(parents=True,exist_ok=True)
            prior=hash_file(p) if p.is_file() else None
            if "normalize" in step:
                p.write_text(json.dumps(normalize_json(Path(step["source"]),step["normalize"]),indent=2)+"\n")
            elif "copy" in step:
                shutil.copyfile(*step["copy"])
            else:
                subprocess.run(step["command"],check=True)
            if not p.is_file() or not p.stat().st_size:
                raise ValueError("Tool did not create "+str(p))
            digest=hash_file(p)
            if "command" in step and prior==digest:
                raise ValueError("Conversion left seed unchanged: "+str(p))
            # Validate file signatures in addition to the tool exit status.
            with p.open("rb") as f: sig=f.read(64)
            ext=p.suffix.lower()
            if ext==".glb":
                report=glb_report(p)
                if job["kind"]=="animation" and not report["animations"]: raise ValueError("No animation channels")
                if job["kind"]=="skeleton" and not report["nodes"]: raise ValueError("No skeleton nodes")
                job["glbInspection"]=report
            if ext==".nif" and not sig.startswith((b"Gamebryo File Format",b"NetImmerse File Format")):
                raise ValueError("Invalid NIF "+str(p))
            if ext==".dds" and sig[:4]!=b"DDS ": raise ValueError("Invalid DDS "+str(p))
            if ext in (".mesh",".xbm",".rig",".anims",".mi",".phys") and sig[:4]!=b"CR2W": raise ValueError("Invalid REDengine resource "+str(p))
            outputs[p.relative_to(out).as_posix()]={"asset":job["id"],"target":job["target"],"path":p.relative_to(out).as_posix(),"sha256":digest,"role":"copied-input" if "copy" in step else "converted"}
        if job["status"]=="planned": job["status"]="converted-unverified-in-game"
    report={"version":1,"assets":[{k:(str(Path(v).relative_to(out)) if k=="output" else v) for k,v in j.items() if k!="steps"} for j in jobs],
            "outputs":list(outputs.values()),"playtested":False}
    (out/"assets-report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    return report
