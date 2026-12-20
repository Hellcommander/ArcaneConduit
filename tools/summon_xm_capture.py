"""Xeno Master support for the summoned Flux creatures: FluxSummons_XenoMaster.esm + its bind file.

Xeno Master (G231_XenoMaster.esm) catches a modded creature through two parallel FormLists:
aaXM_FL_CustomModdedCreaturesKeyWords[i] (a species keyword the creature has) and
aaXM_FL_CustomModdedCreaturesFormlists[i] (that species' list: keyword, skin ARMO, weapon / spell /
perk lists, ranged list). See ARC::XenoMaster::Inject and tools/xeno_master_lists.py.

FluxSummons.esm is rebuilt by the Codex agents outside the tree, and a small master may not master
another mod, so the species records live in this separate small master (master: Starfield.esm only):

    Arc_KW_XM_Flux<Name>      one species keyword per capturable Flux NPC
    Arc_FLST_XM_Flux<Name>    its Xeno Master list, EMPTY in the plugin
    Arc_FLST_XM_FluxEmpty     the empty list used for the weapon / spell / perk / ranged slots
    Arc_Spell_XM_FluxDebugCatch  bot-only: a fire-and-forget spell whose effect the DLL points at
                              Xeno Master's top-tier catch effect (stand-in: a vanilla dummy effect)

MadScience.dll (SummonCapture.cpp) reads SFSE/Plugins/MadScience/Binds/FluxSummons_XenoMaster.json
at data load and, when FluxSummons.esm and Xeno Master are both loaded, fills each list as
[species kw, skin, empty, empty, empty, empty], puts the species keyword on the NPC and registers
the pair with Xeno Master. The Holographic Decoy and the Scanner Drone are left out on purpose:
they are made essential while summoned (arc_summonactor.psc), so Xeno Master refuses them itself.

    python ArcaneConduit/tools/summon_xm_capture.py --plan
    python ArcaneConduit/tools/summon_xm_capture.py --stage

Writes staging (Build/Data) only; Tools/install_build.py installs. Run with AGENT_HUB_AGENT set to the
agent holding the plugin's FormID block on the hub, or the allocator steps over that block
(the debug spell must stay at object ID 0x83B: arc_summoncapture.psc reads it by that ID).
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "PluginForge"))
import sfpaths  # noqa: E402
from pforge import blank  # noqa: E402
from pforge.container import Record, Sub  # noqa: E402
from pforge.forge import Forge, new_plugin, zstr  # noqa: E402

PLUGIN = "FluxSummons_XenoMaster.esm"
SOURCE = "FluxSummons.esm"
XENO_MASTER = "G231_XenoMaster.esm"
BIND = Path("SFSE/Plugins/MadScience/Binds") / "FluxSummons_XenoMaster.json"

# Capturable Flux NPCs (EditorID suffix after Arc_NPC_Flux). Decoy and Scanner Drone stay out.
SPECIES = (
    "StoneGolem", "ClayGolem", "IronGolem", "Treant", "AnimatedConstruct", "DeathKnight",
    "SkeletonWarrior", "CrystalSkeleton", "Ghoul", "LesserDemon", "BoneGolem", "BoneSpecterGolem",
    "DreamGuardian", "ShadowWraith", "StoneWraith", "BloodThrall", "FireElemental", "SpiritGuide",
    "EchoSpirit", "FireWisp", "StormWisp", "ShadowWisp", "PrismaticWisp", "ScoutWisp",
    "EliteScoutWisp", "Familiar", "SilverWolf", "GrizzlyBear", "EmberDrake",
)
NOT_CAPTURABLE = ("HolographicDecoy", "ScannerDrone")
DEBUG_SPELL = "Arc_Spell_XM_FluxDebugCatch"
DEBUG_DONOR = "Trait_SerpentsEmbrace_Buff"   # spell, fire and forget, target actor, one dummy effect, no conditions
CATCH_EFFECT = "aaXM_CCD_CatchMAGEFFTierFinalCheat"
CATCH_MAGNITUDE = 300.0                      # what Xeno Master's own cheat-tier device carries


def check_source() -> list[str]:
    """The NPCs this plugin is meant for, read off the installed (or staged) FluxSummons.esm."""
    from pforge import Plugin
    path = sfpaths.STAGE / SOURCE
    if not path.is_file():
        path = sfpaths.DATA / SOURCE
    if not path.is_file():
        return [f"{SOURCE} not found in staging or Data"]
    have = {r.edid for r in Plugin.load(path).records() if r.sig == b"NPC_"}
    return [f"Arc_NPC_Flux{n} missing from {path.name}" for n in SPECIES + NOT_CAPTURABLE if f"Arc_NPC_Flux{n}" not in have]


def build() -> tuple[object, dict]:
    p = new_plugin(["Starfield.esm"], author="ArcaneConduit", kind="small",
                   description="Xeno Master species for the summoned Flux creatures (bound at load by MadScience.dll)")
    p.set_hedr(next_id=0x800)   # object IDs from 0x800, the block claimed on the agent hub (800-8FF)
    f = Forge(p, plugin_name=PLUGIN)

    def flst(edid: str) -> Record:
        rec = Record(b"FLST", f.alloc(), flags=0, version=f.version(), subs=[Sub(b"EDID", zstr(edid))])
        f.add(rec)
        return rec

    empty = flst("Arc_FLST_XM_FluxEmpty")
    rows = []
    for name in SPECIES:
        kw = blank.keyword(f, f"Arc_KW_XM_Flux{name}")
        lst = flst(f"Arc_FLST_XM_Flux{name}")
        rows.append({"npc": f"Arc_NPC_Flux{name}", "keyword": kw.edid, "list": lst.edid})

    spell = f.new("SPEL", DEBUG_SPELL, like=DEBUG_DONOR, name="Flux Capture (test)")
    efit = bytearray(spell.get(b"EFIT"))
    struct.pack_into("<ffi", efit, 0, CATCH_MAGNITUDE, 0.0, 0)
    spell.set(b"EFIT", bytes(efit))
    # Xeno Master's catch effect is fire-and-forget / Contact (MGEF DATA +100 = 1, +101 = 1); a spell
    # whose delivery differs from its effect's does not apply it, so the donor's target actor (3) becomes 1.
    spit = bytearray(spell.get(b"SPIT"))
    spit[14] = 1
    spell.set(b"SPIT", bytes(spit))
    if spell.get(b"KWDA") is not None:
        spell.edit()[:] = [s for s in spell.subs if s.tag not in (b"KSIZ", b"KWDA")]

    doc = {
        "plugin": PLUGIN,
        "requires": [SOURCE, XENO_MASTER],
        "note": "Read by MadScience.dll SummonCapture.cpp; AlchemyBind ignores these keys.",
        "xenomaster": {
            "empty": empty.edid,
            "species": rows,
            "not_capturable": [f"Arc_NPC_Flux{n}" for n in NOT_CAPTURABLE],
            "debug_catch": {"spell": DEBUG_SPELL, "effect": CATCH_EFFECT},
        },
    }
    return p, doc


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    problems = check_source()
    for line in problems:
        print("source:", line)
    p, doc = build()
    recs = list(p.records())
    print(f"{PLUGIN}: {len(recs)} records ({len(doc['xenomaster']['species'])} species)")
    for r in recs:
        print(f"  {r.formid:08X} {r.sig.decode()} {r.edid}")
    if not args.stage:
        return 1 if problems else 0
    if problems:
        print("not staged: fix the source problems first", file=sys.stderr)
        return 1

    dest = p.save(sfpaths.STAGE / PLUGIN)
    bind = sfpaths.STAGE / BIND
    bind.parent.mkdir(parents=True, exist_ok=True)
    bind.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
    from pforge.validate import validate  # noqa: E402
    errors, warnings = validate(dest)
    print(f"staged {dest}\nstaged {bind}")
    for i in (errors + warnings)[:20]:
        print("  validate:", i)
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
