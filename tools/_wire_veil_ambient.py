"""Wire Veil ambient xenogens into build / SFSE / INI / ecology / jobs."""
from __future__ import annotations

import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "ArcaneConduit" / "tools"
PLUGIN_SRC = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src"
INI_CANDIDATES = [
    ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "ArcaneConduit.ini",
    ROOT / "Data" / "SFSE" / "Plugins" / "ArcaneConduit.ini",
]
MOUNT_CANDIDATES = [
    ROOT / "SFCoreFixes" / "plugins" / "CreatureMount" / "CreatureMount.ini",
    ROOT / "Data" / "SFSE" / "Plugins" / "CreatureMount.ini",
]
ECOLOGY_CANDIDATES = [
    ROOT / "creature drafts" / "veil nursery ecology.txt",
    ROOT / "creature drafts" / "veil nursery ecology.txt",
]
JOBS = ROOT / "SFMAG" / "dist" / "jobs"

# Canonical EDIDs from the four factories.
NPC_MYCO = "Arc_NPC_MycohydraStrider"
NPC_BURROW = "Arc_NPC_BurrowbackIronfeeder"
NPC_FOG = "Arc_NPC_FogWispSporeling"
NPC_BONE = "Arc_NPC_BoneGardenReclaimer"
RACE_MYCO = "Arc_Race_Mycohydra"
RACE_BURROW = "Arc_Race_Burrowback"
RACE_FOG = "Arc_Race_FogWisp"
RACE_BONE = "Arc_Race_BoneGarden"
KW_MYCO = "KW_MycohydraSpecies"
KW_BURROW = "KW_BurrowbackSpecies"
KW_FOG = "KW_FogWispSpecies"
KW_BONE = "KW_BoneGardenSpecies"


def write(path: Path, text: str) -> None:
    path.write_text(text, encoding="utf-8")
    print(f"  wrote {path.relative_to(ROOT)}")


def patch_build() -> None:
    path = TOOLS / "build.py"
    text = path.read_text(encoding="utf-8", errors="replace")

    if "emit_mycohydra" not in text:
        for anchor in (
            "from sporeflier import emit as emit_sporeflier  # noqa: E402\n",
            "from sporeflier import emit as emit_sporeflier\n",
        ):
            if anchor in text:
                text = text.replace(
                    anchor,
                    anchor
                    + "from mycohydra import emit as emit_mycohydra  # noqa: E402\n"
                    + "from burrowback import emit as emit_burrowback  # noqa: E402\n"
                    + "from fogwisp import emit as emit_fogwisp  # noqa: E402\n"
                    + "from bonegarden import emit as emit_bonegarden  # noqa: E402\n",
                )
                break
        else:
            raise SystemExit("build.py: sporeflier import anchor missing")

    if "emit_mycohydra(" not in text:
        # Find flier extend line.
        m = re.search(r"^(\s*)(\w+_persist|\w+_achrs).*(flier|spore).*$", text, re.M | re.I)
        # Prefer explicit extend of flier ACHRs.
        m = re.search(r"^(\s*)(\w+)\.extend\((\w*flier\w*)\)\s*$", text, re.M | re.I)
        if not m:
            raise SystemExit("build.py: flier extend anchor missing")
        indent, container, _flier = m.group(1), m.group(2), m.group(3)
        block = f"""{m.group(0)}
{indent}myco_npc, myco_achrs = emit_mycohydra(
{indent}    out.add,
{indent}    next_id,
{indent}    loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
{indent}    kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
{indent}    kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
{indent}    kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
{indent})
{indent}{container}.extend(myco_achrs)
{indent}burrow_npc, burrow_achrs = emit_burrowback(
{indent}    out.add,
{indent}    next_id,
{indent}    loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
{indent}    kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
{indent}    kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
{indent}    kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
{indent})
{indent}{container}.extend(burrow_achrs)
{indent}fog_npc, fog_achrs = emit_fogwisp(
{indent}    out.add,
{indent}    next_id,
{indent}    loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
{indent}    kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
{indent}    kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
{indent}    kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
{indent})
{indent}{container}.extend(fog_achrs)
{indent}bone_npc, bone_achrs = emit_bonegarden(
{indent}    out.add,
{indent}    next_id,
{indent}    loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
{indent}    kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
{indent}    kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
{indent}    kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
{indent})
{indent}{container}.extend(bone_achrs)
"""
        text = text.replace(m.group(0), block, 1)

    if "Mycohydra {" not in text:
        text = re.sub(
            r'(f"SporeFlier \{[^}]+\})"',
            r'\1 + "\n'
            r'        f"Mycohydra {myco_npc.form_id:08X} + "\n'
            r'        f"Burrowback {burrow_npc.form_id:08X} + "\n'
            r'        f"FogWisp {fog_npc.form_id:08X} + "\n'
            r'        f"BoneGarden {bone_npc.form_id:08X})"',
            text,
            count=1,
        )
    write(path, text)


