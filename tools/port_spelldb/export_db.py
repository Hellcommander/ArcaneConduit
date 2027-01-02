"""Build lazy Skyrim C++ and Cyberpunk Lua spell catalogs from SpellDB v1."""
import argparse
import json
from pathlib import Path
import sys

TABLES = ("forms", "elements", "modifiers", "triggers")


def read(path):
    if path.suffix.lower() == ".acdb":
        sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
        try:
            import spell_db
            return spell_db.read_pack(path)[0]
        finally:
            sys.path.pop(0)
    return json.loads(path.read_text(encoding="utf-8-sig"))


def catalog(db):
    if db["schema"] != "arcane-conduit-spelldb" or db["version"] != 1:
        raise ValueError("Unsupported SpellDB")
    records, lookup, blocked = {}, {}, []

    def bind(key, ident):
        if not key or lookup.setdefault(key, ident) != ident:
            raise ValueError(f"Conflicting key {key!r}")

    def add(ident, table, data):
        if not isinstance(ident, str) or not ident or ident in records:
            raise ValueError(f"Invalid or duplicate id {ident!r}")
        bind(ident, ident)
        records[ident] = dict(id=ident, table=table, data=data)

    for table in TABLES:
        for row in db[table]:
            ident = row["rune"]
            add(ident, table, row)
            slot = row.get("legacyIndex")
            if slot is None or slot == -1:
                continue
            if type(slot) is not int or slot < 0:
                raise ValueError(f"Invalid legacy index for {ident}")
            bind(f"legacy/{table}/{slot}", ident)
    for slot, ident in enumerate(db["legacyForms"]):
        if lookup.get(f"legacy/forms/{slot}", "") != ident:
            raise ValueError(f"Legacy form mismatch at {slot}")
    for ident, data in db["dynamicPresets"].items():
        add(ident, "dynamicPresets", data)
    for key, ident in db["index"].items():
        if ident == "" and key not in lookup:
            blocked.append(key)
        elif ident not in records:
            raise ValueError(f"Unknown target for {key}")
        else:
            bind(key, ident)
    return records, lookup, sorted(blocked)


def encode(value):
    return json.dumps(value, sort_keys=True, ensure_ascii=False,
                      separators=(",", ":"), allow_nan=False)


def literal(value):
    if any(ord(c) < 32 or c == chr(127) for c in value):
        raise ValueError("Control character in lookup key")
    return encode(value)


def export(db, out, source):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    try:
        from spell_db import canonical_hash
    finally:
        sys.path.pop(0)
    parts = read(source / "spell_parts.json")
    components = read(source / "components.json")
    if parts["pack"] != canonical_hash(db).hex():
        raise ValueError("spell_parts.json belongs to a different SpellDB build")
    if set(parts["presets"]) != {row["rune"] for row in db["forms"]}:
        raise ValueError("Preset and form IDs disagree")
    records, lookup, blocked = catalog(db)
    for key, preset in parts["presets"].items():
        for field in ("payload", "pattern"):
            if preset[field] not in parts[field + "s"]:
                raise ValueError(f"Missing {field} for {key}")
        records[key]["parts"] = preset
    support = {k: v for k, v in db.items()
               if k not in (*TABLES, "index", "legacyForms", "dynamicPresets")}
    support["spellParts"] = {k: v for k, v in parts.items() if k != "presets"}
    support["components"] = components
    payloads = {k: encode(v) for k, v in sorted(records.items())}
    slots = {k: i for i, k in enumerate(payloads)}
    entries = [(literal(k), slots[v]) for k, v in sorted(lookup.items())]
    cpp = ['#pragma once', '#include <algorithm>', '#include <string_view>',
           'namespace ac_port {', 'using std::string_view;',
           'inline constexpr string_view rows[] = {']
    lua = ['local rows = {']
    for value in payloads.values():
        line = literal(value) + ','
        cpp.append(line)
        lua.append(line)
    cpp += ['};', 'struct Entry { string_view key; unsigned slot; };',
            'inline constexpr Entry keys[] = {']
    lua += ['}', 'local keys = {']
    for key, i in entries:
        cpp.append(f'{{{key},{i}}},')
        lua.append(f'[{key}]={i+1},')
    cpp += ['};', """
inline string_view find_json(string_view key) {
    auto end = keys + sizeof(keys)/sizeof(Entry);
    auto p = std::lower_bound(keys, end, key,
        [](const Entry& e, string_view k){ return e.key < k; });
    return p != end && p->key == key ? rows[p->slot] : string_view{};
}
} // namespace ac_port
"""]
    lua += ['}', 'return function(key) return rows[keys[key]] end']
    for name, filename, lines in [('skyrimse', 'SpellCatalog.hpp', cpp),
                                  ('cyberpunk2077', 'SpellCatalog.lua', lua)]:
        folder = out / name
        folder.mkdir(parents=True, exist_ok=True)
        (folder / filename).write_bytes(chr(10).join(lines).encode())
        (folder / 'SpellSupport.json').write_bytes(encode(support).encode())
    report = dict(records=len(records), keys=len(lookup), unresolved=blocked,
                  dynamicPresets=len(db["dynamicPresets"]))
    (out / "report.json").write_bytes(encode(report).encode())
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    print(export(read(args.source), args.out, args.source.parent))
