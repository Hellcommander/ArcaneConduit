"""Spell designer for Arcane Conduit.

The catalog at spells/catalog.json is the source of truth. This tool compiles
it into every asset a spell needs:

  * Arc_MGEF_* records  (our effects; vanilla templates are only binary DNA)
  * Arc_Spell_* records (complete base runes, tagged Arc_Rune + behaviors)
  * Arc_Behavior_* keywords
  * the [Spells] block in ArcaneConduit.ini

    python tools/spell_design.py list
    python tools/spell_design.py show Anchorchain
    python tools/spell_design.py validate
    python tools/spell_design.py add --id Foo --name Foo --school Voltaics --archetype arc --cost 12 --desc "..."
    python tools/spell_design.py compile          # catalog -> ESM + INI
    python tools/spell_design.py compile --dry-run

Adding a spell is: write one catalog entry (or `add`), then `compile`.
The plugin reads Editor IDs, so a new hostile bolt needs no C++ unless it
introduces a new *behavior* (like chain). School is the same: an open string
tag on the SPEL (11 domains at first, 15 now). A new physics family is
`--school NewName`; it is not a plugin enum.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = sfpaths.GAME_ROOT
CATALOG = ROOT / "ArcaneConduit" / "spells" / "catalog.json"
INI = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "ArcaneConduit.ini"
DEPLOY_INI = ROOT / "Data" / "SFSE" / "Plugins" / "ArcaneConduit.ini"

BEGIN = "; --- BEGIN CATALOG SPELLS ---"
END = "; --- END CATALOG SPELLS ---"

# Body / projectile lifetime (seconds) when a catalog entry omits "life".
# Distinct from MGEF "duration" (effect linger). Every spell must have a
# life clock so over-life scaling (Swelling Charge, etc.) works.
ARCH_LIFE = {
    "contact": 3.5,
    "arc": 2.8,
    "decay": 8.0,
    "slow": 6.0,
    "dazzle": 4.0,
    "boost": 8.0,
    "mend": 8.0,
    "fortify": 8.0,
    "phase": 5.0,
    "float": 8.0,
    "em": 3.0,
    "wielder": 10.0,
    "rad": 8.0,
    "resetflora": 6.0,
    "dropresources": 6.0,
}
DEFAULT_LIFE = 4.0


def default_life_for(spec: dict) -> float:
    arch = str(spec.get("archetype") or "")
    base = float(ARCH_LIFE.get(arch, DEFAULT_LIFE))
    # Lingering effects keep at least their MGEF duration as the body clock.
    try:
        duration = float(spec.get("duration") or 0)
    except (TypeError, ValueError):
        duration = 0.0
    return max(base, duration, 0.25)


def ensure_life(cat: dict) -> int:
    """Fill missing/invalid life on every spell. Returns how many were written."""
    wrote = 0
    for s in cat.get("spells") or []:
        try:
            life = float(s.get("life")) if s.get("life") is not None else 0.0
        except (TypeError, ValueError):
            life = 0.0
        if life < 0.25:
            s["life"] = round(default_life_for(s), 2)
            wrote += 1
    return wrote

# Behavior keywords the DLL actually handles, read from the C++ rather than
# duplicated here.
#
# A behavior is a promise that the plugin does something special for spells
# carrying its keyword. Listing one in the catalog that no handler recognises
# authors a keyword nobody reads, and the spell quietly behaves like a plain
# bolt -- so the two lists are worth tying together rather than maintaining
# side by side.
TARGETING_H = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src" / "Targeting.h"


def implemented_behaviors() -> set[str] | None:
    """Arc_Behavior_* keywords named in Targeting.h.

    None if the header cannot be read, in which case the check is skipped: the
    catalog should still compile from a checkout without the plugin sources.
    """
    try:
        src = TARGETING_H.read_text(encoding="utf-8")
    except OSError:
        return None
    return set(re.findall(r'k\w*Keyword\s*=\s*"(Arc_Behavior_\w+)"', src))


def load_catalog(path: Path = CATALOG) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def save_catalog(cat: dict, path: Path = CATALOG) -> None:
    path.write_text(json.dumps(cat, indent=2) + "\n", encoding="utf-8")


def validate(cat: dict) -> list[str]:
    """Structural checks. A catalog that fails these must not be compiled."""
    problems: list[str] = []
    archetypes = cat.get("archetypes") or {}
    behaviors = cat.get("behaviors") or {}
    spells = cat.get("spells") or []
    implemented = implemented_behaviors()

    if not archetypes:
        problems.append("no archetypes defined")
    if not spells:
        problems.append("no spells defined")

    seen: set[str] = set()
    for i, s in enumerate(spells):
        sid = s.get("id") or ""
        where = f"spells[{i}] ({sid or '?'})"
        if not sid:
            problems.append(f"{where}: missing id")
            continue
        if not sid.isidentifier():
            problems.append(f"{where}: id must be a Python identifier (used in EditorIDs)")
        if sid in seen:
            problems.append(f"{where}: duplicate id")
        seen.add(sid)

        if not (s.get("name") or "").strip():
            problems.append(f"{where}: missing name")
        if not (s.get("school") or "").strip():
            problems.append(f"{where}: missing school")
        # School is an open tag. Do not whitelist names: the roster started at
        # 11 and grew to 15, and more domains are allowed.
        if not (s.get("desc") or "").strip():
            problems.append(f"{where}: missing desc")

        arch = s.get("archetype")
        if arch not in archetypes:
            problems.append(f"{where}: unknown archetype {arch!r}")

        for b in s.get("behaviors") or []:
            if b not in behaviors:
                problems.append(f"{where}: unknown behavior {b!r}")
            elif implemented is not None:
                kw = behaviors[b].get("keyword", "")
                if kw not in implemented:
                    problems.append(
                        f"{where}: behavior {b!r} declares {kw!r}, which no "
                        f"handler in Targeting.h recognises"
                    )

        ship = s.get("ship")
        if ship is not None:
            if ship not in ("ok", "forbid", "scale-interior"):
                problems.append(
                    f"{where}: ship must be 'ok', 'forbid', or 'scale-interior' "
                    f"(got {ship!r})"
                )
            elif ship == "ok":
                for b in s.get("behaviors") or []:
                    bspec = behaviors.get(b) or {}
                    if bspec.get("ship") == "forbid":
                        problems.append(
                            f"{where}: ship 'ok' conflicts with behavior {b!r} "
                            f"(default ship forbid)"
                        )

        for field in ("magnitude", "area", "duration", "cost"):
            try:
                v = float(s[field])
            except (KeyError, TypeError, ValueError):
                problems.append(f"{where}: {field} must be a number")
                continue
            if v < 0:
                problems.append(f"{where}: {field} must be >= 0")

        try:
            life = float(s["life"]) if s.get("life") is not None else 0.0
        except (TypeError, ValueError):
            problems.append(f"{where}: life must be a number")
            life = 0.0
        if life < 0.25:
            problems.append(f"{where}: life must be >= 0.25 (body lifetime seconds)")

        name = s.get("name") or ""
        if name.encode("utf-8") != name.encode("ascii", "replace"):
            # Inline FULL is UTF-8; this is a warning-level note, not a blocker.
            pass

    for key, spec in archetypes.items():
        if not spec.get("edid", "").startswith("Arc_MGEF_"):
            problems.append(f"archetype {key}: edid must start with Arc_MGEF_")
        if not spec.get("template"):
            problems.append(f"archetype {key}: missing vanilla template EditorID")

    for key, spec in behaviors.items():
        ship = spec.get("ship")
        if ship is not None and ship not in ("ok", "forbid", "scale-interior"):
            problems.append(
                f"behavior {key}: ship must be 'ok', 'forbid', or 'scale-interior' "
                f"(got {ship!r})"
            )

    return problems


def spell_edid(spec: dict) -> str:
    return f"Arc_Spell_{spec['id']}"


def catalog_templates(cat: dict) -> list[str]:
    """Vanilla EditorIDs the builder must load as binary templates."""
    return sorted({spec["template"] for spec in cat["archetypes"].values()})


def emit_ini_block(cat: dict) -> str:
    """The [Spells] body, grouped by school, that patch_ini splices in."""
    # A form rune's index is its row number in [Spells], and saved grids store
    # that index. Spells marked "rune_tail" (added after saves exist) go after
    # every school group, in catalog order, so they never shift older runes.
    by_school: dict[str, list[dict]] = defaultdict(list)
    tail: list[dict] = []
    for s in cat["spells"]:
        (tail if s.get("rune_tail") else by_school[s["school"]]).append(s)

    lines = [BEGIN]
    groups = [(school, by_school[school]) for school in sorted(by_school)]
    if tail:
        groups.append(("appended later (keeps older rune indices)", tail))
    for school, rows in groups:
        lines.append(f"; {school}")
        for s in rows:
            cost = float(s["cost"])
            # Third field is the zone visual, and only field/flail spells have
            # one. Emitted blank rather than omitted so the column stays in the
            # same place for every row, which keeps the block diffable.
            #
            # Fourth field is the GPU-liquid MaterialID. School defaults live
            # in catalog.json meta.material_defaults; a per-spell "material"
            # key overrides. Empty at runtime falls back to gel.
            #
            # Fifth field is the physics school tag. The plugin uses it for
            # the liquid split overlay (Pyrolysis burn, Cryonics shards, …)
            # and Suggestions prefers it over schools.json.
            #
            # Sixth field is body lifetime in seconds (required). Over-life
            # scaling reads this clock; MGEF duration is a separate column.
            hazard = s.get("hazard", "")
            material = s.get("material") or cat.get("meta", {}).get("material_defaults", {}).get(s.get("school", ""), "gel")
            tag = s.get("school", "")
            life = float(s.get("life") or default_life_for(s))
            lines.append(
                f"{s['name']}={spell_edid(s)}|{cost:.1f}|{hazard}|{material}|{tag}|{life:.2f}"
            )
    lines.append(END)
    return "\n".join(lines) + "\n"


def _write_ini(text: str, ini_path: Path) -> None:
    # Writes exactly one file. The source and Data copies are patched separately
    # (tools/install_build.py), so neither ever overwrites the other's own edits.
    if not text.endswith("\n"):
        text += "\n"
    ini_path.write_text(text, encoding="utf-8")


def splice_ini_block(text: str, block: str) -> str:
    """Return `text` with the catalog-owned slice replaced by `block` (pure).

    Everything outside the BEGIN/END markers is left alone -- discovery,
    triggers, essence -- so compiling spells cannot clobber hand-tuned config.
    With no markers yet, the whole [Spells] body is replaced.
    """
    if BEGIN in text and END in text:
        start = text.index(BEGIN)
        stop = text.index(END) + len(END)
        return text[:start] + block.rstrip("\n") + text[stop:]
    section = re.search(r"(?ms)^(\[Spells\][^\n]*\n)(.*?)(?=^\[|\Z)", text)
    if section:
        return text[: section.start(2)] + block + text[section.end(2) :]
    return text.rstrip() + "\n\n[Spells]\n" + block


SPELLS_FRAGMENT = Path("SFSE") / "Plugins" / "ArcaneConduit.spells.ini"


def stage_ini_block(cat: dict, out_dir: Path) -> Path:
    """Write the [Spells] catalog block as a staged fragment; install_build.py splices it."""
    path = out_dir / SPELLS_FRAGMENT
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(emit_ini_block(cat), encoding="utf-8")
    return path


def patch_ini(cat: dict, ini_path: Path = INI) -> None:
    """Splice the catalog block into one ini file (explicit edit; build.py never calls this)."""
    text = ini_path.read_text(encoding="utf-8") if ini_path.is_file() else ""
    _write_ini(splice_ini_block(text, emit_ini_block(cat)), ini_path)


def emit_records(
    cat: dict,
    *,
    make_mgef,
    add,
    next_id,
    tpl: dict,
) -> dict:
    """Author MGEF + SPEL + behavior keywords into the live plugin.

    Vanilla templates are only binary DNA. Every effect and spell the player
    sees is an Arc_* record tagged so the DLL and discovery can find it.
    Keywords and spells are written from named fields (sfform), not cloned.
    """
    from sfform import kywd, spel  # noqa: PLC0415

    kw_rune = add(kywd("Arc_Rune", next_id()))
    kw_element = add(kywd("Arc_Element", next_id()))
    kw_modifier = add(kywd("Arc_Modifier", next_id()))

    behavior_kw = {}
    for key, spec in cat["behaviors"].items():
        behavior_kw[key] = add(kywd(spec["keyword"], next_id()))

    mgefs = {}
    for key, spec in cat["archetypes"].items():
        mgefs[key] = add(
            make_mgef(
                tpl[spec["template"]],
                edid=spec["edid"],
                form_id=next_id(),
                name=spec["name"],
                desc=spec.get("desc") or "",
                data_fields=spec.get("data") or {},
            )
        )

    for s in cat["spells"]:
        kws = [kw_rune.form_id]
        for b in s.get("behaviors") or []:
            kws.append(behavior_kw[b].form_id)
        add(
            spel(
                spell_edid(s),
                next_id(),
                full=s["name"],
                desc=s["desc"],
                effect=mgefs[s["archetype"]].form_id,
                magnitude=float(s["magnitude"]),
                area=float(s["area"]),
                duration=int(s["duration"]),
                keywords=kws,
            )
        )

    n_spells = len(cat["spells"])
    n_schools = len({s["school"] for s in cat["spells"]})
    print(f"  catalog: {n_spells} spells, {n_schools} schools, "
          f"{len(mgefs)} MGEFs, {len(behavior_kw)} behaviors")
    return {
        "kw_rune": kw_rune,
        "kw_element": kw_element,
        "kw_modifier": kw_modifier,
        "behavior_kw": behavior_kw,
        "mgefs": mgefs,
    }


def cmd_list(cat: dict) -> int:
    by_school: dict[str, list[dict]] = defaultdict(list)
    for s in cat["spells"]:
        by_school[s["school"]].append(s)
    total = len(cat["spells"])
    print(f"{total} spells across {len(by_school)} schools\n")
    for school in sorted(by_school):
        print(f"  {school}  ({len(by_school[school])})")
        for s in by_school[school]:
            flags = ",".join(s.get("behaviors") or []) or "-"
            print(
                f"    {s['id']:<16} {s['name']:<18} "
                f"arch={s['archetype']:<8} cost={s['cost']:<5} {flags}"
            )
    return 0


def cmd_show(cat: dict, sid: str) -> int:
    for s in cat["spells"]:
        if s["id"].lower() == sid.lower() or s["name"].lower() == sid.lower():
            print(json.dumps(s, indent=2))
            print(f"\nEditorID: {spell_edid(s)}")
            print(f"MGEF:     {cat['archetypes'][s['archetype']]['edid']}")
            return 0
    print(f"no spell named {sid!r}")
    return 1


def cmd_validate(cat: dict) -> int:
    problems = validate(cat)
    if problems:
        print(f"{len(problems)} problem(s):")
        for p in problems:
            print(f"  - {p}")
        return 1
    n = len(cat["spells"])
    schools = {s["school"] for s in cat["spells"]}
    print(f"catalog OK  {n} spells, {len(schools)} schools, "
          f"{len(cat['archetypes'])} archetypes")
    return 0


def cmd_add(cat: dict, args: argparse.Namespace) -> int:
    spec = {
        "id": args.id,
        "name": args.name or args.id,
        "school": args.school,
        "inspired_by": args.inspired or "",
        "archetype": args.archetype,
        "magnitude": args.mag,
        "area": args.area,
        "duration": args.duration,
        "cost": args.cost,
        "life": args.life if args.life is not None else default_life_for({
            "archetype": args.archetype,
            "duration": args.duration,
        }),
        "behaviors": args.behavior or [],
        "desc": args.desc,
    }
    cat["spells"].append(spec)
    problems = validate(cat)
    if problems:
        print("refusing to save a broken catalog:")
        for p in problems:
            print(f"  - {p}")
        return 1
    save_catalog(cat)
    print(f"added {spec['id']} -> {spell_edid(spec)}")
    print("run: python tools/spell_design.py compile")
    return 0


def cmd_compile(cat: dict, dry_run: bool) -> int:
    # Defaults are applied in memory only; compiling never rewrites catalog.json.
    filled = ensure_life(cat)
    if filled:
        print(f"{filled} spell(s) have no life set; compiled with the archetype default")

    problems = validate(cat)
    if problems:
        for p in problems:
            print(f"  - {p}")
        return 1

    # Import here so `list`/`show` stay fast and do not need Starfield.esm.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import build  # noqa: WPS433

    # build.py consumes the catalog and stages the ESM + [Spells] block; install_build.py installs.
    return build.build(dry_run=dry_run)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)

    sub.add_parser("list", help="print the roster by school")
    p_show = sub.add_parser("show", help="dump one spell as JSON")
    p_show.add_argument("id")
    sub.add_parser("validate", help="check the catalog without compiling")

    p_add = sub.add_parser("add", help="append a spell to the catalog")
    p_add.add_argument("--id", required=True, help="EditorID suffix, e.g. Anchorchain")
    p_add.add_argument("--name", default="", help="display name (defaults to id)")
    p_add.add_argument("--school", required=True)
    p_add.add_argument("--archetype", required=True, help="key in catalog.archetypes")
    p_add.add_argument("--desc", required=True)
    p_add.add_argument("--inspired", default="")
    p_add.add_argument("--mag", type=float, default=30.0)
    p_add.add_argument("--area", type=int, default=0)
    p_add.add_argument("--duration", type=int, default=0)
    p_add.add_argument("--life", type=float, default=None,
                       help="body lifetime seconds (default by archetype)")
    p_add.add_argument("--cost", type=float, default=12.0)
    p_add.add_argument("--behavior", action="append", default=[],
                       help="repeatable: chain, self")

    p_comp = sub.add_parser("compile", help="catalog -> ESM + INI")
    p_comp.add_argument("--dry-run", action="store_true")

    args = ap.parse_args()
    if not CATALOG.is_file():
        print(f"!! catalog missing: {CATALOG}")
        return 1
    cat = load_catalog()

    if args.cmd == "list":
        return cmd_list(cat)
    if args.cmd == "show":
        return cmd_show(cat, args.id)
    if args.cmd == "validate":
        return cmd_validate(cat)
    if args.cmd == "add":
        return cmd_add(cat, args)
    if args.cmd == "compile":
        return cmd_compile(cat, args.dry_run)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
