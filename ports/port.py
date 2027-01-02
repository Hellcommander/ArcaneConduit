"""Build Skyrim/Cyberpunk source projects from the canonical Arcane Conduit DB.

Run from any directory. It writes only to a new output directory and does not
install into a game. See README.md for the port contract and limitations.
"""
from __future__ import annotations
import argparse
import collections
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import os

from bridge import generate, clean_psc
from shared.plugin_plan import plan as plugin_plan
from shared.incremental import inventory, key, reuse
from shared.catalog import generate as generate_catalog
from assets.pipeline import asset_jobs, run_jobs, scan_candidates

ROOT = Path(__file__).resolve().parents[1]
PORTS = Path(__file__).resolve().parent
PLUGIN = Path("MadScience/plugins/ArcaneConduit")
TARGETS = ("skyrim", "cyberpunk")


def load(p):
    return json.loads(p.read_text(encoding="utf-8-sig"))


def dump(p, value):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False)+"\n", encoding="utf-8")


def hash_json(db):
    return hashlib.sha256(json.dumps(db, sort_keys=True, ensure_ascii=False, separators=(",", ":"),
                                    allow_nan=False).encode("utf-8")).hexdigest()[:32]


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def indexed(rows, field):
    result={}
    for row in rows:
        key=row[field]
        if not isinstance(key,str) or not key or key in result:
            raise ValueError("Duplicate/invalid "+field+": "+str(key))
        result[key]=row
    return result


def finite(n, limit):
    return type(n) in (int,float) and math.isfinite(n) and 0 <= n <= limit


def validate(db, parts, components):
    if db.get("schema") != "arcane-conduit-spelldb" or db.get("version") != 1:
        raise ValueError("Unsupported SpellDB")
    if parts.get("version") != 1 or parts.get("pack") != hash_json(db):
        raise ValueError("spell_parts.json is stale or does not match spells.db.json")
    if components.get("version") != 1:
        raise ValueError("Incompatible components.json")
    forms=indexed(db["forms"],"rune")
    arch=indexed(db["archetypes"],"key")
    flags=indexed(db["behaviors"],"key")
    if set(parts["presets"]) != set(forms):
        raise ValueError("Missing or extra component presets")
    for table in ("elements","modifiers","triggers"):
        indexed(db[table],"rune")
    for name,row in parts["payloads"].items():
        if not isinstance(row,list) or not 1 <= len(row) <= 12:
            raise ValueError("Invalid payload "+name)
        for effect in row:
            if (not isinstance(effect,list) or len(effect)!=4 or effect[0] not in arch or
                not all(finite(n,cap) for n,cap in zip(effect[1:],(10_000_000,1400,60)))):
                raise ValueError("Invalid effect "+name)
    for name,row in parts["patterns"].items():
        if (not isinstance(row,list) or len(row)>7 or any(x not in flags for x in row)
            or len(set(row))!=len(row)):
            raise ValueError("Invalid pattern "+name)
    for rune,p in parts["presets"].items():
        if (set(p)!={"payload","pattern","school","material"} or
            p["payload"] not in parts["payloads"] or p["pattern"] not in parts["patterns"] or
            p["school"] not in {f["school"] for f in forms.values()} or
            p["material"] not in {f["material"] for f in forms.values()}):
            raise ValueError("Invalid preset "+rune)
    for table in ("projectiles","explosions"):
        if not isinstance(components[table],dict):
            raise ValueError("Invalid component table "+table)
    return forms,arch,flags


def stable_id(target, kind, key):
    # Symbolic IDs only. No load-order bit patterns or numeric FormIDs copied.
    prefix="ACPort_" if target=="skyrim" else "ArcaneConduit.Port."
    slug=re.sub(r"[^A-Za-z0-9_]","_",key)[:35]
    return prefix+kind+"_"+slug+"_"+hashlib.sha256((kind+"\0"+key).encode()).hexdigest()[:16]


