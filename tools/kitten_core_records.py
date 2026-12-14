"""Add the Robo-Kitten core records to a kitten set's plugin (Claude, 2026-12-12).

User (2026-12-12): "when the robo kitten dies it should drop its module that is used to rebuild it with its saved
data / bonds etc intact". Choices the user made: the powered-down wreck stays, and the core can be salvaged out of
it ("wreck plus core inside"); a core is rebuilt at any Kitten Dock for parts. Logic: arc_robokitten.psc
(WreckMenu / SalvageCore / RebuildFromCore), arc_kittendock.psc (Assemble uses a carried core), RoboKitten.cpp
(using a downed kitten opens the wreck menu).

    1 MISC  Arc_Misc_KittenCore      the kitten's core module: carries its marks, growth, bond, journal, tail
    1 MESG  Arc_MESG_KittenWreck     wreck menu: Repair here / Salvage core / Leave

Additive and idempotent like kitten_gear_records.py: records are added by EditorID, an existing EditorID is left
as it is, nothing else in the plugin changes.

    python ArcaneConduit/tools/kitten_core_records.py --root Build/RoboKitten-<set>       # <root>/Mod/<plugin>
    python ArcaneConduit/tools/kitten_core_records.py --plugin <path to the esm>          # in place
    add --check to list what would be added and change nothing.
The first change keeps the untouched file beside it as <plugin>.before_core. Refuses Data/ and Build/Data/.
"""
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parents[1]))

import sfpaths  # noqa: E402
import sfplugin  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfform import Form, misc  # noqa: E402

PLUGIN = "ArcaneConduit_RoboKitten.esm"
CORE_EDID = "Arc_Misc_KittenCore"
WRECK_MENU_EDID = "Arc_MESG_KittenWreck"
WRECK_BUTTONS = ("Repair here", "Salvage the core", "Leave")   # arc_robokitten.WreckMenu reads these by index
WRECK_DESC = ("Your Robo-Kitten is powered down. Repair it here with Titanium, or salvage its core: the core keeps "
              "its parts, level, bond and memories, and any Kitten Dock rebuilds the kitten from it.")


def build() -> list:
    fid = iter(range(0x00F00600, 0x00F00700))     # factory ids; the injector gives each new record a free id
    core = misc(CORE_EDID, next(fid), full="Robo-Kitten Core", value=500, weight=1.0)
    menu = Form("MESG", next(fid), edid=WRECK_MENU_EDID)
    menu.string("DESC", WRECK_DESC)
    menu.string("FULL", "Powered-down Robo-Kitten")
    menu.u32("INAM", 0)
    menu.u32("DNAM", 1)            # message box
    menu.u32("BNAM", 0xFFFFFFFF)   # as 1148 of 1149 vanilla MESG (and the kitten's other menus)
    for label in WRECK_BUTTONS:
        menu.string("ITXT", label)
    return [core, menu.build()]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    where = ap.add_mutually_exclusive_group(required=True)
    where.add_argument("--root", type=Path, help="a kitten set: the folder that holds Mod/")
    where.add_argument("--plugin", type=Path, help="the plugin file itself")
    ap.add_argument("--check", action="store_true", help="list what would be added; change nothing")
    args = ap.parse_args(argv)
    if args.root:
        mod = args.root.resolve() / "Mod"
        path = next((p for p in mod.iterdir() if p.name.lower() == PLUGIN.lower()), None) if mod.is_dir() else None
    else:
        path = args.plugin.resolve()
    if path is None or not path.is_file():
        print(f"no {PLUGIN} there", file=sys.stderr)
        return 1
    data, stage = sfpaths.DATA.resolve(), sfpaths.STAGE.resolve()
    if path.parent in (data, stage):
        print(f"refusing to edit {path}: add the records to a kitten set and install the set", file=sys.stderr)
        return 1
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    recs = build()
    new = [r.editor_id for r in recs if r.editor_id not in live]
    print(f"plugin       {path}")
    print(f"records      {len(recs)} in the core set, {len(new)} not in the plugin yet")
    if args.check or not new:
        for edid in new:
            print("  +", edid)
        return 0
    keep = path.with_name(path.name + ".before_core")
    if not keep.exists():
        shutil.copyfile(path, keep)
    added, _ = inject_factory_records(doc, [r for r in recs if r.editor_id in new])
    try:
        doc.save(path)
    except Exception as exc:          # the PluginForge gate (pforge.gate.GateError) refuses the whole plugin
        shutil.move(path, path.with_name(path.name + ".gate_failed"))
        shutil.copyfile(keep, path)
        print(f"PluginForge refused the result; it is kept as {path.name}.gate_failed and {path.name} is back to "
              f"the untouched copy.\n{exc}", file=sys.stderr)
        return 3
    live = PluginDocument.load(path).by_edid()
    notes = sfplugin.validate_plugin(path)
    ok = all(s.startswith("[walked") for s in notes)
    print(f"added        {added} record(s); validate: {'ok' if ok else notes}")
    for r in recs:
        print(f"  {live[r.editor_id].form_id:08X} {r.signature.decode()} {r.editor_id}")
    return 0 if ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
