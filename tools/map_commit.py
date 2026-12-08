"""Write edits made in the live game (ModBot map editor) into the owning plugin.

The editor journals what you did to placed references in game: moved,
rotated, scaled, hidden, or newly placed. This applies that journal to the
plugin that owns each reference and cell, and stages the result:

    Build/Data/<plugin>               the patched plugin
    Build/Data/<plugin>.mapedit.json  what was changed, and the SHA-256 of the
                                      Data copy it was patched from

tools/install_build.py installs a patched CK-maintained plugin only while that
Data copy is unchanged, so a Creation Kit save in between is never overwritten.
The plugin is patched in place with plugin_doc (never regenerated): untouched
records keep their exact bytes.

How a game object is found in a plugin: a runtime FormID keeps the plugin-local
object ID in its low bits (12 bits for a small master, 16 for medium, 24 for a
full plugin), and so does its cell's. A reference is matched by its object ID,
checked against its cell's object ID and its base form. Anything created at
run time (0xFF prefix: spawned objects, assembled ship interiors) or owned by a
plugin that is not ours cannot be matched and is reported, never guessed.

    python ArcaneConduit/tools/map_commit.py changes.json [--dry-run]
    python ArcaneConduit/tools/map_commit.py status
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import hashlib
import json
import math
import struct
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import (  # noqa: E402
    Group,
    PluginDocument,
    _cell_children_group,
    _ensure_child_group,
)
from sfplugin import (  # noqa: E402
    FLAG_DISABLED,
    GROUP_CELL_CHILDREN,
    GROUP_CELL_PERSISTENT,
    GROUP_CELL_TEMPORARY,
    Record,
    validate_ck_load_safety,
    validate_plugin,
)
import sfform  # noqa: E402

# Plugins whose cells the editor may patch in place. ArcaneConduit.esm is the
# Creation Kit-maintained plugin; builder-made plugins are not listed, because
# their next build would drop a direct patch (their edits go to layout files).
EDITABLE = ["ArcaneConduit.esm"]
MANIFEST_SUFFIX = ".mapedit.json"
PLACED = {b"REFR", b"ACHR", b"PHZD", b"PGRE", b"PMIS", b"PARW", b"PBEA", b"PFLA", b"PCON", b"PBAR"}
REFR_DATA = struct.Struct("<6f")

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")


class CommitError(Exception):
    pass


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


# --------------------------------------------------------------------------- #
# Runtime FormID -> plugin-local object ID
# --------------------------------------------------------------------------- #

def runtime_kind(form: str | int) -> tuple[str, int]:
    """('small'|'medium'|'full'|'created'|'none', object id)."""
    if isinstance(form, str):
        if not form:
            return "none", 0
        form = int(form, 16)
    prefix = (form >> 24) & 0xFF
    if prefix == 0xFF:
        return "created", form & 0xFFFFFF
    if prefix == 0xFE:
        return "small", form & 0xFFF
    if prefix == 0xFD:
        return "medium", form & 0xFFFF
    return "full", form & 0xFFFFFF


# --------------------------------------------------------------------------- #
# Plugin index
# --------------------------------------------------------------------------- #

@dataclass
class CellSlot:
    record: Record
    parent: Group
    index: int


@dataclass
class PluginIndex:
    name: str
    doc: PluginDocument
    kind: str  # small | medium | full
    cells: dict[int, CellSlot] = field(default_factory=dict)       # object id -> cell
    refs: dict[int, tuple[Record, int]] = field(default_factory=dict)  # object id -> (record, cell object id)
    by_edid: dict[str, Record] = field(default_factory=dict)

    prefixes: set[int] = field(default_factory=set)

    @property
    def mask(self) -> int:
        return {"small": 0xFFF, "medium": 0xFFFF}.get(self.kind, 0xFFFFFF)

    def local(self, form_id: int) -> bool:
        return (form_id >> 24) & 0xFF in self.prefixes

    def obj(self, form_id: int) -> int:
        return form_id & self.mask

    @classmethod
    def build(cls, name: str, doc: PluginDocument) -> "PluginIndex":
        t = doc.tes4
        idx = cls(name, doc, "small" if t.small else "medium" if t.medium else "full")
        # A plugin writes its own records with the master-count index, or with
        # the 0xFE / 0xFD light prefix (what CK writes for small masters).
        idx.prefixes = {len(t.masters), doc.local_prefix()} | ({0xFE} if t.small else {0xFD} if t.medium else set())

        def walk(node: Group, cell_obj: int | None) -> None:
            for i, child in enumerate(node.children):
                if isinstance(child, Group):
                    owner = cell_obj
                    if child.group_type == GROUP_CELL_CHILDREN:
                        owner = idx.obj(struct.unpack_from("<I", child.label, 0)[0])
                    walk(child, owner)
                    continue
                if child.signature == b"CELL" and idx.local(child.form_id):
                    idx.cells[idx.obj(child.form_id)] = CellSlot(child, node, i)
                elif child.signature in PLACED and idx.local(child.form_id) and cell_obj is not None:
                    idx.refs[idx.obj(child.form_id)] = (child, cell_obj)
                if child.editor_id:
                    idx.by_edid[child.editor_id] = child

        for top in doc.tops:
            walk(top, None)
        return idx


# --------------------------------------------------------------------------- #
# Applying changes
# --------------------------------------------------------------------------- #

def _rad(deg: list[float]) -> list[float]:
    return [math.radians(v) for v in deg]


def _set_transform(rec: Record, pos, angle_deg, scale) -> None:
    rec.set_sub(b"DATA", REFR_DATA.pack(*pos, *_rad(angle_deg)))
    if scale is None:
        return
    if abs(scale - 1.0) < 1e-4:
        if rec.sub(b"XSCL") is not None:
            rec._subs = [s for s in rec.subs if s.tag != b"XSCL"]
            rec.sync()
    else:
        rec.set_sub(b"XSCL", struct.pack("<f", scale))


def _base_in(idx: PluginIndex, change: dict) -> int:
    """File-relative FormID of the change's base form, or raise."""
    kind, obj = runtime_kind(change.get("base", ""))
    masters = [m.lower() for m in idx.doc.tes4.masters]
    if kind == "full" and int(change["base"], 16) >> 24 == 0:
        if not masters or masters[0] != "starfield.esm":
            raise CommitError(f"{idx.name}: Starfield.esm is not its first master")
        return obj
    if kind == idx.kind:
        edid = change.get("base_edid", "")
        rec = idx.by_edid.get(edid) if edid else None
        if rec is not None and idx.local(rec.form_id) and idx.obj(rec.form_id) == obj:
            return rec.form_id
    raise CommitError(
        f"base {change.get('base_edid') or change.get('base')} is not from Starfield.esm or {idx.name}; "
        "placing it would add a master")


