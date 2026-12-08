"""Diff magic-adjacent RTTI + key strings between Starfield.exe and SkyrimSE.exe."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import re
from pathlib import Path

SF = (sfpaths.GAME_ROOT / r"Starfield.exe")
SK = (sfpaths.location("skyrim_se") / r"SkyrimSE.exe")
OUT = (sfpaths.GAME_ROOT / r"ArcaneConduit\tools\_magic_exe_compare.txt")

RTTI = re.compile(rb"\.\?A[UV]([A-Za-z0-9_@]+)@@")
IDENT = re.compile(rb"[\x20-\x7e]{6,96}")

KEEP = re.compile(
    r"(magic|spell|mgef|magicka|cast|projectile|explosion|hazard|shader|"
    r"imagespace|particle|gravity|antigrav|force|slowtime|cloak|invis|"
    r"paraly|telekin|summon|reanimat|absorb|dualcast|enchant|shout|"
    r"wordofpower|ward|soul|scroll|staff|concentration|boundweapon|"
    r"detectlife|nighteye|ethereal|banish|stagger|disarm|frenzy|"
    r"werewolf|vampire|grabactor|boostpack|chameleon|starborn|starpower|"
    r"plasma|emitter|beam|flame|barrier|cone|missile|arrow|grenade|"
    r"spline|decal|artobject|visualeffect|referenceeffect|procedural|"
    r"destruction|alteration|conjuration|illusion|restoration|"
    r"voicepoint|dragonsoul|rune|hazard)",
    re.I,
)

STRING_NEEDLES = (
    b"Magicka",
    b"MagickaRate",
    b"DualCast",
    b"Dual Casting",
    b"Concentration",
    b"FireAndForget",
    b"WordOfPower",
    b"TESShout",
    b"ShoutRecovery",
    b"WardPower",
    b"WardDeflection",
    b"SoulTrap",
    b"SoulGem",
    b"Telekinesis",
    b"SlowTime",
    b"DetectLife",
    b"BoundWeapon",
    b"Werewolf",
    b"VampireLord",
    b"GrabActor",
    b"Etherealize",
    b"Banish",
    b"Cloak",
    b"NightEye",
    b"Alteration",
    b"Conjuration",
    b"Destruction",
    b"Illusion",
    b"Restoration",
    b"Enchanting",
    b"VoicePoints",
    b"DragonSouls",
    b"StarPower",
    b"Antigravity",
    b"Boostpack",
    b"Chameleon",
    b"PlasmaProjectile",
    b"EmitterProjectile",
    b"BendableSpline",
    b"ForceData",
    b"IncreasedGravity",
    b"ReversedGravity",
    b"ActorMagicCaster",
    b"NonActorMagicCaster",
    b"CombatMagicCaster",
    b"MagicTarget",
    b"ActiveEffect",
    b"BarrierProjectile",
    b"FlameProjectile",
    b"BeamProjectile",
    b"MissileProjectile",
    b"ConeProjectile",
    b"ArrowProjectile",
    b"GrenadeProjectile",
    b"Hazard",
    b"ReferenceEffect",
    b"ShaderReference",
    b"ModelReference",
    b"SummonCreature",
    b"CommandSummoned",
    b"PeakValueModifier",
    b"AccumulatingMagnitude",
    b"ValueAndParts",
    b"Stimpak",
    b"PermanentReanimate",
    b"CapacityValueModifier",
    b"ResetFlora",
    b"DropResources",
    b"CannotCast",
    b"CastWhileShouting",
    b"ShoutWhileCasting",
    b"ItemCharge",
    b"RangedUnderWater",
    b"MultipleCast",
    b"PowerUsed",
    b"LeftHand",
    b"RightHand",
    b"EquipSpell",
    b"GetEquippedSpell",
    b"InterruptCast",
    b"DoCombatSpellApply",
    b"PlaceAtMe",
    b"ApplyHavokImpulse",
    b"PushActorAway",
    b"TranslateTo",
    b"SplineTranslateTo",
    b"PlayIdle",
    b"EffectShader",
    b"ImageSpaceModifier",
    b"CastingArt",
    b"HitEffectArt",
    b"EnchantArt",
    b"ImpactDataSet",
    b"TaperCurve",
    b"TaperDuration",
    b"TaperWeight",
    b"Area",
    b"DeliveryType",
    b"CastingType",
    b"Archetype",
    b"AssociatedItem",
    b"PerkToApply",
    b"NoHitEvent",
    b"FXPersist",
    b"GoryVisuals",
    b"Painless",
    b"NoDeathDispel",
    b"PowerAffectsMagnitude",
    b"PowerAffectsDuration",
    b"Painless",
    b"DispelWithKeywords",
    b"NoRecast",
    b"Guide",
    b"TurnUndead",
    b"Rally",
    b"Calm",
    b"Demoralize",
    b"Frenzy",
    b"Command",
    b"Disguise",
    b"SpawnHazard",
    b"SpawnScriptedRef",
    b"EnhanceWeapon",
    b"Lock",
    b"Open",
    b"Light",
    b"Darkness",
    b"Paralysis",
    b"Reanimate",
    b"Absorb",
    b"Dispel",
    b"ScriptEffect",
    b"ValueModifier",
    b"DualValueModifier",
    b"PeakValue",
    b"Stagger",
    b"Concussion",
    b"CureDisease",
    b"CurePoison",
    b"CureParalysis",
    b"CureAddiction",
    b"WerewolfFeed",
    b"SummonDuplicate",
    b"Immunity",
    b"DamageArchetype",
    b"GrabActorOffset",
    b"ShoutRecoveryMult",
    b"JumpingBonus",
    b"DetectLifeRange",
    b"WaterBreathing",
    b"WaterWalking",
    b"ReflectDamage",
    b"AbsorbChance",
    b"MagicResist",
    b"FireResist",
    b"FrostResist",
    b"ElectricResist",
    b"Invisibility",
    b"unusedStamina",
    b"Stamina",
    b"StaminaRate",
)


def rtti_names(data: bytes) -> set[str]:
    names: set[str] = set()
    for m in RTTI.finditer(data):
        pretty = m.group(1).decode("ascii", "ignore").replace("@", "::")
        # Drop template soup
        if len(pretty) > 80:
            continue
        if KEEP.search(pretty):
            names.add(pretty)
    return names


def string_hits(data: bytes) -> set[str]:
    found: set[str] = set()
    blob_lower = data  # needles are mixed case; search exact then ci
    for needle in STRING_NEEDLES:
        if needle in data or needle.lower() in data.lower():
            # collect nearby exact ASCII occurrences
            pass
    # exact occurrences of each needle as standalone-ish strings
    for m in IDENT.finditer(data):
        s = m.group().decode("ascii", "ignore")
        for needle in STRING_NEEDLES:
            n = needle.decode("ascii")
            if n.lower() in s.lower():
                found.add(s)
                break
    return found


def dump_exe(path: Path) -> tuple[set[str], set[str]]:
    print(f"reading {path} ({path.stat().st_size:,} bytes)...")
    data = path.read_bytes()
    return rtti_names(data), string_hits(data)


def fmt(title: str, items: set[str]) -> list[str]:
    return [title, f"count={len(items)}", *sorted(items, key=str.lower), ""]


def main() -> int:
    sf_rtti, sf_str = dump_exe(SF)
    sk_rtti, sk_str = dump_exe(SK)

    lines: list[str] = [
        "Starfield vs Skyrim SE magic-adjacent exe dump",
        f"starfield={SF.stat().st_size} skyrim={SK.stat().st_size}",
        "",
        *fmt("=== RTTI only in SKYRIM ===", sk_rtti - sf_rtti),
        *fmt("=== RTTI only in STARFIELD ===", sf_rtti - sk_rtti),
        *fmt("=== RTTI shared ===", sk_rtti & sf_rtti),
        *fmt("=== strings only in SKYRIM ===", sk_str - sf_str),
        *fmt("=== strings only in STARFIELD ===", sf_str - sk_str),
        *fmt("=== strings shared ===", sk_str & sf_str),
    ]
    OUT.write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {OUT}")
    print(f"rtti sk-only={len(sk_rtti - sf_rtti)} sf-only={len(sf_rtti - sk_rtti)} shared={len(sk_rtti & sf_rtti)}")
    print(f"str  sk-only={len(sk_str - sf_str)} sf-only={len(sf_str - sk_str)} shared={len(sk_str & sf_str)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