def binding_plan(db,parts,components,target):
    forms,arch,flags=validate(db,parts,components)
    b={}
    def require(kind,key):
        if not key: return None
        k=kind+":"+key
        if k not in b:
            b[k]={"kind":kind,"source":key,"symbol":stable_id(target,kind,key),
                  "status":"unbound"}
        return k
    effect_kinds={"skyrim":"MagicEffect","cyberpunk":"EffectHandler"}
    projectile_kinds={"skyrim":"Projectile","cyberpunk":"ProjectileResource"}
    explosion_kinds={"skyrim":"Explosion","cyberpunk":"ImpactResource"}
    recipes={}
    for rune,f in forms.items():
        p=parts["presets"][rune]
        needs=[]
        for e in parts["payloads"][p["payload"]]:
            needs.append(require(effect_kinds[target],e[0]))
        for behavior in parts["patterns"][p["pattern"]]:
            needs.append(require("Behavior",behavior))
        if f.get("hazard"):
            needs.append(require("HazardVisual",f["hazard"]))
        if f.get("projectile"):
            needs.append(require(projectile_kinds[target],json.dumps(f["projectile"],sort_keys=True) if not isinstance(f["projectile"],str) else f["projectile"]))
        if f.get("explosion"):
            needs.append(require(explosion_kinds[target],json.dumps(f["explosion"],sort_keys=True) if not isinstance(f["explosion"],str) else f["explosion"]))
        # Preserve delivery fields and legacy indices; use parts as effective
        # payload/pattern instead of reintroducing stale catalog values.
        recipes[rune]={"id":stable_id(target,"Spell",rune),"rune":rune,
                       "name":f["name"],"cost":f["cost"],"school":p["school"],"material":p["material"],
                       "payload":p["payload"],"pattern":p["pattern"],
                       "sourceDelivery":{key:f[key] for key in ("delivery","castType","projectile","explosion","range","life","extra","legacyIndex","order") if key in f},
                       "requiredBindings":sorted(set(needs)),
                       "runtime":"not-wired"}
    for key in components["projectiles"]:
        require(projectile_kinds[target],key)
    for key in components["explosions"]:
        require(explosion_kinds[target],key)
    for table,fields in (("elements",("payloadSpell",)),("modifiers",("addSpell","overrideSpell"))):
        for row in db[table]:
            for field in fields:
                if row.get(field): require("ExternalSpell",row[field])
    for row in db["triggers"]:
        require("Trigger",row["kind"])
    dynamic={}
    keys={a["edid"]:a["key"] for a in arch.values()}
    for key,recipe in db.get("dynamicPresets",{}).items():
        if not isinstance(recipe,list) or len(recipe)!=3 or not isinstance(recipe[2],dict):
            raise ValueError("Invalid dynamic recipe "+key)
        spec=recipe[2]
        needs=[]
        for group in ("effects","payload"):
            effects=spec.get(group)
            if not effects: continue
            if not isinstance(effects[0],list): effects=[effects]
            for row in effects:
                if not isinstance(row,list) or len(row)!=3 or row[0] not in keys:
                    raise ValueError("Unknown dynamic payload in "+key)
                needs.append(require(effect_kinds[target],keys[row[0]]))
        if spec.get("record"):
            record=spec["record"]
            if len(record)!=10: raise ValueError("Bad record shape "+key)
            for i,cat,kind in ((0,"projectiles",projectile_kinds[target]),(4,"explosions",explosion_kinds[target]),(7,"projectiles",projectile_kinds[target])):
                if record[i]:
                    if record[i] not in components[cat]: raise ValueError("Unknown projectile/impact donor "+str(record[i]))
                    needs.append(require(kind,record[i]))
        for name in ("field","behavior","target","impactShape","shape","flight"):
            if spec.get(name):
                v=spec[name]
                needs.append(require("Recipe_"+name,v if isinstance(v,str) else json.dumps(v,sort_keys=True)))
        if spec.get("when"): needs.append(require("RecipeTrigger",str(spec["when"][0])))
        dynamic[key]={"runtime":"not-wired","id":stable_id(target,"Recipe",key),
                      "requiredBindings":sorted(set(needs)),
                      "options":sorted(spec)}
    return {"version":1,"target":target,"sourcePack":parts["pack"],"forms":recipes,"bindings":b,
            "dynamicPresets":dynamic,
            "note":"Source plan, not engine records. No Starfield numeric IDs or resource paths are valid target records."}


