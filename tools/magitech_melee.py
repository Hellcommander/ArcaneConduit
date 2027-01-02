"""Magi-Tech segmented melee — physical WEAP records from scratch.

Whip, flail, nunchaku, rope, and chain are items, not Conduit SPELs.
sfform.weap() writes the combat block (WGEN/WMEL/WDMG). No vanilla WEAP
clone. Unique NIFs come later; these records are STOP-only until then.

    python magitech_melee.py   # print the table
"""
from __future__ import annotations

from typing import Callable

from sfform import (
    EQUP_BOTH_HANDS,
    KYWD_NONE,
    MELEE_ATTACK_AVERAGE,
    MELEE_ATTACK_FAST,
    MELEE_ATTACK_SLOW,
    MELEE_ATTACK_VERY_FAST,
    WEAPON_ONEHAND_DAGGER,
    WEAPON_ONEHAND_MACE,
    WEAPON_ONEHAND_SWORD,
    WEAPON_TWOHAND_SWORD,
    cobj,
    kywd,
    weap,
)
from sfplugin import Record

# Vanilla melee keywords / materials (Starfield.esm). Not donor WEAP records.
KYWD_ANIM_ONEHANDED = 0x000143AA
KYWD_CAN_UNARMED_BLOCK = 0x00230326
KYWD_DISPLAY_MELEE = 0x00244895
KYWD_OBJECT_TYPE_WEAPON = 0x000F4AEA
KYWD_RETICLE_UNARMED = 0x000245A3
KYWD_WEAPON_DISPLAY_MELEE = 0x002811D0
KYWD_WEAPON_MELEE_1H = 0x0004A0A4
KYWD_WEAPON_MELEE_2H = 0x0004A0A5
DMGT_PHYSICAL = 0x00060A87
DMGT_PIERCING = 0x00208DCD
IPDS_MELEE_BLADE = 0x0005C498
MATT_MELEE_BLOCK_BLADE = 0x000D525E
INNR_COMMON_MELEE = 0x002FBE25

# CombatKnife reach is 0.6, RescueAxe 0.9. Whip must out-reach both.
WEAPONS = [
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
    },
]


def _melee_keywords(kw_tag: int, hands: int) -> list[int]:
    size = KYWD_WEAPON_MELEE_1H if hands == 1 else KYWD_WEAPON_MELEE_2H
    return [
        KYWD_ANIM_ONEHANDED,
        KYWD_CAN_UNARMED_BLOCK,
        KYWD_DISPLAY_MELEE,
        KYWD_OBJECT_TYPE_WEAPON,
        KYWD_RETICLE_UNARMED,
        KYWD_WEAPON_DISPLAY_MELEE,
        size,
        kw_tag,
    ]


def _craft(kind: str, *, wire: int, magnet: int, heavy: int) -> list[tuple[int, int]]:
    if kind == "wire2_magnet1":
        return [(wire, 2), (magnet, 1)]
    if kind == "magnet2_heavy1":
        return [(magnet, 2), (heavy, 1)]
    if kind == "wire2":
        return [(wire, 2)]
    if kind == "wire3_magnet1":
        return [(wire, 3), (magnet, 1)]
    raise ValueError(f"unknown craft kit {kind}")


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    workbench: int,
    res_wire: int,
    res_magnet: int,
    res_heavy: int,
) -> list[Record]:
    """Author Magi-Tech melee WEAPs + weapon-bench COBJs. Returns the WEAPs."""
    kw_tag = add(kywd(
        "KW_MagitechMelee",
        next_id(),
        type=KYWD_NONE,
        full="Magi-Tech Melee",
        notes=(
            "Physical Magi-Tech segmented melee (whip / flail / nunchaku / "
            "rope / chain). Not Arc_Behavior_Flail. Imbue may coat these later."
        ),
        color=(160, 80, 200, 0),
    ))
    made: list[Record] = []
    for row in WEAPONS:
        rec = add(weap(
            row["edid"],
            next_id(),
            full=row["name"],
            desc=row["desc"],
            weapon_type=row["weapon_type"],
            equip_type=EQUP_BOTH_HANDS,
            damage=row["damage"],
            weight=row["weight"],
            value=row["value"],
            speed=row["speed"],
            wmel=row["wmel"],
            keywords=_melee_keywords(kw_tag.form_id, row["hands"]),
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
                row["craft"], wire=res_wire, magnet=res_magnet, heavy=res_heavy,
            ) + [(0x00252074, 1)],
            desc=row["name"],
        ))
        made.append(rec)
    return made


def main() -> int:
    print(f"{'id':<10} {'edid':<28} type  dmg  reach  spd  stg  hands")
    for row in WEAPONS:
        wmel = row["wmel"]
        print(
            f"{row['id']:<10} {row['edid']:<28} "
            f"{row['weapon_type']:>4} {row['damage']:5.1f} "
            f"{wmel['reach']:6.2f} {row['speed']:4.2f} "
            f"{wmel['stagger']:4}  {row['hands']}H"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
