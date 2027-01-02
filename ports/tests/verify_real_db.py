"""Integration check against outputs from the real upstream generator."""
import json, pathlib, sys
db=pathlib.Path(sys.argv[1])
output=pathlib.Path(sys.argv[2])
read=lambda p:json.loads(p.read_text(encoding="utf-8"))
source=read(db/"spells.db.json")
parts=read(db/"spell_parts.json")
manifest=read(output/"port-manifest.json")
for target,info in manifest["targets"].items():
    root=output/target
    for n in ("spells.db.json","spell_parts.json","components.json"):
        assert (db/n).read_bytes()==(root/"data"/n).read_bytes(),n
    plan=read(root/"records.plan.json")
    assert set(plan["forms"])==set(parts["presets"])
    assert set(plan["dynamicPresets"])==set(source["dynamicPresets"])
    for r in source["forms"]:
        f=plan["forms"][r["rune"]]
        assert f["cost"]==r["cost"]
        assert f["sourceDelivery"]["legacyIndex"]==r["legacyIndex"]
        for key in ("payload","pattern","material","school"):
            assert f[key]==parts["presets"][r["rune"]][key]
        assert all(k in plan["bindings"] for k in f["requiredBindings"])
    for d in plan["dynamicPresets"].values():
        assert all(k in plan["bindings"] for k in d["requiredBindings"])
    symbols=[b["symbol"] for b in plan["bindings"].values()]+[f["id"] for f in plan["forms"].values()]+[d["id"] for d in plan["dynamicPresets"].values()]
    assert len(symbols)==len(set(symbols))
    assert info["playable"] is False
    print(f"{target}: {info['forms']} forms; {info['dynamicPresets']} dynamic presets; stable IDs, source parity, and binding references OK")