def patch_plugin() -> None:
    path = PLUGIN_SRC / "Plugin.cpp"
    text = path.read_text(encoding="utf-8", errors="replace")

    if '#include "Mycohydra.h"' not in text:
        text = text.replace(
            '#include "SporeFlier.h"\n',
            '#include "SporeFlier.h"\n'
            '#include "Mycohydra.h"\n'
            '#include "Burrowback.h"\n'
            '#include "FogWisp.h"\n'
            '#include "BoneGarden.h"\n',
        )

    if "Mycohydra::Update" not in text:
        text = re.sub(
            r"(Hydromeycel::Update\([^)]+\);\n)",
            r"\1\t\t\t\tMycohydra::Update(seconds);\n"
            r"\t\t\t\tFogWisp::Update(seconds);\n"
            r"\t\t\t\tBoneGarden::Update(seconds);\n",
            text,
            count=1,
        )
        # If seconds vs a_seconds mismatch, also try literal from file.
        if "Mycohydra::Update" not in text:
            text = re.sub(
                r"(Hydromeycel::Update\(([^)]+)\);\n)",
                r"\1\t\t\t\tMycohydra::Update(\2);\n"
                r"\t\t\t\tFogWisp::Update(\2);\n"
                r"\t\t\t\tBoneGarden::Update(\2);\n",
                text,
                count=1,
            )

    if "Mycohydra::Load" not in text:
        text = text.replace(
            "SporeFlier::Load();\n",
            "SporeFlier::Load();\n"
            "\t\tMycohydra::Load();\n"
            "\t\tBurrowback::Load();\n"
            "\t\tFogWisp::Load();\n"
            "\t\tBoneGarden::Load();\n",
        )
    if "Mycohydra::Init" not in text:
        text = text.replace(
            "SporeFlier::Init();\n",
            "SporeFlier::Init();\n"
            "\t\tMycohydra::Init();\n"
            "\t\tBurrowback::Init();\n"
            "\t\tFogWisp::Init();\n"
            "\t\tBoneGarden::Init();\n",
        )
    write(path, text)


def patch_body_material() -> None:
    path = PLUGIN_SRC / "BodyMaterial.cpp"
    text = path.read_text(encoding="utf-8", errors="replace")
    if KW_MYCO in text:
        print("  skip BodyMaterial.cpp")
        return
    text = text.replace(
        'Bind("Arc_NPC_SporeFlier", "chitin");\n',
        'Bind("Arc_NPC_SporeFlier", "chitin");\n'
        f'\t\t\tBind("{NPC_MYCO}", "chitin");\n'
        f'\t\t\tBind("{RACE_MYCO}", "chitin");\n'
        f'\t\t\tBind("{NPC_BURROW}", "metal");\n'
        f'\t\t\tBind("{RACE_BURROW}", "metal");\n'
        f'\t\t\tBind("{NPC_FOG}", "chitin");\n'
        f'\t\t\tBind("{RACE_FOG}", "chitin");\n'
        f'\t\t\tBind("{NPC_BONE}", "chitin");\n'
        f'\t\t\tBind("{RACE_BONE}", "chitin");\n',
    )
    text = text.replace(
        'BindKeyword("KW_SporeFlierSpecies", "chitin");\n',
        'BindKeyword("KW_SporeFlierSpecies", "chitin");\n'
        f'\t\t\tBindKeyword("{KW_MYCO}", "chitin");\n'
        f'\t\t\tBindKeyword("{KW_BURROW}", "metal");\n'
        f'\t\t\tBindKeyword("{KW_FOG}", "chitin");\n'
        f'\t\t\tBindKeyword("{KW_BONE}", "chitin");\n',
    )
    write(path, text)


