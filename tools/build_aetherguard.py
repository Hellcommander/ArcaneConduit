"""Stage two Aetherguard lead options and their matching combat database rows."""
from pathlib import Path
import struct
import tempfile

import magitech_melee as melee
import sfform as forms
from sfplugin import iter_records, local_form_id, read_tes4, validate_plugin, write_flat_plugin


STAGE = Path(__file__).resolve().parents[2] / "Build" / "Data"
PLUGIN = "ArcaneConduit-Aetherguard.esm"
MOVES = Path("SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets")
KITS = {"right": 0x800, "left": 0x801}
HANDS = {"right": 0x13F42, "left": 0x13F43}
LEGS = {"right": 0x49BE1, "left": 0x49BE2}
BOOTS = {"right": 0x804, "left": 0x805}
# CombatKnife [00035A48] association and APPR, including all four legendary ranks.
MELEE_PARENTS = (0x1E32C8,0x329ABC,0x329ABD,0x3198F2,0x2FB3C0,0x2FB3C2,0x3197C8)
ASSOCIATION = 0x1F70E1
WEAPON_BENCH = 0x002CE1C0
CAELUMITE = 0x00252074
ZERO_WIRE = 0x0024576E
ISOCENTERED_MAGNET = 0x0024578A


def form_id(local: int) -> int:
    return local_form_id(1, local, small=True)


def records():
    yield forms.kywd("Arc_kw_AetherguardFist", form_id(0x808))
    for side, local in [*KITS.items(), *BOOTS.items()]:
        foot = local in BOOTS.values()
        name = f"Aetherguard | {side.title()} " + ("overshoe core" if foot else "fist")
        editor = f"Arc_Weap_Aetherguard_{side.title()}" + ("Foot" if foot else "")
        weapon = forms.weap(
            editor, form_id(local), full=name, weapon_type=forms.WEAPON_UNARMED,
            desc=(f"Equip on the {side} leg to upgrade kicks while wielding another weapon." if foot else
                  f"Occupies the {side} hand. Combine with overshoes or a one-handed weapon."),
            equip_type=(LEGS if foot else HANDS)[side], damage=18.0, weight=.4 if foot else 1., value=1100,
            wgen={"oxygen_cost":40.0},
            wmel={"attack_speed": forms.MELEE_ATTACK_FAST, "reach": 1.0, "stagger": 1},
            keywords=[melee.KYWD_CAN_UNARMED_BLOCK, melee.KYWD_RETICLE_UNARMED,
                      melee.KYWD_OBJECT_TYPE_WEAPON, melee.KYWD_DISPLAY_MELEE,
                      melee.KYWD_WEAPON_DISPLAY_MELEE, ASSOCIATION,
                      *([] if foot else [melee.KYWD_WEAPON_MELEE_1H,form_id(0x808)])],
            damage_types=[(melee.DMGT_PHYSICAL, 1)],
        )
        index=next(i for i,s in enumerate(weapon.subs) if s.tag==b"DESC")+1
        weapon.subs.insert(index,type(weapon.subs[0])(b"APPR",struct.pack("<7I",*MELEE_PARENTS)))
        weapon.sync()
        yield weapon
        yield forms.cobj(
            "co_" + editor, form_id(local + 2), workbench=WEAPON_BENCH,
            created=form_id(local), desc=name,
            components=[(CAELUMITE, 1), (ZERO_WIRE, 2), (ISOCENTERED_MAGNET, 1)],
        )


def verify(path: Path) -> None:
    report = validate_plugin(path)
    header = read_tes4(path)
    if len(report) != 1 or not header.small or not header.is_esm or header.masters != ["Starfield.esm"]:
        raise ValueError(report)
    items = {r.form_id: r for r in iter_records(path, {b"WEAP", b"COBJ"})}
    if len([r for r in items if form_id(0x800)<=r<=form_id(0x807)]) != 8:
        raise ValueError("Expected four weapons and four recipes")
    for side, local in [*KITS.items(), *BOOTS.items()]:
        foot = local in BOOTS.values()
        weapon = items[form_id(local)]
        recipe = items[form_id(local + 2)]
        suffix="Foot" if foot else ""
        if weapon.sub(b"EDID") != f"Arc_Weap_Aetherguard_{side.title()}{suffix}".encode() + bytes(1):
            raise ValueError(f"Weapon mismatch for {side}")
        assert weapon.sub(b"ETYP")==struct.pack("<I",(LEGS if foot else HANDS)[side])
        assert weapon.sub(b"APPR")==struct.pack("<7I",*MELEE_PARENTS)
        assert forms.WGEN.unpack(weapon.sub(b"WGEN"))["oxygen_cost"]==40
        if forms.WGEN.unpack(weapon.sub(b"WGEN"))["type"] != forms.WEAPON_UNARMED:
            raise ValueError(f"Wrong weapon type for {side}")
        if recipe.sub(b"CNAM") != struct.pack("<I", weapon.form_id) or recipe.sub(b"BNAM") != struct.pack("<I", WEAPON_BENCH):
            raise ValueError(f"Wrong recipe target for {side}")
    print(report[0], "Verified two hand slots, two foot cores and four recipes.")


def main() -> None:
    destination = STAGE / MOVES
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=STAGE.parent) as scratch:
        plugin = Path(scratch) / PLUGIN
        write_flat_plugin(
            plugin, masters=["Starfield.esm"], records=list(records()), author="ArcaneConduit",
            description="Aetherguard martial arts equipment", is_esm=True, small=True,
            next_object_id=0x809, group_order=["KYWD", "WEAP", "COBJ"],
        )
        verify(plugin)
        mapping = Path(scratch) / "aetherguard-gear.aeg"
        rows = ["pack|1|ag_gear"]
        for side, local in KITS.items():
            rows.append(f"weapon|{PLUGIN}|0x{local:X}|aetherguard:default|{side}")
        mapping.write_text("\n".join(rows) + "\n", encoding="utf-8")
        plugin.replace(STAGE / PLUGIN)
        mapping.replace(destination / mapping.name)


if __name__ == "__main__":
    main()