def _match(indexes: list[PluginIndex], change: dict) -> tuple[PluginIndex, Record]:
    kind, obj = runtime_kind(change["form"])
    if kind in ("created", "none"):
        raise CommitError("created at run time (not a plugin record)")
    ckind, cobj = runtime_kind(change.get("cell_form", ""))
    hits = []
    for idx in indexes:
        if idx.kind != kind or obj not in idx.refs:
            continue
        rec, cell = idx.refs[obj]
        hits.append((idx, rec, ckind == kind and cell == cobj))
    if not hits:
        raise CommitError("not a reference in any editable plugin (vanilla or another mod's)")
    exact = [h for h in hits if h[2]]
    pick = exact if exact else hits
    if len(pick) > 1:
        raise CommitError(f"ambiguous: object {obj:#x} is in {', '.join(h[0].name for h in pick)}")
    idx, rec, _ = pick[0]
    # Base check: the plugin's NAME must agree with the game's base form.
    bkind, bobj = runtime_kind(change.get("base", ""))
    name = rec.sub(b"NAME")
    if name and bkind != "none":
        nid = struct.unpack_from("<I", name, 0)[0]
        if nid & (0xFFF if bkind == "small" else 0xFFFF if bkind == "medium" else 0xFFFFFF) != bobj:
            raise CommitError(f"base mismatch: plugin {rec.form_id:#010x} NAME {nid:#010x}, game base {change['base']}")
    return idx, rec