def inventory_native(repo):
    result=[]
    # Classify conservatively: no engine include is not proof of portability.
    for p in sorted((repo/"MadScience").rglob("*")):
        if not p.is_file() or p.suffix.lower() not in {".h",".hpp",".cpp",".inl"}:
            continue
        text=p.read_text(encoding="utf-8-sig",errors="replace")
        markers=sorted(set(re.findall(r"\b(?:RE|REX|REL|SFSE|SFCF)::\w+|[\"<](?:RE|SFSE|REL|REX)/[^\">\n]+",text)))
        loc=p.relative_to(repo).as_posix()
        status="reused-tested" if loc==str(PLUGIN/"src/EssencePool.h").replace("\\","/") else "engine-adapter" if markers else "dependency-review"
        result.append({"path":loc,"status":status,"engineReferences":markers})
    return result


def inventory_scripts(repo):
    result=[]
    for p in sorted((repo/"Papyrus/Source").rglob("*.psc")):
        s=clean_psc(p.read_text(encoding="utf-8-sig",errors="strict"))
        calls=collections.Counter(re.findall(r"\b(\w+\.\w+)\s*\(",s))
        events=re.findall(r"^\s*Event\s+([\w.]+)",s,re.I|re.M)
        result.append({"path":p.relative_to(repo).as_posix(),"status":"review-required",
                       "events":events,"qualifiedCalls":dict(sorted(calls.items()))})
    return result


def copy_templates(repo,out):
    templates=repo/PLUGIN/"Templates"
    count=0; ids=set()
    for p in sorted(templates.rglob("*.json")):
        d=load(p)
        if not isinstance(d,dict) or d.get("schema")!="arcane-conduit-template":
            continue
        if d.get("version")!=1 or not d.get("id") or d["id"] in ids:
            raise ValueError("Bad/duplicate template "+str(p))
        ids.add(d["id"])
        # Exact original bytes: future grid/recipe/relay fields survive.
        dst=out/p.relative_to(templates)
        dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(p,dst)
        count+=1
    return count


def essence_defaults(repo,out):
    text=(repo/PLUGIN/"ArcaneConduit.ini").read_text(encoding="utf-8-sig")
    section=re.search(r"^\[Essence\]\s*\n(.*?)(?=^\[|\Z)",text,re.M|re.S)
    values={}
    for line in section[1].splitlines():
        if not line.strip().startswith(";") and "=" in line:
            k,v=line.split("=",1); values[k.strip()]=v.strip()
    if values["bManaModel"]!="1":
        raise ValueError("Port core supports mana model only (not reactor/oxygen model)")
    fields={"Base":"fMaxEssence","PerRank":"fMaxPerRank","RegenPct":"fRegenPctOfMax",
            "Delay":"fRegenDelay","CombatMult":"fCombatRegenMult"}
    lines=["#pragma once","namespace ACport::Defaults {"]
    for name,k in fields.items():
        v=float(values[k])
        if not finite(v,10000000): raise ValueError("Bad essence config "+k)
        lines.append(f"inline constexpr float {name} = {v!r}f;")
    (out/"EssenceDefaults.hpp").write_text("\n".join(lines+["}",""]),encoding="utf-8")


