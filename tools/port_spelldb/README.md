# SpellDB port catalogs

From ArcaneConduit, build to a staging directory outside the game data tree.

    python tools/spell_db.py build --out ../Build/PortSource
    python tools/port_spelldb/export_db.py ../Build/PortSource/spells.acdb ../Build/PortCatalogs

The JSON fallback spells.db.json also works. Keep spell_parts.json and
components.json from the same build beside the input. The exporter checks
the parts digest and validates payload and pattern references. The donor
component file has no equivalent digest.

Include skyrimse/SpellCatalog.hpp in C++17 with UTF-8 enabled and call
ac_port::find_json("legacy/forms/0"). In Lua, load cyberpunk2077/SpellCatalog.lua
as a module and call the returned function with the same key. The result is
a JSON string containing id, table, data and (for forms) parts. Missing or
ambiguous keys return an empty string in C++ and nil in Lua. See report.json
for excluded aliases. Decode only the records in use.

Save the canonical id, including its namespace. Only migrate old numeric
slots once using legacy/<table>/<zero-based index> for forms, elements,
modifiers and triggers. Resolve parts.payload and parts.pattern against
SpellSupport.json under spellParts.payloads and spellParts.patterns.
Source editor IDs remain symbolic and require target-specific bindings.
These catalogs allocate no plugin records and do not implement casting.

To check both generated modules against the source, install lupa and run
in an x64 MSVC developer shell with the SpellDB build dependencies available.

    python tools/port_spelldb/verify.py ../Build/PortSource
