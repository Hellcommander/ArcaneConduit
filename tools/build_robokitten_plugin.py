"""ArcaneConduit_RoboKitten.esm: the Robo-Kitten companion (small master).

Design: ArcaneConduit/docs/ROBO_KITTEN.md. Like every companion plugin it has
Starfield.esm as its only master. Step 1 holds only the creature: keyword,
race, skin, combat style and NPC. Follower AI, the dock and repair come later.

The record factories write less than a working creature needs, so the race,
skin ARMA and NPC are grafted onto the Rat Swarm records of the installed
ArcaneConduit.esm (same method as inject_thornquill_rat.py). Those donors only
point at their own plugin through subrecords this plugin replaces (WNAM, KWDA,
RNAM, ZNAM), so nothing in the result refers to ArcaneConduit.esm.

    python build_robokitten_plugin.py --plan
    python build_robokitten_plugin.py --stage

Writes Build/Data/ArcaneConduit_RoboKitten.esm only. A re-run keeps the IDs of
records already in the staged file. Then (game closed):

    python robokitten_assets.py                      # meshes, clips, textures, material -> Build/Data
    python install_build.py --only ... --apply       # loose files the next step reads from Data
    python anim_textdata.py --stage --source <staged esm> --archive "ArcaneConduit_RoboKitten - Main.ba2" --no-models
    python pack_textures.py --stage --archive "ArcaneConduit_RoboKitten - Textures.ba2" --root RoboKitten
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
import patch_record as pr  # noqa: E402
from inject_thornquill_rat import graft  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfform import ALCH_MEDICINE, ARMA_IS_SKIN, KYWD_NONE, Form, alch, arma, armo, creature, csty, kywd, race  # noqa: E402
from sfplugin import build_tes4, validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit_RoboKitten.esm"
DONOR_PLUGIN = "ArcaneConduit.esm"
MASTERS = ["Starfield.esm"]
FIRST_OBJECT_ID = 0x800

ACTOR = "RoboKitten"
SKELETON = rf"Actors\{ACTOR}\CharacterAssets\skeleton.nif"
SKIN_NIF = rf"Actors\{ACTOR}\Mesh\{ACTOR}_Body\{ACTOR}_Body.nif"
ANIMS = rf"Actors\{ACTOR}\Animations"
GRAPH = rf"AnimTextData\Tables\Graphs\{ACTOR}_Root.agx"
# Pointer only: hit locations, not deform bone names (same as the Rat Swarm).
QUADRUPED_B_BPTD = 0x002CCAA9
# The body is authored 0.34 m snout to rump (the rat rig's paint radii are tuned
# for that). In game 2.8 is a tiny cat, about boot-top high like the rat. The user
# first picked bobcat size, then on seeing it (2026-12-07) kept it tiny: "useful
# for stealth missions". 5.6 would be the knee-high bobcat.
# 2026-12-10: the size is now baked into the rig, skeleton, mesh and clips (kitten_size.py,
# kitten_gaits.WORLD_SCALE = 2.8) and the actor stays at scale 1. With a height here the engine scaled the clips'
# root travel but not always the body (a freshly placed kitten drew at 1.0), so paws slid. Keep this at 1.0.
HEIGHT = 1.0

# Fast for its size, light on direct damage (user, 2026-12-07: "it should move relatively fast for
# its size; this sort of companion isn't meant to be a big direct damage dealer"). The race came
# from the Rat Swarm with no SpeedMult entry (default 100); the first in-game run walked ~0.13 m/s.
SPEED_MULT = 300.0                  # SpeedMult actor value on the race (PRPS), percent
ATTACK_DAMAGE = (0.5, 0.4)          # ATKD damage multipliers: paw swipe, tail stab (were 1.0, 0.8)
# The race's attacks on the QuadrupedC graph (2026-12-07), one per kitten motion (ArcaneConduit/tools/kitten_quadc.py
# CLIPS): event -> damage multiplier. Claw = attack_b, Claw02 = the paw swipe, Tail01 = tail stab, Bite01 = bite,
# Power01 = pounce.
KITTEN_ATTACKS = {"MeleeAttack_Claw01": 0.5, "MeleeAttack_Claw02": 0.5, "MeleeAttack_Tail01": 0.4,
                  "MeleeAttack_Bite01": 0.45, "MeleeAttackPower01": 0.6}
AV_SPEEDMULT = 0x000002DA           # Starfield.esm AVIF SpeedMult

KW_EDID = "KW_RoboKittenSpecies"
ARMA_EDID = "Arc_ARMA_RoboKittenBody"
SKIN_EDID = "Arc_ARMO_Skin_RoboKitten"
RACE_EDID = "Arc_Race_RoboKitten"
CSTY_EDID = "Arc_CSTY_RoboKitten"
NPC_EDID = "Arc_NPC_RoboKitten"
REMOTE_EDID = "Arc_Alch_KittenRemote"
MENU_EDID = "Arc_MESG_KittenRemote"
DOCK_EDID = "Arc_Acti_KittenDock"
DOCK_MENU_EDID = "Arc_MESG_KittenDock"
DOCK_COBJ_EDID = "co_Arc_Outpost_KittenDock"
UPGRADE_MENU_EDID = "Arc_MESG_KittenUpgrade"
# Part marks (1-4) as actor values: on a kitten = its parts; on the player = the packed kitten's parts.
MARK_SLOTS = ("Plating", "Blades", "Servos", "Optics", "Core")
MARK_EDIDS = tuple(f"Arc_AV_KittenMk{slot}" for slot in MARK_SLOTS)
# Packed kitten (user, 2026-12-07: "since it is small, option to pack it into an inventory object that serializes the
# upgrades and companion so you could bring it through the Unity"). Using it deploys the kitten (MadScience.dll sees
# the use, like the remote); the DLL also keeps it in a file so it comes back after the Unity.
PACKED_EDID = "Arc_Alch_PackedKitten"
PACKED_MODEL = r"Actors\RoboKitten\Props\PackedKitten.nif"
PACKED_GRAPH = r"AnimTextData\Tables\Graphs\SimpleIdleLoop01.agx"
PACKED_RIG = r"Actors\RoboKitten\CharacterAssets\skeleton.rig"
PACKED_CLIPS = r"Actors\RoboKitten\PackedSleep\Animations"
PACKED_BOUNDS = (-0.104005, -0.085006, -0.003000, 0.103995, 0.195539, 0.215699)
# Stealth-mission goals (user, 2026-12-07: "stealth missions"): counters on the player, read and paid out by
# arc_robokitten.MissionProgress / ShowMissionLog. Order = the DLL's MissionGoal enum.
GOAL_NAMES = ("GhostRun", "SilentPaws", "LightPaws")
GOAL_EDIDS = tuple(f"Arc_AV_KittenGoal{g}" for g in GOAL_NAMES)
# Growth and bond (user, 2026-12-07, SIKU comparison: "levels 1-20 from foes, new worlds and assignments", "loyalty and
# mood; pet your companion once a day"). On the kitten: experience, the level whose bonuses are applied, bond 0-100,
# and the game day it was last petted. Read and paid out by arc_robokitten AddXP / Pet / ShowStatus.
# Journal counters (SIKU "journals that track your life together"): kills, worlds, missions, finds, and the game day
# it was befriended (Since). Appended after LastPet so the earlier IDs keep their places.
GROWTH_NAMES = ("XP", "Level", "Bond", "LastPet", "Kills", "Worlds", "Missions", "Finds", "Since")
GROWTH_EDIDS = tuple(f"Arc_AV_Kitten{g}" for g in GROWTH_NAMES)
# The NPC gets its conditioned Follow package directly. Its default list holds the
# idle fallback used while the kitten is waiting or another behavior owns movement.
PACKAGES_EDID = "Arc_FLST_RoboKittenPackages"
FOLLOW_PACK_DONOR = 0x000301C5   # DefaultMaster_FollowPackage
FOLLOW_PACK_EDID = "Arc_Pack_KittenFollowPlayer"
HOLD_AV_EDID = "Arc_AV_KittenFollowOn"
# Ground movement (2026-12-07): the Rat Swarm race has no WKMV (walk movement type), so the engine could not walk the
# kitten at all (0.00 m per 1.5 s in QASmoke). Its own type (user: "can you add its own custom walking type"):
# a clone of vanilla CreatureStrafing_Default_MT (the Thornquill Rat's) with every linear speed x MOVT_SPEED_SCALE
# (2.0 / 3.5 / 5.5 / 7.5 m/s -> ~2.3 / 4.0 / 6.3 / 8.6: fast for its size, keeps up with a running player);
# turn rates (pi/2, pi) unchanged. The race's SpeedMult goes back to 100 (300 only made up for the glide).
MOVT_EDID = "Arc_MOVT_RoboKitten"
MOVT_DONOR = 0x002CE281          # Starfield.esm CreatureStrafing_Default_MT
MOVT_SPEED_SCALE = 1.15
MOVT_LINEAR = (2.0, 3.5, 5.5, 7.5)
RACE_SPEED_MULT = 100.0
# FollowerState (Starfield.esm AVIF 0x344; SQ_Followers: 1 follow, 2 wait, 4 home). 8 = self-managed: FollowerFixes.dll
# skips it (the kitten brain has its own catch-up). On the race's properties so every kitten starts with it.
AV_FOLLOWER_STATE = 0x00000344
FOLLOWER_SELF_MANAGED = 8.0
# Silent (2026-12-07, user: "speaking like a pirate", "whistling"): the race kept the Rat Swarm's VTCK voice types,
# GenericMaleRough / GenericFemaleRough (0x2D / 0x2E): human pirate barks and whistles. Its own sounds are the brain's
# (Data/Sound/ArcaneConduit/robokitten_*). Same as the Thornquill Rat: _NPC_NoLines for both.
VOICE_NO_LINES = 0x0007C61A
# Creature combat / pathing data the Rat Swarm race never had (2026-12-07 comparison with the Thornquill Rat, whose walk
# animates): UNWP UnarmedQuadrupedC_Base, ATKW / QNAM creature equip slots (claw, mouth, tail...), ENAM AAPD_QuadrupedC
# (pathing animation data), SPLO creature hit ability, NAM4 material, WED0/WED1, ZNAM bone names. All vanilla
# Starfield.esm forms; copied from the Thornquill Rat's race in the subrecord order it has them.
QUAD_TAGS = (b"SPLO", b"ATKW", b"ENAM", b"NAM4", b"WED0", b"WED1", b"QNAM", b"ZNAM", b"UNWP")
QUAD_DONOR_RACE = "Arc_Race_ThornquillRat"
NEW_EDIDS = (KW_EDID, ARMA_EDID, SKIN_EDID, RACE_EDID, CSTY_EDID, NPC_EDID, REMOTE_EDID, MENU_EDID,
             DOCK_EDID, DOCK_MENU_EDID, DOCK_COBJ_EDID, UPGRADE_MENU_EDID) + MARK_EDIDS + (PACKED_EDID,) + GOAL_EDIDS + (PACKAGES_EDID, MOVT_EDID) + GROWTH_EDIDS + (HOLD_AV_EDID, FOLLOW_PACK_EDID)

# The Kitten Dock (user, 2026-12-07: "build the dock"). An outpost build-menu object (Crafting category, like
# the Industrial Workbench, co_Outpost_Crafting_WorkbenchIndustrialStation 0x2E2F2C, whose COBJ layout this copies)
# that places a small robot pod with the Papyrus script arc_kittendock. Activating it: assemble a kitten (Caelumite
# core, Titanium + Vanadium frame, Aluminum, Zero Wire, Isocentered Magnet), repair it (Titanium), recall it.
# Outpost recipes take resources (IRES), not items: the dock costs Aluminum + Iron like the vanilla benches.
DOCK_MODEL = r"Actors\RoboKitten\Dock\KittenDock.nif"   # the charging pod (kitten_dock_assets.py); was RobotPodSmall_01
OUTPOST_CATEGORY_CRAFTING = 0x002CFDE6      # KYWD OutpostCategoryCrafting
RES_ALUMINUM = 0x000057D6                   # IRES ResInorgCommonAluminum
RES_IRON = 0x000057C7                       # IRES ResInorgCommonIron
DOCK_COST = ((RES_ALUMINUM, 6), (RES_IRON, 4))
# Pick-up / put-down sound hashes, copied from the Industrial Workbench recipe.
DOCK_PUSH = bytes.fromhex("8d4ac36fd724813cb0485c52818b5795") + bytes(24)
DOCK_PDSH = bytes.fromhex("13431efeb4396ba1ecfd52002e4d4e83") + bytes(24)
DOCK_SCRIPT = "arc_kittendock"
# Button order = arc_kittendock.psc OnActivate.
DOCK_BUTTONS = ("Assemble a Robo-Kitten", "Repair my kitten", "Recall my kitten", "Upgrade parts",
                "Pack it for travel", "Leave")
# Upgradable parts (user, 2026-12-07: "so it can scale through the game, upgradable components like a Fallout 4
# robot"). Order = arc_kittendock.psc UpgradeSlot. Each part goes Mk I (built) -> Mk IV; costs and gates there.
UPGRADE_BUTTONS = ("Plating", "Blades", "Servos", "Optics", "Core", "Back")
UPGRADE_DESC = " ".join((
    "Mk II needs level 10; Mk III level 25 and the Robotics skill; Mk IV level 40 and the Robotics skill.",
    "Plating: +45 health, +15 physical and +10 energy resist per mark.",
    "Blades (claws and tail): +4 claw and tail damage per mark.",
    "Servos: +20% speed per mark.",
    "Optics: +2 perception per mark (spots foes sooner).",
    "Core (Caelumite): faster self-repair and +10 EM resist per mark."))

# The Kitten Remote (user, 2026-12-07: "silently command them via a remote item; thematic, and works
# better for stealth which it is optimized for"). An aid item so it can sit on a favourites hotkey;
# MadScience.dll (ARC::RoboKitten) sees it used, gives it back and shows MENU_EDID through
# arc_robokitten.ShowRemote. Its effect is the vanilla RestoreHealthGeneric at magnitude 0 (a no-op),
# so nothing new has to be guessed about MGEF archetypes.
RESTORE_HEALTH_GENERIC = 0x00023735     # Starfield.esm MGEF
# Button order is the DLL's Command mapping (RoboKitten.cpp kRemoteButtons): keep them in step.
REMOTE_BUTTONS = ("Follow", "Hold here", "Attack my target", "Distract my target", "Come back now",
                  "Stay hidden", "Cancel")
DONORS = {RACE_EDID: "Arc_Race_RatSwarm", ARMA_EDID: "Arc_ARMA_RatSwarmBody", NPC_EDID: "Arc_NPC_RatSwarm"}


def factory_records() -> list:
    n = [0x0101C000]

    def next_id() -> int:
        n[0] += 1
        return n[0]

    recs = []

    def add(r):
        recs.append(r)
        return r

    kw = add(kywd(KW_EDID, next_id(), type=KYWD_NONE, full="Robo-Kitten",
                  notes="Buildable robot kitten companion. Own RoboKitten skeleton / AnimGraph.",
                  color=(200, 30, 30, 0)))
    race_id = next_id()
    arma_rec = add(arma(ARMA_EDID, next_id(), race=race_id, model=SKIN_NIF, flags=ARMA_IS_SKIN))
    skin = add(armo(SKIN_EDID, next_id(), race=race_id, full="Robo-Kitten Plating", addons=[(0, arma_rec.form_id)]))
    race_rec = add(race(
        RACE_EDID, race_id,
        full="Robo-Kitten",
        desc="Chrome-plated robot kitten with red optics and a bladed tail.",
        skeleton=SKELETON, animations=ANIMS, anim_graph=GRAPH,
        skin=skin.form_id, body_part_data=QUADRUPED_B_BPTD,
        keywords=[kw.form_id],
        male_height=1.0, female_height=1.0,
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 1.0, "hit_cone": 50.0},
            {"event": "MeleeAttack01", "damage_mult": 0.8, "hit_cone": 55.0},
        ],
    ))
    style = add(csty(CSTY_EDID, next_id(), general={"offensive": 1.4, "score_ranged": 0.05, "score_melee": 1.5}))
    add(creature(
        NPC_EDID, next_id(), race=race_rec.form_id, full="Robo-Kitten",
        level=10, calc_min=6, calc_max=60, xp_offset=0, health=120, action_points=80,
        height=HEIGHT, aggression=1, confidence=4, energy=80,
        keywords=[kw.form_id], combat_style=style.form_id, respawn=False,
    ))
    add(alch(REMOTE_EDID, next_id(), full="Kitten Remote",
             desc="Silent command link to your Robo-Kitten. Use it to give orders without a sound.",
             effect=RESTORE_HEALTH_GENERIC, magnitude=0.0, duration=0, value=250, weight=0.1, flags=ALCH_MEDICINE))
    menu = Form("MESG", next_id(), edid=MENU_EDID)
    menu.string("DESC", "Silent link to your Robo-Kitten.")
    menu.string("FULL", "Kitten Remote")
    menu.u32("INAM", 0)
    menu.u32("DNAM", 1)            # message box
    menu.u32("BNAM", 0xFFFFFFFF)   # as 1148 of 1149 vanilla MESG
    for label in REMOTE_BUTTONS:
        menu.string("ITXT", label)
    add(menu.build())

    # --- Kitten Dock ---
    from build import build_vmad
    dock = Form("ACTI", next_id(), edid=DOCK_EDID)
    dock.add("VMAD", build_vmad(DOCK_SCRIPT, []))
    dock.bounds()
    dock.odty()
    dock.string("FULL", "Kitten Dock")
    dock.model(DOCK_MODEL)
    dock.rgba("PNAM", 204, 76, 51, 0)
    dock.u16("FNAM", 0)
    dock.u16("JNAM", 0x0168)
    dock_rec = add(dock.build())
    dmenu = Form("MESG", next_id(), edid=DOCK_MENU_EDID)
    dmenu.string("DESC", "Assemble: 3 Caelumite (core), 4 Titanium + 2 Vanadium (frame), 6 Aluminum, 2 Zero Wire, "
                         "1 Isocentered Magnet. Repair: Titanium, more the worse the damage (4 to reboot a wreck).")
    dmenu.string("FULL", "Kitten Dock")
    dmenu.u32("INAM", 0)
    dmenu.u32("DNAM", 1)
    dmenu.u32("BNAM", 0xFFFFFFFF)
    for label in DOCK_BUTTONS:
        dmenu.string("ITXT", label)
    add(dmenu.build())
    import struct as _st
    co = Form("COBJ", next_id(), edid=DOCK_COBJ_EDID)
    co.string("DESC", "Charging pod that assembles, repairs and recalls a Robo-Kitten companion.")
    co.formid("BNAM", OUTPOST_CATEGORY_CRAFTING)
    co.add("FVPA", b"".join(_st.pack("<III", fid, qty, 0) for fid, qty in DOCK_COST))
    co.formid("CNAM", dock_rec.form_id)
    co.u16("NNAM", 1)
    co.f32("SNAM", 1.25)
    co.u8("TNAM", 0)
    co.add("PUSH", DOCK_PUSH)
    co.add("PDSH", DOCK_PDSH)
    co.u8("LRNM", 3)
    co.u32("DATA", 0)
    co.formid("FNAM", OUTPOST_CATEGORY_CRAFTING)
    co.add("RECF", bytes(8))
    add(co.build())
    up = Form("MESG", next_id(), edid=UPGRADE_MENU_EDID)
    up.string("DESC", UPGRADE_DESC)
    up.string("FULL", "Kitten Dock: upgrade parts")
    up.u32("INAM", 0)
    up.u32("DNAM", 1)
    up.u32("BNAM", 0xFFFFFFFF)
    for label in UPGRADE_BUTTONS:
        up.string("ITXT", label)
    add(up.build())
    from sfform import avif
    for edid, slot in zip(MARK_EDIDS, MARK_SLOTS):
        add(avif(edid, next_id(), full=f"Robo-Kitten {slot} mark"))
    # Animated inventory model (ChatGPT, 2026-12-10; merged by kitten_packed_merge.py): the open travel shell with
    # the skinned kitten inside, and an animation graph component laid out like the vanilla powered desk fan's
    # (Exotic_DeskFan01On): vanilla SimpleIdleLoop01 graph, the kitten's rig, a clip folder holding Idle.af (the nap,
    # frames 65-305, looped). The component sits ahead of FULL; the bounds are the model's.
    packed = alch(PACKED_EDID, next_id(), full="Packed Robo-Kitten", model=PACKED_MODEL,
                  desc="Your Robo-Kitten folded into its travel shell, parts and upgrades included. Use it to deploy.",
                  effect=RESTORE_HEALTH_GENERIC, magnitude=0.0, duration=0, value=0, weight=1.5, flags=ALCH_MEDICINE)
    component = b"".join(pr._sub(tag, value.encode("latin1") + b"\0") for tag, value in (
        (b"BFCB", "BGSAnimationGraph_Component"), (b"ANAM", PACKED_GRAPH), (b"BNAM", PACKED_RIG),
        (b"CNAM", PACKED_CLIPS))) + pr._sub(b"BFCE", b"")
    # PluginForge's gate refuses the component: no ALCH of the game or of an installed mod has one (the fan is a
    # MISC, the only one of 26 game files with it), so whether the game plays a graph on an ingestible is unproven.
    # Until it is seen working in game the builder leaves it out unless KITTEN_PACKED_ANIMATED=1; without it the
    # model still shows the kitten asleep in the shell (its bones are posed in the NIF), just not breathing.
    import os as _os
    animated = _os.environ.get("KITTEN_PACKED_ANIMATED") == "1"
    packed.payload = b"".join(
        pr._sub(tag, _st.pack("<6f", *PACKED_BOUNDS)) if tag == b"OBND"
        else (component if tag == b"FULL" and animated else b"") + packed.payload[start:end]
        for tag, start, end in pr._subs(packed.payload))
    add(packed)
    for edid, goal in zip(GOAL_EDIDS, GOAL_NAMES):
        add(avif(edid, next_id(), full=f"Robo-Kitten goal {goal}"))
    from sfform import flst
    add(flst(PACKAGES_EDID, next_id(), 0x0004FB2B))
    add(movement_type(next_id()))
    for edid, g in zip(GROWTH_EDIDS, GROWTH_NAMES):
        add(avif(edid, next_id(), full=f"Robo-Kitten {g}"))
    # Appended last so every earlier form ID keeps its place.
    hold = add(avif(HOLD_AV_EDID, next_id(), full="Robo-Kitten follow on"))
    add(follow_package(next_id(), hold.form_id))
    return recs


def follow_package(form_id: int, hold_av: int):
    """Configure the vanilla Follow template with player targets and the kitten follow condition."""
    import struct
    from sfplugin import iter_records
    donor = next(r for r in iter_records(sfpaths.DATA / "Starfield.esm", {b"PACK"}) if r.form_id == FOLLOW_PACK_DONOR)
    # CTDA (32 bytes): op 0 (==, AND), value 1.0, function 14 GetValue, param1 the AV, param2 0, run on 0 (subject),
    # reference 0, param3 -1. Layout as in vanilla PACK conditions (e.g. LC180_Minibot_FollowPlayerPKG).
    ctda = struct.pack("<I f H H I I I I i", 0, 1.0, 14, 0, hold_av, 0, 0, 0, -1)
    f = Form("PACK", form_id, edid=FOLLOW_PACK_EDID)
    distances = iter((1.0, 2.0, 8.0))
    for sub in donor.subs:
        if sub.tag == b"EDID":
            continue
        data = bytes(sub.data)
        if sub.tag == b"PTDA":
            data = struct.pack("<III", 0, 0x14, 0)  # reference target: player
        elif sub.tag == b"CNAM":
            data = struct.pack("<f", next(distances))
        f.add(sub.tag, data)
        if sub.tag == b"PSDT":
            f.add("CTDA", ctda)
    return f.build()


def ground_controller(data):
    """Select the standard walking controller used by the reference cat."""
    import struct
    out = bytearray(data)
    flags = struct.unpack_from("<Q", out, 32)[0]
    struct.pack_into("<Q", out, 32, flags & ~(1 << 52))
    return bytes(out)


def install_native_follow(doc):
    """Assign the conditioned follow package directly to the NPC, ahead of its default list."""
    from copy import deepcopy
    import struct
    live = doc.by_edid()
    npc, pack = live[NPC_EDID], live[FOLLOW_PACK_EDID]
    template = follow_package(pack.form_id, live[HOLD_AV_EDID].form_id)
    pack.subs[:] = deepcopy(template.subs)
    pack.sync()
    ref = struct.pack("<I", pack.form_id)
    defaults = live[PACKAGES_EDID]
    defaults.subs[:] = [s for s in defaults.subs if not (s.tag == b"LNAM" and s.data == ref)]
    defaults.sync()
    npc.subs[:] = [s for s in npc.subs if not (s.tag == b"PKID" and s.data == ref)]
    ai = next(i for i, s in enumerate(npc.subs) if s.tag == b"AIDT")
    npc.subs.insert(ai + 1, type(npc.subs[ai])(b"PKID", ref))
    npc.sync()


def movement_type(form_id: int):
    """The kitten's own walking type: CreatureStrafing_Default_MT's subrecords, linear speeds scaled."""
    import struct
    from sfplugin import iter_records
    donor = next(r for r in iter_records(sfpaths.DATA / "Starfield.esm", {b"MOVT"}) if r.form_id == MOVT_DONOR)
    f = Form("MOVT", form_id, edid=MOVT_EDID)
    for sub in donor.subs:
        data = bytes(sub.data)
        if sub.tag == b"EDID":
            continue
        if sub.tag == b"MNAM":
            data = data   # keep "CreatureStrafingDefault": creature locomotion may key on the type's name
        if sub.tag == b"SPED":
            out = bytearray(data)
            for i in range(0, len(out) - 3, 4):
                v = struct.unpack_from("<f", out, i)[0]
                if any(abs(v - x) < 1e-4 for x in MOVT_LINEAR):
                    struct.pack_into("<f", out, i, v * MOVT_SPEED_SCALE)
            data = bytes(out)
        f.add(sub.tag.decode(), data)
    return f.build()


def empty_plugin(path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(build_tes4(masters=MASTERS, record_count=0, next_object_id=FIRST_OBJECT_ID,
                                description="Robo-Kitten companion (small master)", is_esm=True, small=True))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--donor", type=Path, default=sfpaths.DATA / DONOR_PLUGIN, help="plugin with the Rat Swarm templates")
    ap.add_argument("--out", type=Path, default=sfpaths.STAGE / PLUGIN)
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    donor = PluginDocument.load(args.donor).by_edid()
    absent = [d for d in DONORS.values() if d not in donor]
    if absent:
        print(f"{args.donor}: needs {absent} as templates", file=sys.stderr)
        return 1

    have = PluginDocument.load(args.out).by_edid() if args.out.is_file() else {}
    missing = [e for e in NEW_EDIDS if e not in have]
    print(f"{args.out}: " + (f"{len(have)} EditorIDs" if have else "not staged yet"))
    print("to add: " + (", ".join(missing) or "nothing (already present)"))
    if not args.stage:
        return 0

    if not args.out.is_file():
        empty_plugin(args.out)
    doc = PluginDocument.load(args.out)
    recs = {r.editor_id: r for r in factory_records()}
    # SGNM/SAPT/SRAF are the donor's own graph links; anim_textdata.py writes ours.
    graft(recs[RACE_EDID], donor[DONORS[RACE_EDID]],
          keep=(b"EDID", b"FULL", b"DESC", b"WNAM", b"KSIZ", b"KWDA", b"ANAM", b"NAM5", b"NAM6", b"DNAM", b"ATKD", b"ATKE"),
          drop=(b"SGNM", b"SAPT", b"SRAF"))
    graft(recs[ARMA_EDID], donor[DONORS[ARMA_EDID]], keep=(b"EDID", b"RNAM", b"MOD2"))
    graft(recs[NPC_EDID], donor[DONORS[NPC_EDID]],
          keep=(b"EDID", b"ACBS", b"RNAM", b"AIDT", b"KSIZ", b"KWDA", b"FULL", b"DNAM", b"ZNAM", b"NAM5", b"NAM6", b"NAM4", b"MWGT"),
          drop=(b"ECOR", b"DPLT"))

    # PRPS: 12-byte entries (actor value FormID, float value, 0). Add / set SpeedMult.
    import struct
    race_rec = recs[RACE_EDID]
    for sub in race_rec.subs:
        if sub.tag == b"PRPS":
            data = bytearray(sub.data)
            for i in range(0, len(data), 12):
                if struct.unpack_from("<I", data, i)[0] == AV_SPEEDMULT:
                    struct.pack_into("<f", data, i + 4, SPEED_MULT)
                    break
            else:
                data += struct.pack("<IfI", AV_SPEEDMULT, SPEED_MULT, 0)
            sub.data = bytes(data)
    atkd = [sub for sub in race_rec.subs if sub.tag == b"ATKD"]
    for sub, mult in zip(atkd, ATTACK_DAMAGE):
        data = bytearray(sub.data)
        struct.pack_into("<f", data, 0, mult)    # first float: damage multiplier
        sub.data = bytes(data)
    race_rec.sync()

    added, _refs = inject_factory_records(doc, [r for e, r in recs.items() if e in missing])
    install_native_follow(doc)
    dest = doc.save(args.out)

    import struct as _st
    pkg = PluginDocument.load(dest).by_edid().get(PACKAGES_EDID)
    pkg_ref = (0xFE000000 | (pkg.form_id & 0xFFF)) if pkg else None   # in-file FormID of an own record in this small master (FE000xxx)
    movt = PluginDocument.load(dest).by_edid().get(MOVT_EDID)
    # The Thornquill Rat race's QUAD subrecords, raw, with the tags of the subrecords before each (for placement).
    quad_subs, quad_prev = [], []
    from sfplugin import iter_records as _iter
    rat = next((r for r in _iter(args.donor, {b"RACE"})
                if r.sub(b"EDID") is not None and bytes(r.sub(b"EDID")).rstrip(b"\0").decode("latin1") == QUAD_DONOR_RACE), None)
    if rat is not None:
        seen = []
        for sub in rat.subs:
            raw = sub.tag + _st.pack("<H", len(bytes(sub.data))) + bytes(sub.data)
            if sub.tag in QUAD_TAGS:
                quad_subs.append((sub.tag, raw))
                quad_prev.append([t for t in seen if t not in QUAD_TAGS])
            seen.append(sub.tag)
    movt_ref = (0xFE000000 | (movt.form_id & 0xFFF)) if movt else None
    # The rat's attack list, raw (ATKD, ATKE, ATKW per attack): the QuadrupedC graph's attack events.
    rat_attacks: list[list[bytes]] = []
    if rat is not None:
        for sub in rat.subs:
            raw = sub.tag + _st.pack("<H", len(bytes(sub.data))) + bytes(sub.data)
            if sub.tag == b"ATKD":
                rat_attacks.append([raw])
            elif sub.tag in (b"ATKE", b"ATKW") and rat_attacks:
                rat_attacks[-1].append(raw)

    def ai(sig: bytes, _fid: int, body: bytes):
        if sig == b"MOVT":
            subs = pr._subs(body)
            if not any(t == b"EDID" and body[s + 6:e].startswith(MOVT_EDID.encode()) for t, s, e in subs):
                return None
            for t, s0, e0 in subs:
                if t == b"MNAM" and body[s0 + 6:e0] != b"CreatureStrafingDefault\0":
                    name = b"CreatureStrafingDefault\0"
                    return body[:s0] + b"MNAM" + _st.pack("<H", len(name)) + name + body[e0:], ["MNAM -> CreatureStrafingDefault"]
            return None
        if sig == b"RACE":
            redid = next((body[s + 6:e].split(b"\0", 1)[0] for t, s, e in pr._subs(body) if t == b"EDID"), b"")
            subs = pr._subs(body)
            if redid != RACE_EDID.encode() or not movt_ref:
                return None
            out = bytearray(body)
            notes = []
            for t, s0, e0 in pr._subs(bytes(out)):
                if t == b"DAT2":
                    out[s0 + 6:e0] = ground_controller(out[s0 + 6:e0])
                if t == b"WKMV":
                    _st.pack_into("<I", out, s0 + 6, movt_ref)
                    notes.append(f"WKMV -> {MOVT_EDID}")
                if t == b"PRPS":
                    for i in range(s0 + 6, e0 - 11, 12):
                        if _st.unpack_from("<I", out, i)[0] == AV_SPEEDMULT:
                            _st.pack_into("<f", out, i + 4, RACE_SPEED_MULT)
                            notes.append(f"SpeedMult {RACE_SPEED_MULT:.0f}")
            for t, s0, e0 in pr._subs(bytes(out)):   # own pass: the insert moves every later offset
                if t == b"PRPS" and not any(_st.unpack_from("<I", out, i)[0] == AV_FOLLOWER_STATE for i in range(s0 + 6, e0 - 11, 12)):
                    out[e0:e0] = _st.pack("<IfI", AV_FOLLOWER_STATE, FOLLOWER_SELF_MANAGED, 0)
                    _st.pack_into("<H", out, s0 + 4, _st.unpack_from("<H", out, s0 + 4)[0] + 12)
                    notes.append("PRPS + FollowerState 8 (self-managed)")
                    break
            for t, s0, e0 in pr._subs(bytes(out)):
                if t == b"VTCK":
                    for i in range(s0 + 6, e0 - 3, 4):
                        _st.pack_into("<I", out, i, VOICE_NO_LINES)
                    notes.append("VTCK -> _NPC_NoLines")
            if quad_subs and not any(t == b"UNWP" for t, _s, _e in pr._subs(bytes(out))):
                # Structural placement (the Thornquill Rat's record is the reference):
                #   SPLO after DESC; one ATKW after each ATKE (bite -> CreatureMouth, else CreatureClaw);
                #   ENAM before NAM3; NAM4 WED0 WED1 after NAM3; the QNAM/ZNAM run + UNWP after VNAM.
                mine = [(t, bytes(out[s0:e0])) for t, s0, e0 in pr._subs(bytes(out))]
                raw = {t: [blob for qt, blob in quad_subs if qt == t] for t in QUAD_TAGS}
                slot_block = [blob for qt, blob in quad_subs if qt in (b"QNAM", b"ZNAM", b"UNWP")]
                def sub(tag, data):
                    return tag + _st.pack("<H", len(data)) + data
                result = []
                atkd = [blob for t, blob in mine if t == b"ATKD"]
                atke = [blob for t, blob in mine if t == b"ATKE"]
                attacks_done = False
                for t, blob in mine:
                    if t in (b"ATKD", b"ATKE"):
                        # One attack = ATKD, ATKE, ATKW (the Rat Swarm graft left ATKD ATKD ATKE ATKE).
                        if not attacks_done:
                            attacks_done = True
                            for d_blob, e_blob in zip(atkd, atke):
                                slot = 0x002D01C9 if b"Bite" in e_blob else 0x0029EAEB   # CreatureMouth / CreatureClaw
                                result += [(b"ATKD", d_blob), (b"ATKE", e_blob), (b"ATKW", sub(b"ATKW", _st.pack("<I", slot)))]
                        continue
                    if t == b"NAM3":
                        result += [(b"ENAM", x) for x in raw[b"ENAM"]]
                    result.append((t, blob))
                    if t == b"DESC":
                        result += [(b"SPLO", x) for x in raw[b"SPLO"]]
                    elif t == b"NAM3":
                        result += [(tt, x) for tt in (b"NAM4", b"WED0", b"WED1") for x in raw[tt]]
                    elif t == b"VNAM":
                        result += [(b"QZ", x) for x in slot_block]
                out = bytearray(b"".join(x for _t, x in result))
                notes.append("+ creature combat/pathing data (UNWP, ATKW per attack, equip slots, AAPD) from " + QUAD_DONOR_RACE)
            # QuadrupedC attacks, one per kitten motion (2026-12-07; user: "own attack set"): the Thornquill Rat's
            # ATKD/ATKE/ATKW for exactly the events kitten_quadc.CLIPS gives a kitten clip, at the kitten's damage.
            cur = pr._subs(bytes(out))
            have = [bytes(out[s0 + 6:e0]).split(b"\0", 1)[0].decode("latin1") for t, s0, e0 in cur if t == b"ATKE"]
            picked = [trip for trip in rat_attacks
                      if trip[1][6:].split(b"\0", 1)[0].decode("latin1") in KITTEN_ATTACKS]
            if picked and sorted(have) != sorted(KITTEN_ATTACKS):
                first = next(s0 for t, s0, _e in cur if t == b"ATKD")
                kept = b"".join(bytes(out[s0:e0]) for t, s0, e0 in cur if t not in (b"ATKD", b"ATKE", b"ATKW"))
                before = b"".join(bytes(out[s0:e0]) for t, s0, e0 in cur if s0 < first and t not in (b"ATKD", b"ATKE", b"ATKW"))
                block = bytearray()
                for trip in picked:
                    event = trip[1][6:].split(b"\0", 1)[0].decode("latin1")
                    d = bytearray(trip[0])
                    _st.pack_into("<f", d, 6, KITTEN_ATTACKS[event])
                    block += bytes(d) + b"".join(trip[1:])
                out = bytearray(before + bytes(block) + kept[len(before):])
                notes.append("attacks -> " + ", ".join(f"{e} x{m}" for e, m in KITTEN_ATTACKS.items()))
            if not any(t == b"WKMV" for t, _s, _e in subs):
                last_mtnm = max((e for t, _s, e in subs if t == b"MTNM"), default=None)
                if last_mtnm is not None:
                    out[last_mtnm:last_mtnm] = b"WKMV" + _st.pack("<HI", 4, movt_ref)
                    notes.append(f"WKMV {MOVT_EDID} added")
            return bytes(out), notes
        if sig != b"NPC_":
            return None
        edid = next((body[s + 6:e].split(b"\0", 1)[0] for t, s, e in pr._subs(body) if t == b"EDID"), b"")
        if edid != NPC_EDID.encode():
            return None
        body, notes = pr.add_creature_ai(body, None)
        out = bytearray(body)
        for t, s0, _e in pr._subs(bytes(out)):
            if t == b"DPLT" and pkg_ref:
                _st.pack_into("<I", out, s0 + 6, pkg_ref)
                notes.append(f"DPLT -> {PACKAGES_EDID}")
            if t == b"AIDT":
                out[s0 + 6] = 0   # aggression: unaggressive
                notes.append("AIDT aggression 0")
            if t == b"ACBS":
                # The record factory marks every creature Simple Actor (1 << 20), as the Rat Swarm's spell rats are:
                # simplified ambient-critter AI. A companion that paths, follows and fights must be a full actor
                # (user, 2026-12-07: "rat swarm is from the mod's spell").
                flags = _st.unpack_from("<I", out, s0 + 6)[0]
                if flags & (1 << 20):
                    _st.pack_into("<I", out, s0 + 6, flags & ~(1 << 20))
                    notes.append("ACBS: Simple Actor cleared")
        return bytes(out), notes

    out, changed = pr.rewrite(dest.read_bytes(), ai)
    dest.write_bytes(out)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(dest)
    for edid, notes in changed:
        print(f"  {edid}: + " + ", ".join(notes))

    final = PluginDocument.load(dest)
    if final.tes4.masters != MASTERS:
        print(f"masters are {final.tes4.masters}, expected {MASTERS}", file=sys.stderr)
        return 1
    ids = {e: r.form_id for e, r in final.by_edid().items() if e in NEW_EDIDS}
    print(f"added {added} record(s): " + ", ".join(f"{e}={i:08X}" for e, i in ids.items()))
    problems = validate_plugin(dest)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"validate FAIL {summary}")
        for p in problems[:20]:
            print(f"  - {p}")
        return 1
    print(f"validate OK {summary}\nstaged {dest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
