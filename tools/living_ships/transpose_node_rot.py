"""Diagnostic for living ships Step 0: transpose the 3x3 rotation of every NiNode except the root.

If a skinned static renders exploded with the bridge's node matrices but correctly with this variant, the
engine reads node rotations transposed relative to the BSSkin::BoneData bind matrices.
    python -I transpose_node_rot.py <in.nif> <out.nif>
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from patch_skin_refs import parse  # noqa: E402

src, dst = Path(sys.argv[1]), Path(sys.argv[2])
b = bytearray(src.read_bytes())
kinds, _sizes, offs, strs = parse(bytes(b))
first = True
n = 0
for t, o in zip(kinds, offs):
	if t != "NiNode":
		continue
	if first:  # block 0 = root, keep
		first = False
		continue
	_si, ne = struct.unpack_from("<iI", b, o)
	p = o + 8 + 4 * ne + 4 + 4 + 12  # name, extras, controller, flags, translation
	r = struct.unpack_from("<9f", b, p)
	t9 = (r[0], r[3], r[6], r[1], r[4], r[7], r[2], r[5], r[8])
	struct.pack_into("<9f", b, p, *t9)
	n += 1
dst.parent.mkdir(parents=True, exist_ok=True)
dst.write_bytes(bytes(b))
print("transposed", n, "nodes")
