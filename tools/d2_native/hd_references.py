"""Resolve original HD models and rigs, including shared Runecaster skeletons."""
from pathlib import Path
import json
from d2_references import CONTENT, allowed


def rig_files(folder):
    folder = folder.resolve()
    name = folder.name
    if "legacy" in (s.lower() for s in folder.parts):
        raise ValueError(folder)
    actor = folder.with_name(name + ".json")
    skeleton = folder / "skeleton" / (name + ".skeleton")
    if actor.is_file():
        deps = json.loads(actor.read_bytes()).get("dependencies", {})
        refs = deps.get("skeletons", [])
        if refs:
            if len(refs) != 1:
                raise ValueError(f"Ambiguous skeleton for {name}")
            hd = next(p for p in folder.parents if p.name.lower() == "hd")
            ref = refs[0]["path"].replace("\\", "/")
            if not ref.lower().startswith("data/hd/character/") or ".." in ref.split("/"):
                raise ValueError(ref)
            skeleton = (hd / ref[8:]).resolve()
            if not skeleton.is_relative_to(hd / "character") or not allowed(
                    hd.parent.name, "character", skeleton.parent.parent.name):
                raise ValueError(ref)
    owner = skeleton.parent.parent
    bank = owner / "animation/combined.animations"
    machine = owner / (owner.name + "_state_machine.json")
    for path in (skeleton, bank):
        if not path.is_file():
            raise FileNotFoundError(path)
    return skeleton, bank, machine


def inventory(mods):
    result = {}
    for mod in sorted(CONTENT):
        base = (mods / mod).resolve()
        if json.loads((base / "mod.json").read_bytes())["author"] != "Arendeth":
            raise ValueError(mod)
        rows = []
        for model in sorted((base / "hd").rglob("*lod0.model")):
            kind = model.relative_to(base / "hd").parts[0]
            folder = model.parent
            name = folder.name if kind == "character" else model.stem.removesuffix("_lod0")
            if not allowed(mod, kind, name):
                continue
            def rel(path):
                return path.resolve().relative_to(base).as_posix()
            row = dict(name=name, kind=kind, model=rel(model))
            if kind == "character":
                skeleton, bank, machine = rig_files(folder)
                row.update(skeleton=rel(skeleton), animations=rel(bank),
                           lods=[rel(p) for p in sorted(folder.glob("torso_lod*.model"))])
                if machine.is_file():
                    row["stateMachine"] = rel(machine)
            rows.append(row)
        result[mod] = rows
    return result