def apply_change(indexes: list[PluginIndex], change: dict) -> tuple[str, str]:
    """Apply one change. Returns (plugin name, summary)."""
    op = change["op"]
    if op in ("edit", "hide", "show"):
        idx, rec = _match(indexes, change)
        if op == "edit":
            _set_transform(rec, change["pos"], change["angle"], change.get("scale"))
            return idx.name, f"moved {rec.sig} {rec.form_id:#010x} {rec.editor_id}".rstrip()
        if op == "hide":
            rec.flags |= FLAG_DISABLED
            return idx.name, f"hid {rec.sig} {rec.form_id:#010x} (initially disabled)"
        rec.flags &= ~FLAG_DISABLED
        return idx.name, f"showed {rec.sig} {rec.form_id:#010x}"
    if op == "add":
        ckind, cobj = runtime_kind(change.get("cell_form", ""))
        target = [i for i in indexes if i.kind == ckind and cobj in i.cells]
        if not target:
            raise CommitError("its cell is not in an editable plugin")
        idx = target[0]
        edid = change.get("edid") or ""
        if edid and edid in idx.by_edid:
            # Already committed once (re-applied journal): update instead of duplicating.
            rec = idx.by_edid[edid]
            _set_transform(rec, change["pos"], change["angle"], change.get("scale"))
            return idx.name, f"moved {edid} (already placed)"
        slot = idx.cells[cobj]
        base = _base_in(idx, change)
        scale = change.get("scale")
        rec = sfform.refr(edid, idx.doc.alloc(), base=base, pos=tuple(change["pos"]),
                          rot=tuple(_rad(change["angle"])),
                          scale=None if scale is None or abs(scale - 1.0) < 1e-4 else scale,
                          persistent=bool(change.get("persistent")))
        # The cell may have moved in its parent list since indexing.
        parent = slot.parent
        i = next(k for k, c in enumerate(parent.children) if c is slot.record)
        kids = _cell_children_group(parent, i, slot.record.form_id)
        grp = _ensure_child_group(kids, slot.record.form_id, GROUP_CELL_PERSISTENT if change.get("persistent") else GROUP_CELL_TEMPORARY)
        grp.children.append(rec)
        if edid:
            idx.by_edid[edid] = rec
        return idx.name, f"placed {change.get('base_edid') or change['base']} as {rec.form_id:#010x} {edid}".rstrip()
    if op == "remove":
        # Take back an object an earlier commit placed (found by its EditorID).
        edid = change.get("edid", "")
        for idx in indexes:
            rec = idx.by_edid.get(edid)
            if rec is None:
                continue
            for top in idx.doc.tops:
                if _remove_record(top, rec):
                    del idx.by_edid[edid]
                    idx.refs.pop(idx.obj(rec.form_id), None)
                    return idx.name, f"removed {edid} {rec.form_id:#010x}"
        raise CommitError(f"{edid}: not in any editable plugin (never committed?)")
    raise CommitError(f"unknown op {op!r}")


def _remove_record(node: Group, rec: Record) -> bool:
    for i, child in enumerate(node.children):
        if child is rec:
            del node.children[i]
            return True
        if isinstance(child, Group) and _remove_record(child, rec):
            return True
    return False


# --------------------------------------------------------------------------- #
# Commit
# --------------------------------------------------------------------------- #

@dataclass
class Result:
    staged: dict[str, Path] = field(default_factory=dict)
    applied: list[tuple[str, str]] = field(default_factory=list)
    skipped: list[tuple[dict, str]] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)
    notes: list[str] = field(default_factory=list)


def _problems(path: Path) -> set[str]:
    """Validator findings, minus the "[walked N groups, ...]" summary line."""
    found = validate_plugin(path, max_errors=200) + validate_ck_load_safety(path, max_errors=200)
    return {p for p in found if not p.startswith("[walked")}


def _manifest(stage: Path, plugin: str) -> Path:
    return stage / f"{plugin}{MANIFEST_SUFFIX}"


