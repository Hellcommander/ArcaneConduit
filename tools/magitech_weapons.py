"""Magi-Tech physical weapons — WEAP records from scratch via sfform.weap.

Whip / flail / nunchaku / rope / chain are melee items, not Conduit SPELs.
The alchemical launcher is a physical *gun* whose ammo is a lobbed shell.
No vanilla WEAP clones. Melee NIFs plus the launcher are Meshes/ArcaneConduit/weap_magitech_{whip,flail,nunchaku,rope,chain,launcher}.nif.
Those NIFs are MULTI_MESH Seg_* slabs (FLP tags in the node name). Collision
is the slab mesh itself (worldBound + Weapon ConvexHull), not a plugin chain
and not Arc_Behavior_Flail / Host of Chains.
The lobbed shell is Meshes/ArcaneConduit/proj_magitech_shell.nif.
Spellstone casters (wand / staff / orb / device) are clones of Arc_Weap_Conduit
so they keep Fireburst ammo, APPR, and the hex. KW_MagitechCaster marks them.
Staff uses stones.staffSlots (3); the others use stones.slots (2).

    python magitech_weapons.py
"""
from __future__ import annotations

import struct
from typing import Callable

from sfform import (
    EQUP_BOTH_HANDS,
    EQUP_GUN,
    KYWD_NONE,
    MELEE_ATTACK_AVERAGE,
    MELEE_ATTACK_FAST,
    MELEE_ATTACK_SLOW,
    MELEE_ATTACK_VERY_FAST,
    WEAPON_GUN,
    WEAPON_ONEHAND_DAGGER,
    WEAPON_ONEHAND_MACE,
    WEAPON_ONEHAND_SWORD,
    WEAPON_TWOHAND_SWORD,
    ammo,
    cobj,
    expl,
    kywd,
    proj,
    weap,
)
from sfplugin import FLAG_COMPRESSED, Record, Sub, zstring

KYWD_ANIM_ONEHANDED = 0x000143AA
KYWD_ANIM_GRIP_HEAVY = 0x00016759
KYWD_ANIM_SWORD = 0x00040DD3
KYWD_ANIM_TWO_HAND_BLOCK = 0x000476A5
KYWD_CAN_UNARMED_BLOCK = 0x00230326
KYWD_DISPLAY_MELEE = 0x00244895
KYWD_OBJECT_TYPE_WEAPON = 0x000F4AEA
KYWD_RETICLE_UNARMED = 0x000245A3
KYWD_WEAPON_DISPLAY_MELEE = 0x002811D0
KYWD_WEAPON_MELEE_1H = 0x0004A0A4
KYWD_WEAPON_MELEE_2H = 0x0004A0A5
KYWD_WEAPON_RANGED = 0x0002B714
KYWD_WEAPON_EXPLOSIVE = 0x0004C922
KYWD_WEAPON_HEAVY = 0x0004A0A3
KYWD_WEAPON_DISPLAY_HEAVY = 0x002811CF
DMGT_PHYSICAL = 0x00060A87
DMGT_PIERCING = 0x00208DCD
IPDS_MELEE_BLADE = 0x0005C498
MATT_MELEE_BLOCK_BLADE = 0x000D525E
INNR_COMMON_MELEE = 0x002FBE25

