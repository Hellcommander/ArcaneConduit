"""Build a Brewing drop-in from game and mod plugins in load order (masters first)."""
import argparse
import json
from pathlib import Path
import re
import struct

from sfplugin import iter_records, read_tes4
from sfform import WAM2, PROD, EQUP_GRENADE, AMMO_DNAM


def potency(key, record):
    # Score native area and damage plus the authored alchemy tier. Script
    # payloads without native damage can be retuned by later Brewing files.
    damage, _, radius = struct.unpack_from("<fff", record.sub(b"ENAM"), 104)
    typed = sum(struct.unpack_from("<I", s.data, i + 4)[0]
                for s in record.subs if s.tag == b"DAMA"
                for i in range(0, len(s.data)-11, 12))
    score = max(0, damage) + typed + 8 * max(0, radius - 4)
    tier = 1 + sum(score >= threshold for threshold in (35, 90, 160, 250))
    authored = re.match(r"(?:MS_ABomb_(?:poison_)?|PSN_Grenade_)0([0-4])_", key)
    if authored:
        tier = max(tier, 1 + int(authored[1]))
    elif key.startswith("SFBGS001_VortexGrenade_"):
        tier = max(tier, 5 if key.endswith(("StableSummon", "Random")) else 4)
    elif key.startswith("MS_ABomb_Hydro"):
        tier = max(tier, 2 + int(radius >= 5))
    elif key.startswith("FLP_Blast_"):
        tier = max(tier, 4 if key.endswith(("Plasma","Lava","Volatile")) else 2)
    return tier


def index(files):
    forms = {}
    for path in files:
        masters = [m.lower() for m in read_tes4(path).masters]

        def resolve(fid, masters=masters, owner=path.name.lower()):
            if not fid:
                return None
            slot = fid >> 24
            return (masters[slot] if slot < len(masters) else owner, fid & 0xffffff)

        for record in iter_records(path, {b"WEAP", b"AMMO", b"PROJ", b"EXPL"}):
            key = resolve(record.form_id)
            if record.flags & 0x20:
                forms.pop(key, None)
            else:
                forms[key] = (record, resolve)

    def lookup(key, tag):
        entry = forms.get(key)
        return entry if entry and entry[0].signature == tag else (None, None)

    def edid(record):
        return (record.sub(b"EDID") or b"").rstrip(b"\0").decode("ascii", "replace")

    bombs = {}
    for weapon, ref in forms.values():
        if weapon.signature != b"WEAP" or weapon.sub(b"ETYP") != struct.pack("<I", EQUP_GRENADE):
            continue
        if not weapon.sub(b"WAM2"):
            continue
        data = WAM2.unpack(weapon.sub(b"WAM2"))
        projectile = ref(data["projectile"])
        if not projectile:
            ammo, source = lookup(ref(data["ammo"]), b"AMMO")
            if ammo and ammo.sub(b"DNAM"):
                projectile = source(AMMO_DNAM.unpack(ammo.sub(b"DNAM"))["projectile"])
        proj, source = lookup(projectile, b"PROJ")
        if not proj or not proj.sub(b"PROD"):
            continue
        blast, _ = lookup(source(PROD.unpack(proj.sub(b"PROD"))["explosion"]), b"EXPL")
        if not blast or len(blast.sub(b"ENAM") or b"") < 116:
            continue
        name, payload = edid(weapon), edid(blast)
        if "mine" in name.lower() or "mine" in edid(proj).lower():
            continue
        if all(re.fullmatch(r"[a-zA-Z0-9_]{1,128}", k) for k in (name, payload)):
            if name in bombs:
                raise ValueError(f"ambiguous weapon editor ID {name}")
            bombs[name] = [payload, potency(name, blast)]
    return {"bombs": bombs}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugins", nargs="+", type=Path)
    parser.add_argument("-o", "--output", type=Path, required=True)
    args = parser.parse_args()
    result = index(args.plugins)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, sort_keys=True, indent=2)+"\n", encoding="utf8")
    print(len(result["bombs"]), "bombs written to", args.output)