def pending(stage: Path | None = None) -> dict[str, dict]:
    stage = stage or sfpaths.STAGE
    out = {}
    for p in EDITABLE:
        m = _manifest(stage, p)
        if m.is_file():
            out[p] = json.loads(m.read_text(encoding="utf-8"))
    return out


def commit(changes: list[dict], *, data: Path | None = None, stage: Path | None = None,
           dry_run: bool = False, source: str = "") -> Result:
    data = data or sfpaths.DATA
    stage = stage or sfpaths.STAGE
    res = Result()

    # Earlier commits that are staged but not installed are replayed on top of
    # the current Data copy, so Data stays the base even if CK saved since.
    docs: dict[str, PluginIndex] = {}
    prior: dict[str, list[dict]] = {}
    for name in EDITABLE:
        src = data / name
        if not src.is_file():
            continue
        docs[name] = PluginIndex.build(name, PluginDocument.load(src))
        m = _manifest(stage, name)
        if m.is_file():
            prior[name] = json.loads(m.read_text(encoding="utf-8")).get("changes", [])

    indexes = list(docs.values())
    for name, old in prior.items():
        for ch in old:
            try:
                apply_change([docs[name]], ch)
            except CommitError as e:
                res.errors.append(f"replaying an earlier staged change failed ({e}); it was dropped")
                ch["_dropped"] = True

    touched: dict[str, list[dict]] = {n: [c for c in prior.get(n, []) if not c.get("_dropped")] for n in docs}
    for ch in changes:
        try:
            name, summary = apply_change(indexes, ch)
        except CommitError as e:
            res.skipped.append((ch, str(e)))
            continue
        res.applied.append((name, summary))
        touched[name].append({k: v for k, v in ch.items() if not k.startswith("_")})

    for name, chs in touched.items():
        if not chs:
            continue
        before = _problems(data / name)
        out = stage / name
        if dry_run:
            res.staged[name] = out
            continue
        out.parent.mkdir(parents=True, exist_ok=True)
        tmp = out.with_suffix(out.suffix + ".tmp")
        docs[name].doc.sync_hedr()
        docs[name].doc.save(tmp)
        after = _problems(tmp)
        new = sorted(after - before)
        if new:
            tmp.unlink()
            res.errors.append(f"{name}: the patched plugin failed validation; nothing staged: " + "; ".join(new[:5]))
            continue
        if out.is_file() and not _manifest(stage, name).is_file():
            # Something else staged this plugin (build.py's factory remake).
            # Keep it instead of overwriting it silently.
            aside = out.with_name(f"{name}.factory-{time.strftime('%Y%m%d-%H%M%S')}")
            out.replace(aside)
            res.notes.append(f"{name}: a staged copy without a map-edit journal (factory build?) was moved to {aside.name}")
        tmp.replace(out)
        _manifest(stage, name).write_text(json.dumps({
            "plugin": name,
            "base_sha256": sha256(data / name),
            "staged_sha256": sha256(out),
            "updated": time.strftime("%Y-%m-%dT%H:%M:%S"),
            "source": source,
            "changes": chs,
        }, indent=2), encoding="utf-8")
        res.staged[name] = out
    return res


def report(res: Result) -> str:
    lines = []
    for name, summary in res.applied:
        lines.append(f"  {name}: {summary}")
    for ch, why in res.skipped:
        label = ch.get("id") or ch.get("form") or ch.get("base_edid")
        lines.append(f"  not saved: {ch['op']} {label}: {why}")
    for e in res.errors:
        lines.append(f"  ERROR {e}")
    for n in res.notes:
        lines.append(f"  note: {n}")
    for name, path in res.staged.items():
        lines.append(f"  staged {path}")
    return "\n".join(lines) or "  nothing to commit"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("changes", help="JSON list of changes, or 'status'")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    if args.changes == "status":
        for name, m in pending().items():
            print(f"{name}: {len(m.get('changes', []))} staged change(s), updated {m.get('updated')}")
        return 0
    changes = json.loads(Path(args.changes).read_text(encoding="utf-8"))
    res = commit(changes, dry_run=args.dry_run, source=args.changes)
    print(report(res))
    return 1 if res.errors else 0


if __name__ == "__main__":
    sys.exit(main())