MELEE = [
    {
        "id": "whip",
        "edid": "Arc_Weap_MagitechWhip",
        "cobj": "co_Arc_Weap_MagitechWhip",
        "name": "Segmented Whip",
        "desc": (
            "A long flexible Magi-Tech lash. Damage is tip speed after a crack "
            "runs the segments. Not a flail, not a graviton tether, not a spell."
        ),
        "weapon_type": WEAPON_ONEHAND_SWORD,
        "hands": 1,
        "damage": 14.0,
        "weight": 1.5,
        "value": 1850,
        "speed": 1.25,
        "wmel": {
            "attack_speed": MELEE_ATTACK_VERY_FAST,
            "bash_damage": 0.0,
            "reach": 1.8,
            "stagger": 1,
        },
        "dmg_type": DMGT_PIERCING,
        "craft": "wire2_magnet1",
        "model": "ArcaneConduit\\weap_magitech_whip.nif",
    },
    {
        "id": "flail",
        "edid": "Arc_Weap_MagitechFlail",
        "cobj": "co_Arc_Weap_MagitechFlail",
        "name": "Segmented Flail",
        "desc": (
            "Rigid handle, short chain, heavy striking head. Damage is mass "
            "after a wind-up. A whip cracks; a flail smashes. Not Arc_Behavior_Flail."
        ),
        "weapon_type": WEAPON_ONEHAND_MACE,
        "hands": 1,
        "damage": 28.0,
        "weight": 4.5,
        "value": 2400,
        "speed": 0.75,
        "wmel": {
            "attack_speed": MELEE_ATTACK_SLOW,
            "bash_damage": 8.0,
            "reach": 1.05,
            "stagger": 3,
        },
        "dmg_type": DMGT_PHYSICAL,
        "craft": "magnet2_heavy1",
        "model": "ArcaneConduit\\weap_magitech_flail.nif",
    },
    {
        "id": "nunchaku",
        "edid": "Arc_Weap_MagitechNunchaku",
        "cobj": "co_Arc_Weap_MagitechNunchaku",
        "name": "Segmented Nunchaku",
        "desc": (
            "Two short rigid bars on one joint. Close-in and fast. Not a whip "
            "and not a flail."
        ),
        "weapon_type": WEAPON_ONEHAND_DAGGER,
        "hands": 1,
        "damage": 10.0,
        "weight": 1.0,
        "value": 1200,
        "speed": 1.4,
        "wmel": {
            "attack_speed": MELEE_ATTACK_VERY_FAST,
            "bash_damage": 0.0,
            "reach": 0.55,
            "stagger": 1,
        },
        "dmg_type": DMGT_PHYSICAL,
        "craft": "wire2",
        "model": "ArcaneConduit\\weap_magitech_nunchaku.nif",
    },
    {
        "id": "rope",
        "edid": "Arc_Weap_MagitechRope",
        "cobj": "co_Arc_Weap_MagitechRope",
        "name": "Segmented Rope",
        "desc": (
            "Whip-family lash in rope instead of leather. Slower crack, more wrap. "
            "Still not a flail."
        ),
        "weapon_type": WEAPON_ONEHAND_SWORD,
        "hands": 1,
        "damage": 12.0,
        "weight": 1.8,
        "value": 1500,
        "speed": 1.0,
        "wmel": {
            "attack_speed": MELEE_ATTACK_FAST,
            "bash_damage": 0.0,
            "reach": 1.7,
            "stagger": 2,
        },
        "dmg_type": DMGT_PHYSICAL,
        "craft": "wire2",
        "model": "ArcaneConduit\\weap_magitech_rope.nif",
    },
    {
        "id": "chain",
        "edid": "Arc_Weap_MagitechChain",
        "cobj": "co_Arc_Weap_MagitechChain",
        "name": "Segmented Chain",
        "desc": (
            "Metal links you swing as a weapon. Heavier than a whip, no flying "
            "head. Host of Chains is a magic SPELL — not this."
        ),
        "weapon_type": WEAPON_TWOHAND_SWORD,
        "hands": 2,
        "damage": 22.0,
        "weight": 6.0,
        "value": 2100,
        "speed": 0.9,
        "wmel": {
            "attack_speed": MELEE_ATTACK_AVERAGE,
            "bash_damage": 6.0,
            "reach": 1.4,
            "stagger": 2,
        },
        "dmg_type": DMGT_PHYSICAL,
        "craft": "wire3_magnet1",
        "model": "ArcaneConduit\\weap_magitech_chain.nif",
    },
]

