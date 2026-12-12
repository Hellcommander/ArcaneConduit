"""Point a NIF's BSSkin::Instance bone refs at NiNodes of the same name inside the model (living ships Step 0).

The Void SFG Bridge writes skins for actors: the bone refs stay -1 and the engine fills them from the actor's
skeleton using the SkinAttach name list. A static or ship part has no skeleton, so this fills them from the
model's own bone nodes (export_skin_test.py puts one NiNode per bone into the model).

    python -I patch_skin_refs.py <in.nif> <out.nif>
Prints what it matched; fails if any SkinAttach name has no NiNode. Only the ref ints change (same size).
"""
import struct
import sys
from pathlib import Path


def parse(b: bytes):
	i = b.index(b"\n") + 1
	i += 4 + 1  # version, endian
	_uv, nb = struct.unpack_from("<II", b, i)
	i += 8
	bsv, = struct.unpack_from("<I", b, i)
	i += 4

	def sstr(i):
		n = b[i]
		return i + 1 + n

	i = sstr(i)
	if bsv >= 172:
		i += 4
	i = sstr(i)
	i = sstr(i)
	nt, = struct.unpack_from("<H", b, i)
	i += 2
	types = []
	for _ in range(nt):
		n, = struct.unpack_from("<I", b, i)
		i += 4
		types.append(b[i:i + n].decode())
		i += n
	idx = struct.unpack_from(f"<{nb}H", b, i)
	i += 2 * nb
	sizes = struct.unpack_from(f"<{nb}I", b, i)
	i += 4 * nb
	ns, _ml = struct.unpack_from("<II", b, i)
	i += 8
	strs = []
	for _ in range(ns):
		n, = struct.unpack_from("<I", b, i)
		i += 4
		strs.append(b[i:i + n].decode("latin1"))
		i += n
	ng, = struct.unpack_from("<I", b, i)
	i += 4 + 4 * ng
	offs = []
	for s in sizes:
		offs.append(i)
		i += s
	return [types[t & 0x7FFF] for t in idx], sizes, offs, strs


def main(src: Path, dst: Path) -> int:
	b = bytearray(src.read_bytes())
	kinds, sizes, offs, strs = parse(bytes(b))
	nodes = {}
	for k, (t, o) in enumerate(zip(kinds, offs)):
		if t == "NiNode":
			si, = struct.unpack_from("<i", b, o)
			if 0 <= si < len(strs):
				nodes[strs[si].lower()] = k
	attach = next(o for t, o in zip(kinds, offs) if t == "SkinAttach")
	# NiExtraData name (string index), then uint32 count + sized names
	j = attach + 4
	count, = struct.unpack_from("<I", b, j)
	j += 4
	names = []
	for _ in range(count):
		n, = struct.unpack_from("<I", b, j)
		j += 4
		names.append(bytes(b[j:j + n]).decode("latin1"))
		j += n
	skin = next(o for t, o in zip(kinds, offs) if t == "BSSkin::Instance")
	_root, _data, nbones = struct.unpack_from("<iiI", b, skin)
	if nbones != len(names):
		print(f"FAIL: skin has {nbones} bones, SkinAttach lists {len(names)}")
		return 1
	missing = [n for n in names if n.lower() not in nodes]
	if missing:
		print("FAIL: no NiNode for", missing)
		return 1
	for k, n in enumerate(names):
		struct.pack_into("<i", b, skin + 12 + 4 * k, nodes[n.lower()])
	dst.parent.mkdir(parents=True, exist_ok=True)
	dst.write_bytes(bytes(b))
	print(f"OK: {nbones} bone refs -> nodes", [(n, nodes[n.lower()]) for n in names][:6], "...")
	return 0


if __name__ == "__main__":
	raise SystemExit(main(Path(sys.argv[1]), Path(sys.argv[2])))