def patch_config() -> None:
    path = PLUGIN_SRC / "Config.h"
    text = path.read_text(encoding="utf-8", errors="replace")
    if KW_MYCO in text:
        print("  skip Config.h")
        return
    text = text.replace(
        '"KW_SporeFlierSpecies"\n',
        '"KW_SporeFlierSpecies",\n'
        f'\t\t\t"{KW_MYCO}",\n'
        f'\t\t\t"{KW_BURROW}",\n'
        f'\t\t\t"{KW_FOG}",\n'
        f'\t\t\t"{KW_BONE}"\n',
    )
    write(path, text)


def patch_ini(path: Path) -> None:
    text = path.read_text(encoding="utf-8", errors="replace")
    if KW_MYCO in text:
        print(f"  skip {path.name}")
        return

    # Xeno keyword CSV.
    m = re.search(r"^(sXenoKeywords=.+)$", text, re.M)
    if not m:
        raise SystemExit(f"{path}: sXenoKeywords missing")
    line = m.group(1)
    text = text.replace(
        line,
        line.rstrip()
        + f",{KW_MYCO},{KW_BURROW},{KW_FOG},{KW_BONE}",
        1,
    )

    # Template map (after SporeFlier rows).
    if "KW_SporeFlierSpecies=" in text and f"{NPC_MYCO}=" not in text:
        text = text.replace(
            "KW_SporeFlierSpecies=",
            f"{NPC_MYCO}=xeno_sporeflier\n"
            f"{RACE_MYCO}=xeno_sporeflier\n"
            f"{KW_MYCO}=xeno_sporeflier\n"
            f"{NPC_BURROW}=xeno_grazer\n"
            f"{RACE_BURROW}=xeno_grazer\n"
            f"{KW_BURROW}=xeno_grazer\n"
            f"{NPC_FOG}=xeno_sporeflier\n"
            f"{RACE_FOG}=xeno_sporeflier\n"
            f"{KW_FOG}=xeno_sporeflier\n"
            f"{NPC_BONE}=xeno_grazer\n"
            f"{RACE_BONE}=xeno_grazer\n"
            f"{KW_BONE}=xeno_grazer\n"
            "KW_SporeFlierSpecies=",
            1,
        )

    # Body material map.
    if "KW_SporeFlierSpecies=chitin" in text and f"{KW_MYCO}=chitin" not in text:
        text = text.replace(
            "KW_SporeFlierSpecies=chitin",
            "KW_SporeFlierSpecies=chitin\n"
            f"{NPC_MYCO}=chitin\n"
            f"{RACE_MYCO}=chitin\n"
            f"{KW_MYCO}=chitin\n"
            f"{NPC_BURROW}=metal\n"
            f"{RACE_BURROW}=metal\n"
            f"{KW_BURROW}=metal\n"
            f"{NPC_FOG}=chitin\n"
            f"{RACE_FOG}=chitin\n"
            f"{KW_FOG}=chitin\n"
            f"{NPC_BONE}=chitin\n"
            f"{RACE_BONE}=chitin\n"
            f"{KW_BONE}=chitin",
            1,
        )
    write(path, text)


