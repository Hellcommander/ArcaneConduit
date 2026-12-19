"""Focused Myconidra migration. Preserve the CK plugin, its IDs and impact links."""
from pathlib import Path
import struct

from sfform import PROD, PROD_MIN_CK_SIZE
from sfplugin import iter_records, validate_plugin

EDID = "Arc_Proj_MyconidraThorn"
MODEL = r"ArcaneConduit\proj_elin_druid_venomous_thorns.nif"
FLIGHT = dict(speed=36.0, range=60.0, collision_radius=0.08, lifetime=2.25)


def type_offset(data: bytes) -> int:
    # Starfield PROD stores Type after a variable-length muzzle name,
    # a float and a sound level. Its value is an enum, not a flags mask.
    if len(data) < PROD_MIN_CK_SIZE:
        raise ValueError("truncated PROD")
    n, = struct.unpack_from("<I", data, PROD.size)
    if n + PROD_MIN_CK_SIZE > len(data):
        raise ValueError("truncated muzzle trailer")
    return PROD.size + 4 + n + 8


def missile(data: bytes) -> bytes:
    offset = type_offset(data)
    if data[offset] not in (0, 2):
        raise ValueError("unexpected projectile type")
    result = bytearray(PROD.overlay(data, **FLIGHT))
    result[offset] = 0
    return bytes(result)


def migrate(source: bytes) -> bytes:
    from patch_record import rewrite, _subs, _sub
    found = []

    def edit(sig, fid, body):
        if sig != b"PROJ":
            return None
        fields = _subs(body)
        if not any(t == b"EDID" and body[s+6:e].rstrip(b"\0") == EDID.encode() for t,s,e in fields):
            return None
        found.append(fid)
        (start,end), = [(s,e) for t,s,e in fields if t == b"PROD"]
        body = body[:start+6] + missile(body[start+6:end]) + body[end:]
        if not any(t == b"MODL" for t,s,e in fields):
            # CK already wrote the model's FLLD before DATA.
            pos = next(e for t,s,e in fields if t == b"FULL")
            model = _sub(b"MODL", MODEL.encode()+b"\0")
            if body[pos:pos+4] != b"FLLD":
                model += _sub(b"FLLD", struct.pack("<I",1))
            body = body[:pos] + model + body[pos:]
        return body, ["missile flight and thorn model"]

    output, _ = rewrite(source, edit)
    if len(found) != 1:
        raise ValueError(f"expected one uncompressed thorn, got {len(found)}")
    return output


def check_patch(before: Path, after: Path) -> None:
    summary, *errors = validate_plugin(after)
    if errors:
        raise ValueError(errors)
    old, new = list(iter_records(before)), list(iter_records(after))
    for a,b in zip(old,new,strict=True):
        if (a.signature,a.form_id,a.flags,a.version)!=(b.signature,b.form_id,b.flags,b.version):
            raise ValueError("record header changed")
        if a.editor_id != EDID:
            if a.payload != b.payload:
                raise ValueError(f"unrelated change to {a.editor_id}")
            continue
        if b.sub(b"PROD") != missile(a.sub(b"PROD")) or not b.sub(b"MODL"):
            raise ValueError("incorrect flight or missing model")
        if [(x.tag,x.data) for x in a.subs if x.tag not in (b"MODL",b"PROD")] != [
            (x.tag,x.data) for x in b.subs if x.tag not in (b"MODL",b"PROD")]:
            raise ValueError("unrelated thorn fields changed")
    if migrate(after.read_bytes()) != after.read_bytes():
        raise ValueError("non-idempotent migration")
    print(summary, "verified", EDID, FLIGHT)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path, help="new file in a scratch directory")
    args = parser.parse_args()
    with args.output.open("xb") as output:
        output.write(migrate(args.source.read_bytes()))
    check_patch(args.source,args.output)
