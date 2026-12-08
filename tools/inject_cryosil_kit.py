"""Inject Cryosil biosphere + off-world kit into the live CK plugin.

Does not --rebuild. New EditorIDs only; existing planet/landing records stay.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from cryosil import emit, landing_achrs  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records, resolve_plugin  # noqa: E402
from sfform import KYWD_NONE, kywd  # noqa: E402


def main() -> int:
    path = resolve_plugin()
    print(f"loading {path}", flush=True)
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    print(f"EDIDs {len(live)} next_obj {doc.next_object_id():#x}", flush=True)

    if "KW_ChaosAnchorage" not in live or "Arc_Lctn_Pyrezero" not in live:
        print("missing KW_ChaosAnchorage or Arc_Lctn_Pyrezero", flush=True)
        return 1

    n = [0x01002000]
    recs: list = []

    def next_id() -> int:
        n[0] += 1
        return n[0]

    def add(r):
        recs.append(r)
        return r

    kw_crust = add(
        kywd(
            "KW_XenocrustReserve",
            next_id(),
            type=KYWD_NONE,
            full="Xenocrust Reserve",
            notes="Cold Chaos Anchorage crusts. Silicon biochemistry is Pyrezero.",
            color=(180, 220, 255, 0),
        )
    )
    kw_silicon = add(
        kywd(
            "KW_Chemosilicon",
            next_id(),
            type=KYWD_NONE,
            full="Chemosilicon Biosphere",
            notes="Cryogenic silicon life. Reducing methane air, methane-ethane solvent.",
            color=(48, 86, 120, 0),
        )
    )
    emit(
        add,
        next_id,
        kw_system=live["KW_ChaosAnchorage"].form_id,
        kw_crust=kw_crust.form_id,
        kw_silicon=kw_silicon.form_id,
    )
    by_edid = {r.editor_id: r for r in recs}
    achrs = landing_achrs(next_id, by_edid, location=live["Arc_Lctn_Pyrezero"].form_id)
    all_recs = recs + achrs
    missing = [r.editor_id for r in all_recs if r.editor_id and r.editor_id not in live]
    print(f"missing {len(missing)}", flush=True)
    for edid in missing:
        print(f" + {edid}", flush=True)

    print("injecting", flush=True)
    added, refs = inject_factory_records(
        doc,
        all_recs,
        cell_refs=[("ArcCELLPyrezeroLandingPersist", achrs, [])],
    )
    print(f"inject returned added={added} refs={refs}", flush=True)
    dest = doc.save()
    print(f"injected {added} records + {refs} cell refs -> {dest}", flush=True)
    print(f"next_object {doc.next_object_id():#x}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