CASTERS = [
    {
        "id": "wand",
        "edid": "Arc_Weap_MagitechWand",
        "cobj": "co_Arc_Weap_MagitechWand",
        "name": "Magi-Tech Wand",
        "desc": (
            "A Magi-Tech spellstone wand. Two sockets hang Magi-Tech SPELs onto "
            "the live Echoes shot without occupying hex cells. Same Conduit "
            "loom as Arc_Weap_Conduit — not a launcher, not melee."
        ),
        "craft": "wand",
        "slots": 2,
    },
    {
        "id": "staff",
        "edid": "Arc_Weap_MagitechStaff",
        "cobj": "co_Arc_Weap_MagitechStaff",
        "name": "Magi-Tech Staff",
        "desc": (
            "A Magi-Tech spellstone staff. Three sockets for combinations and "
            "area shapes. Same Conduit loom as Arc_Weap_Conduit."
        ),
        "craft": "staff",
        "slots": 3,
    },
    {
        "id": "orb",
        "edid": "Arc_Weap_MagitechOrb",
        "cobj": "co_Arc_Weap_MagitechOrb",
        "name": "Magi-Tech Orb",
        "desc": (
            "A Magi-Tech spellstone orb. Two sockets, area control. Same "
            "Conduit loom as Arc_Weap_Conduit."
        ),
        "craft": "orb",
        "slots": 2,
    },
    {
        "id": "device",
        "edid": "Arc_Weap_MagitechDevice",
        "cobj": "co_Arc_Weap_MagitechDevice",
        "name": "Magitech Spell Device",
        "desc": (
            "A Magi-Tech spellstone device. Two sockets; amplify / stabilize / "
            "overcharge are MagiTechRuntime ShotPatch presets, not extra items. "
            "Same Conduit loom as Arc_Weap_Conduit."
        ),
        "craft": "device",
        "slots": 2,
    },
]


def _melee_keywords(kw_tag: int, hands: int) -> list[int]:
    size = KYWD_WEAPON_MELEE_1H if hands == 1 else KYWD_WEAPON_MELEE_2H
    return [
        KYWD_ANIM_ONEHANDED,
        # HumanRace keeps AnimOneHanded even on the two-hand block stack.
        *([KYWD_ANIM_SWORD, KYWD_ANIM_TWO_HAND_BLOCK] if hands == 2 else []),
        KYWD_CAN_UNARMED_BLOCK,
        KYWD_DISPLAY_MELEE,
        KYWD_OBJECT_TYPE_WEAPON,
        KYWD_RETICLE_UNARMED,
        KYWD_WEAPON_DISPLAY_MELEE,
        size,
        kw_tag,
    ]


def _craft(kind: str, *, wire: int, magnet: int, heavy: int, crystal: int) -> list[tuple[int, int]]:
    if kind == "wire2_magnet1":
        return [(wire, 2), (magnet, 1)]
    if kind == "magnet2_heavy1":
        return [(magnet, 2), (heavy, 1)]
    if kind == "wire2":
        return [(wire, 2)]
    if kind == "wire3_magnet1":
        return [(wire, 3), (magnet, 1)]
    if kind == "launcher":
        return [(wire, 3), (magnet, 2), (crystal, 1), (heavy, 1)]
    if kind == "wand":
        return [(wire, 2), (crystal, 1)]
    if kind == "staff":
        return [(wire, 3), (magnet, 1), (crystal, 2)]
    if kind == "orb":
        return [(wire, 2), (magnet, 1), (crystal, 1)]
    if kind == "device":
        return [(wire, 3), (magnet, 2), (crystal, 1)]
    raise ValueError(f"unknown craft kit {kind}")


def _copy_record(donor: Record, *, edid: str, form_id: int) -> Record:
    rec = Record(
        donor.signature,
        form_id,
        donor.flags & ~FLAG_COMPRESSED,
        donor.version,
        donor.payload,
    )
    rec._subs = [Sub(s.tag, bytes(s.data)) for s in donor.subs]
    rec.set_sub(b"EDID", zstring(edid))
    rec.sync()
    return rec


def _set_full_desc(rec: Record, full: str, desc: str | None) -> None:
    seen_full = False
    for s in rec.subs:
        if s.tag == b"FULL":
            if not seen_full:
                s.data = zstring(full)
                seen_full = True
        elif s.tag == b"DESC" and desc is not None:
            s.data = zstring(desc)
    rec.sync()