def build(repo,dbdir,out,targets,previous=None):
    db=load(dbdir/"spells.db.json")
    parts=load(dbdir/"spell_parts.json")
    components=load(dbdir/"components.json")
    validate(db,parts,components)
    # Preserve the digest-bound source documents. Source hashes make it easy
    # to tell a stale port from a new Starfield build.
    native=inventory_native(repo)
    scripts=inventory_scripts(repo)
    bridge=(repo/"Papyrus/Source/arc_conduitbridge.psc").read_text(encoding="utf-8-sig")
    manifest={"version":1,"sourcePack":parts["pack"],"sourceFiles":{},"targets":{}}
    names=["spells.db.json","spell_parts.json","components.json"]
    # JSON is the validated portable input. ACDB is a Starfield runtime pack;
    # do not silently forward a binary whose chunk CRCs were not checked here.
    for n in names: manifest["sourceFiles"][n]=sha(dbdir/n)
    for p in (repo/PLUGIN/"ArcaneConduit.ini",repo/PLUGIN/"src/EssencePool.h",repo/"Papyrus/Source/arc_conduitbridge.psc"):
        manifest["sourceFiles"][p.relative_to(repo).as_posix()]=sha(p)
    fingerprint=key({"toolkit":inventory(PORTS),"db":manifest["sourceFiles"],
                     "engine":inventory(repo/"MadScience"),"scripts":inventory(repo/"Papyrus"),"targets":targets})
    manifest["cacheKey"]=fingerprint
    if previous:
        try:
            old=load(previous/"port-manifest.json")
            if old.get("cacheKey")==fingerprint and reuse(previous,out,old["outputHashes"]):
                old["reused"]=True
                dump(out/"port-manifest.json",old)
                return old
        except (ValueError,KeyError,OSError,TypeError):
            pass
    for t in targets:
        target=out/t
        data=target/"data"
        data.mkdir(parents=True)
        for n in names: shutil.copyfile(dbdir/n,data/n)
        ntemplates=copy_templates(repo,data/"Templates")
        plan=binding_plan(db,parts,components,t)
        dump(target/"records.plan.json",plan)
        # Record allocation is a symbolic policy, not a plugin writer.
        counts=collections.Counter(b["kind"] for b in plan["bindings"].values())
        virtual={"Behavior","Trigger","RecipeTrigger","Recipe_field","Recipe_behavior","Recipe_target","Recipe_impactShape","Recipe_shape","Recipe_flight"}
        dump(target/"allocation.plan.json",{
            "version":1,"target":t,"sourcePack":parts["pack"],
            "numericIdsAllocated":0,"virtualSpells":list(plan["forms"]),"virtualRecipes":list(plan["dynamicPresets"]),
            "bindings":[{"key":k,"symbol":v["symbol"],"policy":
            ("runtime-handler" if v["kind"] in virtual else "resolve-existing-or-author-shared-resource")}
            for k,v in sorted(plan["bindings"].items())],
            "counts":dict(counts),"note":"Never copy Starfield IDs. Resolve existing target records first; allocate persistent records only for proven engine consumers. Runtime handles are not engine FormIDs/TweakDBIDs."})
        audit=generate(bridge,target,t)
        dump(target/"migration.json",{"native":native,"scripts":scripts,"bridge":audit})
        shutil.copyfile(PORTS/"native/Essence.hpp",target/"native/Essence.hpp")
        shutil.copyfile(repo/PLUGIN/"src/EssencePool.h",target/"native/EssencePool.h")
        for h in ("SpellLimits.h","SpellComponents.h"):
            if (repo/PLUGIN/"src"/h).is_file():
                shutil.copyfile(repo/PLUGIN/"src"/h,target/"native"/h)
        for h in ("SpellRuntime.hpp","VirtualRecords.hpp","Summons.hpp","CatalogRuntime.hpp","test_runtime.cpp"):
            shutil.copyfile(PORTS/"native"/h,target/"native"/h)
        if t == "skyrim":
            shutil.copyfile(PORTS/"native/SkyrimConduit.hpp", target/"native/SkyrimConduit.hpp")
        generate_catalog(db,parts,target/"native/BuiltinCatalog.hpp")
        essence_defaults(repo,target/"native")
        shutil.copyfile(PORTS/"native/test_essence.cpp",target/"native/test_essence.cpp")
        shutil.copyfile(PORTS/"native"/(t+".cmake"),target/"native/CMakeLists.txt")
        for n in ("LICENSE","EXCEPTIONS","CREDITS.md"):
            if (repo/"MadScience"/n).is_file(): shutil.copyfile(repo/"MadScience"/n,target/n)
        manifest["targets"][t]={"forms":len(plan["forms"]),"dynamicPresets":len(plan["dynamicPresets"]),
            "sharedPayloads":len(parts["payloads"]),"sharedPatterns":len(parts["patterns"]),"templates":ntemplates,
            "bindingsUnresolved":len(plan["bindings"]),"nativeDeclarationsAdapted":sum(x["status"]=="adapter-source" for x in audit),
            "nativeDeclarationsPending":sum(x["status"]=="requires-engine-adapter" for x in audit),
            "castingResource": "magicka" if t == "skyrim" else "conduit-charge",
            "playable":False,"sdkBuild":"not-run","scriptCompile":"not-run","gameTest":"not-run"}
    manifest["reused"]=False
    manifest["outputHashes"]=inventory(out)
    dump(out/"port-manifest.json",manifest)
    return manifest