def patch_mount(path: Path) -> None:
    text = path.read_text(encoding="utf-8", errors="replace")
    if KW_MYCO in text:
        print(f"  skip {path.name}")
        return
    text = text.replace(
        "KW_IronShellSpecies,KW_BiometalVoidSquid",
        f"KW_IronShellSpecies,{KW_MYCO},{KW_BURROW},{KW_FOG},{KW_BONE},KW_BiometalVoidSquid",
    )
    text = text.replace(
        "Arc_Race_IronShell",
        f"Arc_Race_IronShell,{RACE_MYCO},{RACE_BURROW},{RACE_FOG},{RACE_BONE}",
    )
    if f"{KW_MYCO}=" not in text:
        text = text.replace(
            "KW_IronShellSpecies=",
            "KW_IronShellSpecies=",
        )
        # Append seat lines after IronShell seat.
        m = re.search(r"^KW_IronShellSpecies=.*$", text, re.M)
        if m:
            text = text.replace(
                m.group(0),
                m.group(0)
                + f"\n{KW_MYCO}=COM|18|260"
                + f"\n{KW_BURROW}=COM|28|220"
                + f"\n{KW_FOG}=COM|16|360"
                + f"\n{KW_BONE}=COM|14|180",
                1,
            )
    write(path, text)


def patch_ecology() -> None:
    path = next((p for p in ECOLOGY_CANDIDATES if p.exists()), None)
    if not path:
        print("  skip ecology (missing)")
        return
    text = path.read_text(encoding="utf-8", errors="replace")
    if "Mycohydra Strider" in text:
        print("  skip ecology")
        return
    text = text.replace(
        "Status: PLANNED — endemic unique xeno (unique art later)\n   Niche: large herbivore",
        "Status: SHIPPING as Burrowback Ironfeeder\n   Niche: large herbivore",
    )
    text = text.replace(
        "9. Bone-Garden Symbiotes\n   Status: PLANNED",
        "9. Bone-Garden Symbiotes\n   Status: SHIPPING as Bone-Garden Reclaimer",
    )
    text = text.replace(
        "Status: PLANNED — endemic unique xeno\n   Niche: corpse recyclers",
        "Status: SHIPPING — endemic records + XM + corpse-claim SFSE\n   Niche: corpse recyclers",
    )
    addition = f"""

----------------------------------------------------------------
SHIPPED AMBIENT PACK (Hydromeycel-compatible niches)
----------------------------------------------------------------
10. Mycohydra Strider
   Niche: mid-tier mobile predator / harasser
   EDIDs: {KW_MYCO}, {RACE_MYCO}, {NPC_MYCO}, Arc_LVLN_Mycohydra, Arc_FLST_XM_Mycohydra
   Deform (temp): HexapodA + Bearclaw POINTER
   Signature: Chemical Flicker tendrils (aim / scanner disruption)
   AI: Patrol -> Flicker -> Charge -> Retreat
   Avoids Hydromeycel mist pockets

2b. Burrowback Ironfeeder  (Root-Burrow Leviathan niche)
   Niche: large herbivore / ironback prey
   EDIDs: {KW_BURROW}, {RACE_BURROW}, {NPC_BURROW}, Arc_LVLN_Burrowback, Arc_FLST_XM_Burrowback
   Deform (temp): QuadrupedB + ShellElephant POINTER
   Signature: Ironback armor (physical tank / energy soft)
   Keywords: KW_VeilLargePrey (FEED attractor)

3b. Fog-Wisp Sporeling
   Niche: ambient hazard / swarm floater
   EDIDs: {KW_FOG}, {RACE_FOG}, {NPC_FOG}, Arc_LVLN_FogWisp, Arc_FLST_XM_FogWisp
   Deform (temp): FlyerA + Nautilus POINTER
   Signature: Spore Cloud Burst; SFSE attract to Hydromeycel mist

9b. Bone-Garden Reclaimer
   Niche: decomposer / corpse recycler
   EDIDs: {KW_BONE}, {RACE_BONE}, {NPC_BONE}, Arc_LVLN_BoneGarden, Arc_FLST_XM_BoneGarden
   Deform (temp): HexapodA + Sunflower POINTER
   Signature: Corpse Claim -> Arc_Misc_BoneGardenClaimResidue
"""
    write(path, text.rstrip() + "\n" + addition)