def _add_keyword(rec: Record, form_id: int) -> None:
    packed = struct.pack("<I", form_id)
    kwda = rec.sub(b"KWDA")
    if kwda is None:
        rec.subs.append(Sub(b"KSIZ", struct.pack("<I", 1)))
        rec.subs.append(Sub(b"KWDA", packed))
        rec.sync()
        return
    if packed in kwda:
        return
    rec.set_sub(b"KWDA", kwda + packed)
    rec.set_sub(b"KSIZ", struct.pack("<I", (len(kwda) // 4) + 1))


def _fvpa(components: list[tuple[int, int]]) -> bytes:
    return b"".join(struct.pack("<III", fid, qty, 0) for fid, qty in components)


def author_caster_records(
    *,
    conduit: Record,
    kw_donor: Record,
    cobj_donor: Record,
    next_id: Callable[[], int],
    res_wire: int,
    res_magnet: int,
    res_heavy: int,
    res_crystal: int,
) -> list[Record]:
    """KYWD + four Conduit clones + four COBJs. Does not remint existing IDs."""
    made: list[Record] = []
    kw = _copy_record(kw_donor, edid="KW_MagitechCaster", form_id=next_id())
    _set_full_desc(kw, "Magi-Tech Caster", None)
    kw.set_sub(
        b"DNAM",
        zstring(
            "Physical Magi-Tech spellstone casters (wand / staff / orb / device). "
            "Clones of Arc_Weap_Conduit. Imbue and hex treat these as Conduit guns."
        ),
    )
    kw.set_sub(b"CNAM", bytes((80, 140, 220, 0)))
    made.append(kw)
    for row in CASTERS:
        rec = _copy_record(conduit, edid=row["edid"], form_id=next_id())
        _set_full_desc(rec, row["name"], row["desc"])
        _add_keyword(rec, kw.form_id)
        made.append(rec)
        cob = _copy_record(cobj_donor, edid=row["cobj"], form_id=next_id())
        cob.set_sub(b"DESC", zstring(row["name"]))
        cob.set_sub(b"CNAM", struct.pack("<I", rec.form_id))
        cob.set_sub(
            b"FVPA",
            _fvpa(_craft(
                row["craft"],
                wire=res_wire, magnet=res_magnet, heavy=res_heavy, crystal=res_crystal,
            )),
        )
        made.append(cob)
    return made


def _emit_melee(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    workbench: int,
    res_wire: int,
    res_magnet: int,
    res_heavy: int,
    res_crystal: int,
    kw_tag: int,
) -> list[Record]:
    made: list[Record] = []
    for row in MELEE:
        rec = add(weap(
            row["edid"],
            next_id(),
            full=row["name"],
            desc=row["desc"],
            model=row.get("model", ""),
            weapon_type=row["weapon_type"],
            equip_type=EQUP_BOTH_HANDS,
            damage=row["damage"],
            weight=row["weight"],
            value=row["value"],
            speed=row["speed"],
            wmel=row["wmel"],
            keywords=_melee_keywords(kw_tag, row["hands"]),
            damage_types=[(row["dmg_type"], 1)],
            bids=IPDS_MELEE_BLADE,
            bamt=MATT_MELEE_BLOCK_BLADE,
            innr=INNR_COMMON_MELEE,
        ))
        add(cobj(
            row["cobj"],
            next_id(),
            workbench=workbench,
            created=rec.form_id,
            count=1,
            components=_craft(
                row["craft"],
                wire=res_wire, magnet=res_magnet, heavy=res_heavy, crystal=res_crystal,
            ) + [(0x00252074, 1)],
            desc=row["name"],
        ))
        made.append(rec)
    return made


def _emit_launcher(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    workbench: int,
    res_wire: int,
    res_magnet: int,
    res_heavy: int,
    res_crystal: int,
    kw_tag: int,
) -> Record:
    burst = add(expl(
        "Arc_Expl_MagitechShell",
        next_id(),
        full="Alchemical Burst",
        damage=40.0,
        force=90.0,
        inner_radius=80.0,
        outer_radius=240.0,
        is_radius=240.0,
    ))
    shell = add(proj(
        "Arc_Proj_MagitechShell",
        next_id(),
        full="Alchemical Shell",
        model="ArcaneConduit\\proj_magitech_shell.nif",
        dest_explosion=burst.form_id,
        gravity=1.6,
        speed=850.0,
        range=2200.0,
        explosion=burst.form_id,
        explosion_timer=2.0,
        impact_force=40.0,
        nam1=r"Effects\WeaponFX\MuzMachineGun01.nif",
    ))
    round_ = add(ammo(
        "Arc_Ammo_MagitechShell",
        next_id(),
        full="Alchemical Shell",
        desc="Magi-Tech reagent shell. Lobs from the alchemical launcher. Dual-cast Magi-Tech grenade SPELs Mix onto this lob (cap 3 reagents).",
        projectile=shell.form_id,
        value=45,
        weight=0.15,
        damage=0.0,
    ))
    gun = add(weap(
        "Arc_Weap_MagitechLauncher",
        next_id(),
        full="Alchemical Launcher",
        desc=(
            "A physical Magi-Tech grenade gun. Mixes reagent shells and lobs them "
            "on a fuse. No spellstone. Not a Conduit SPEL — the ammo is the lob."
        ),
        model="ArcaneConduit\\weap_magitech_launcher.nif",
        weapon_type=WEAPON_GUN,
        equip_type=EQUP_GUN,
        ammo=round_.form_id,
        projectile=shell.form_id,
        capacity=8,
        damage=25.0,
        range_min=8.0,
        range_max=22.0,
        shots_per_second=1.0,
        reload_seconds=2.0,
        weight=6.5,
        value=5200,
        damage_types=[(DMGT_PHYSICAL, 1)],
        keywords=[
            KYWD_OBJECT_TYPE_WEAPON,
            KYWD_WEAPON_RANGED,
            KYWD_WEAPON_EXPLOSIVE,
            KYWD_WEAPON_HEAVY,
            KYWD_WEAPON_DISPLAY_HEAVY,
            KYWD_ANIM_GRIP_HEAVY,  # Vanilla FP/TP graph, independent of AnimArcConduit.
            kw_tag,
        ],
    ))
    add(cobj(
        "co_Arc_Weap_MagitechLauncher",
        next_id(),
        workbench=workbench,
        created=gun.form_id,
        count=1,
        components=_craft(
            "launcher",
            wire=res_wire, magnet=res_magnet, heavy=res_heavy, crystal=res_crystal,
        ),
        desc="Alchemical Launcher",
    ))
    return gun


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    workbench: int,
    res_wire: int,
    res_magnet: int,
    res_heavy: int,
    res_crystal: int,
    conduit: Record | None = None,
    cobj_conduit: Record | None = None,
) -> dict[str, Record]:
    kw_melee = add(kywd(
        "KW_MagitechMelee",
        next_id(),
        type=KYWD_NONE,
        full="Magi-Tech Melee",
        notes=(
            "Physical Magi-Tech segmented melee (whip / flail / nunchaku / "
            "rope / chain). Not Arc_Behavior_Flail. Imbue coats these on bash."
        ),
        color=(160, 80, 200, 0),
    ))
    kw_gun = add(kywd(
        "KW_MagitechLauncher",
        next_id(),
        type=KYWD_NONE,
        full="Magi-Tech Launcher",
        notes="Physical alchemical grenade gun. Ammo is lobbed shells, not a SPEL. Imbue coats the shell on hit.",
        color=(200, 90, 40, 0),
    ))
    melee = _emit_melee(
        add, next_id,
        workbench=workbench,
        res_wire=res_wire, res_magnet=res_magnet,
        res_heavy=res_heavy, res_crystal=res_crystal,
        kw_tag=kw_melee.form_id,
    )
    launcher = _emit_launcher(
        add, next_id,
        workbench=workbench,
        res_wire=res_wire, res_magnet=res_magnet,
        res_heavy=res_heavy, res_crystal=res_crystal,
        kw_tag=kw_gun.form_id,
    )
    casters: list[Record] = []
    if conduit is not None and cobj_conduit is not None:
        for rec in author_caster_records(
            conduit=conduit,
            kw_donor=kw_gun,
            cobj_donor=cobj_conduit,
            next_id=next_id,
            res_wire=res_wire, res_magnet=res_magnet,
            res_heavy=res_heavy, res_crystal=res_crystal,
        ):
            casters.append(add(rec))
    return {"melee": melee, "launcher": launcher, "casters": casters}


def main() -> int:
    print(f"{'id':<10} {'edid':<30} type  dmg  reach  spd")
    for row in MELEE:
        wmel = row["wmel"]
        print(
            f"{row['id']:<10} {row['edid']:<30} "
            f"{row['weapon_type']:>4} {row['damage']:5.1f} "
            f"{wmel['reach']:6.2f} {row['speed']:4.2f}"
        )
    print("launcher   Arc_Weap_MagitechLauncher      9  25.0   lob   1.00")
    for row in CASTERS:
        print(
            f"{row['id']:<10} {row['edid']:<30} "
            f"clone Conduit  slots={row['slots']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