def atomic_output(out,fn):
    # Never mix stale outputs or overwrite an existing game/mod folder.
    out=out.resolve()
    if out.exists(): raise FileExistsError("Choose a fresh output directory: "+str(out))
    out.parent.mkdir(parents=True,exist_ok=True)
    temp=Path(tempfile.mkdtemp(prefix=".acport-",dir=out.parent))
    try:
        value=fn(temp)
        temp.rename(out)
        return value
    finally:
        if temp.exists(): shutil.rmtree(temp)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest="command",required=True)
    b=sub.add_parser("build")
    b.add_argument("--repo",type=Path,default=ROOT)
    b.add_argument("--db",type=Path,help="Explicit DB folder. If omitted run upstream spell_db.py build into a temporary folder.")
    b.add_argument("--out",type=Path,required=True)
    b.add_argument("--target",choices=(*TARGETS,"both"),default="both")
    b.add_argument("--previous",type=Path,help="Verified previous build for unchanged input reuse")
    b.add_argument("--strict",action="store_true",help="Nonzero exit while gameplay bindings remain unresolved.")
    p=sub.add_parser("plan-plugin",help="Map a normalized Starfield record export to a target authoring plan")
    p.add_argument("--records",type=Path,required=True)
    p.add_argument("--bindings",type=Path)
    p.add_argument("--target",choices=TARGETS,required=True)
    p.add_argument("--budget",type=int,default=2048)
    p.add_argument("--out",type=Path,required=True)
    i=sub.add_parser("scan-assets",help="Inventory raw model/texture candidates without approving rights or writing files")
    i.add_argument("--raw",type=Path,required=True)
    a=sub.add_parser("assets")
    a.add_argument("--manifest",type=Path,required=True)
    a.add_argument("--raw",type=Path,required=True)
    a.add_argument("--out",type=Path,required=True)
    a.add_argument("--target",choices=(*TARGETS,"both"),default="both")
    a.add_argument("--blender",default="blender")
    a.add_argument("--wolvenkit",default="WolvenKit.CLI")
    a.add_argument("--texconv",default="texconv")
    a.add_argument("--starfield-decoder",help="Explicit local adapter executable (owned Starfield assets to GLB)")
    a.add_argument("--skyrim-encoder",help="Explicit local adapter executable for target formats")
    a.add_argument("--cyberpunk-encoder",help="Explicit local adapter executable for target formats")
    a.add_argument("--previous",type=Path,help="Reuse verified unchanged asset jobs from a previous output")
    a.add_argument("--execute",action="store_true")
    args=parser.parse_args()
    if args.command=="plan-plugin":
        result=plugin_plan(load(args.records),args.target,load(args.bindings) if args.bindings else None,args.budget)
        atomic_output(args.out,lambda p:dump(p/"plugin.plan.json",result))
        print(json.dumps(result["counts"],indent=2));return 0
    if args.command=="scan-assets":
        print(json.dumps(scan_candidates(args.raw.resolve()),indent=2)); return 0
    targets=TARGETS if args.target=="both" else (args.target,)
    if args.command=="build":
        repo=args.repo.resolve()
        if args.db:
            manifest=atomic_output(args.out,lambda p:build(repo,args.db.resolve(),p,targets,args.previous))
        else:
            with tempfile.TemporaryDirectory() as d:
                subprocess.run([sys.executable,str(repo/"tools/spell_db.py"),"build","--out",d,"--legacy-ini",str(repo/PLUGIN/"ArcaneConduit.ini")],cwd=repo,check=True)
                manifest=atomic_output(args.out,lambda p:build(repo,Path(d),p,targets,args.previous))
        print(json.dumps(manifest,indent=2))
        return 2 if args.strict and any(x["bindingsUnresolved"] for x in manifest["targets"].values()) else 0
    manifest=load(args.manifest)
    if args.out.exists(): raise FileExistsError("Choose a fresh asset output directory")
    if not args.execute:
        plan=asset_jobs(manifest,args.raw.resolve(),args.out.resolve(),targets,args)
        print(json.dumps(plan,indent=2)); return 0
    def do(out):
        jobs=asset_jobs(manifest,args.raw.resolve(),out,targets,args)
        return run_jobs(jobs,out,args.previous)
    print(json.dumps(atomic_output(args.out,do),indent=2))
    return 0


if __name__=="__main__":
    try:
        raise SystemExit(main())
    except (ValueError,OSError,KeyError,TypeError,subprocess.CalledProcessError) as e:
        print(f"port error: {e}",file=sys.stderr)
        raise SystemExit(1)