def write_jobs() -> None:
    specs = {
        "mycohydra": {
            "species": "Mycohydra Strider",
            "niche": "mid-tier mobile predator",
            "npc": NPC_MYCO,
            "race": RACE_MYCO,
            "flst": "Arc_FLST_XM_Mycohydra",
            "deform": {
                "skeleton": "Actors/HexapodA/CharacterAssets/skeleton.nif",
                "skin": "Actors/HexapodA/Mesh/hexapoda_bearclaw/HexapodA_Bearclaw.nif",
                "bptd": "0x002CCAAB",
            },
        },
        "burrowback": {
            "species": "Burrowback Ironfeeder",
            "niche": "large herbivore / ironback prey",
            "npc": NPC_BURROW,
            "race": RACE_BURROW,
            "flst": "Arc_FLST_XM_Burrowback",
            "deform": {
                "skeleton": "Actors/QuadrupedB/CharacterAssets/skeleton.nif",
                "skin": "Actors/QuadrupedB/Mesh/quadrupedb_shellephant/QuadrupedB_ShellElephant.nif",
                "bptd": "0x002CCAA9",
            },
        },
        "fogwisp": {
            "species": "Fog-Wisp Sporeling",
            "niche": "ambient hazard / swarm floater",
            "npc": NPC_FOG,
            "race": RACE_FOG,
            "flst": "Arc_FLST_XM_FogWisp",
            "deform": {
                "skeleton": "Actors/FlyerA/CharacterAssets/skeleton.nif",
                "skin": "Actors/FlyerA/Mesh/flyera_nautilus/FlyerA_Nautilus.nif",
                "bptd": "0x00243E10",
            },
        },
        "bonegarden": {
            "species": "Bone-Garden Reclaimer",
            "niche": "decomposer / corpse recycler",
            "npc": NPC_BONE,
            "race": RACE_BONE,
            "flst": "Arc_FLST_XM_BoneGarden",
            "deform": {
                "skeleton": "Actors/HexapodA/CharacterAssets/skeleton.nif",
                "skin": "Actors/HexapodA/Mesh/hexapoda_sunflower/HexapodA_Sunflower.nif",
                "bptd": "0x002CCAAB",
            },
        },
    }
    for job, spec in specs.items():
        folder = JOBS / job
        folder.mkdir(parents=True, exist_ok=True)
        payload = {
            "job": job,
            "species": spec["species"],
            "visual_lock": "creature drafts/veil nursery ecology.txt — endemic Veil Nursery xeno",
            "plugin": "MadScience",
            "esm": "Data/ArcaneConduit.esm",
            "habitat": "Veil Nursery / Veil Mire",
            "kind": "fauna",
            "stage": "records_xm",
            "ecology_niche": spec["niche"],
            "deform_temp": {
                "note": "vanilla deform POINTER only until unique TRELLIS art",
                **spec["deform"],
            },
            "records": {
                "race": spec["race"],
                "npc": spec["npc"],
                "flst": spec["flst"],
            },
            "next": [
                "Cursor still -> TRELLIS unique body",
                "Unique skeleton (no temp deform remap as permanent)",
                "Authored clips + signature VFX polish",
            ],
        }
        write(folder / "job.json", json.dumps(payload, indent=2) + "\n")


def patch_verify() -> None:
    path = TOOLS / "verify.py"
    text = path.read_text(encoding="utf-8", errors="replace")
    if NPC_MYCO in text:
        print("  skip verify.py")
        return
    anchor = '"Arc_NPC_HydromeycelMistCrawler",'
    if anchor not in text:
        print("  skip verify.py (anchor missing)")
        return
    text = text.replace(
        anchor,
        anchor
        + f'\n        "{NPC_MYCO}",\n'
        + f'        "{NPC_BURROW}",\n'
        + f'        "{NPC_FOG}",\n'
        + f'        "{NPC_BONE}",',
    )
    write(path, text)


def main() -> None:
    print("wiring Veil ambient xenogens...")
    patch_build()
    patch_plugin()
    patch_body_material()
    patch_config()
    for ini in INI_CANDIDATES:
        if ini.exists():
            patch_ini(ini)
    for mount in MOUNT_CANDIDATES:
        if mount.exists():
            patch_mount(mount)
    patch_ecology()
    write_jobs()
    patch_verify()
    print("done")


if __name__ == "__main__":
    main()
