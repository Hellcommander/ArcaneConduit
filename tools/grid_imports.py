"""Refresh the imported component index after rebuilding the Grid catalog."""
import json
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
grid = root / "UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/catalog.json"
templates = root / "MadScience/plugins/ArcaneConduit/Templates"


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def imports():
    profiles = read(root / "spells/ImportedSpellProfiles.json")
    from d2_cosmic import starters
    groups = {'Conduit / Starter missiles': starters(read(root / 'spells/catalog.json'))}
    for spell in read(root / "spells/catalog.json")["spells"]:
        if spell.get("source") != "flux":
            continue
        key = spell["id"]
        profile = profiles["Arc_Spell_" + key]
        groups.setdefault("Flux / " + spell["flux_system"], []).append({
            "rune": "form:" + key,
            "bolt": [2 if profile["homing"] else 1, 2 if profile["groundburst"] else 1,
                     profile["pierce"]]
        })
    for path in sorted(templates.glob("arendeth_*.json")):
        doc = read(path)
        cells = doc["banks"][doc["activeBank"]]["cells"]
        entry = {"name": doc["name"]}
        if "recipe" in cells[0]:
            assert len(cells) == 1 and cells[0]["preset"] == "d2:" + doc["id"]
            entry["recipe"] = cells[0]["recipe"][2]
        else:
            # Resolve original Grid forms against live names. A trigger or
            # modifier cell is context only, never a second payload spell.
            entry["forms"] = [cell["key"] for cell in cells if cell["type"] == 1]
            entry["links"] = [cell["key"] for cell in cells if cell["type"] != 1]
        groups.setdefault("D2R / " + doc["tags"][1], []).append(entry)
    return dict(sorted(groups.items()))


if __name__ == "__main__":
    catalog = read(grid)
    index = imports()
    if "--check" in sys.argv:
        assert catalog.get("imports") == index, "Refresh Grid imports with tools/grid_imports.py"
    else:
        catalog.pop("imports", None)
        base = json.dumps(catalog, ensure_ascii=False, indent=2).rstrip()[:-1].rstrip()
        lines = [json.dumps(k) + ": " + json.dumps(v, ensure_ascii=False, separators=(",", ":"))
                 for k, v in index.items()]
        grid.write_text(base + ',\n  "imports": {\n    ' + ',\n    '.join(lines) + '\n  }\n}\n',
                        encoding="utf8", newline="\n")
    print(sum(map(len, index.values())), "imported spells in", len(index), "groups")
