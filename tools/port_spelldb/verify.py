"""Integration test. Run in an MSVC developer shell with lupa installed."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from lupa.luajit21 import LuaRuntime
from export_db import catalog, export, read

source = Path(sys.argv[1])
db = read(source / "spells.acdb")
assert db == read(source / "spells.db.json")
records, lookup, blocked = catalog(db)
parts = read(source / "spell_parts.json")
for ident, preset in parts["presets"].items():
    records[ident]["parts"] = preset
queries = list(lookup) + blocked + ["legacy/forms/-1", "missing:id", ""]
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    export(db, root, source)
    lua = LuaRuntime().execute(
        (root / "cyberpunk2077/SpellCatalog.lua").read_text(encoding="utf8"))
    (root / "check.cpp").write_text(r"""
#include "skyrimse/SpellCatalog.hpp"
#include <iostream>
#include <string>
int main() {
    std::string key;
    while (std::getline(std::cin, key))
        std::cout << ac_port::find_json(key) << '\n';
}
""")
    subprocess.run(["cl", "/nologo", "/utf-8", "/std:c++17", "/EHsc", "/bigobj",
                    "check.cpp"], cwd=root, check=True)
    result = subprocess.run([str(root / "check.exe")], check=True,
                            input="".join(k+"\n" for k in queries),
                            encoding="utf8", capture_output=True)
    for key, actual in zip(queries, result.stdout.split("\n")[:-1], strict=True):
        actual = actual.removesuffix("\r")
        assert actual == (lua(key) or ""), key
        if key in lookup:
            assert json.loads(actual) == records[lookup[key]], key
        else:
            assert not actual, key
    for target in ("skyrimse", "cyberpunk2077"):
        support = json.loads((root / target / "SpellSupport.json").read_bytes())
        assert support["archetypes"] == db["archetypes"]
        assert support["behaviors"] == db["behaviors"]
        assert support["components"] == read(source / "components.json")
        for field in ("payloads", "patterns"):
            assert support["spellParts"][field] == parts[field]
print(f"Passed {len(queries)} lookups per target")
