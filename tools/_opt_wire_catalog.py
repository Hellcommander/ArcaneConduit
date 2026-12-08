"""Wire Opt* catalog behaviors, hazards, stems, and prompts for SFSE modules.

  python ArcaneConduit/tools/_opt_wire_catalog.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
CATALOG = ROOT / "ArcaneConduit" / "spells" / "catalog.json"
BRIDGE = ROOT / "ArcaneConduit" / "tools" / "humble_starfield_spell_bridge.py"

# Catalog behavior key -> KYWD + note + optional ship policy.
BEHAVIORS = {
    "horology": {
        "keyword": "Arc_Behavior_Horology",
        "note": "Clockwork tick skip or stored-torque mine. Payload tag (Escapement) or planted trap (Mainspring).",
        "ship": "forbid",
    },
    "steam_cone": {
        "keyword": "Arc_Behavior_SteamCone",
        "note": "Short muzzle cone of superheated vapor. Pressure then scald. Not Pulse, not Dragon Breath.",
    },
    "ratchet": {
        "keyword": "Arc_Behavior_Ratchet",
        "note": "Restrain clamps that only tighten under struggle. Not Flail, not Host of Chains.",
        "ship": "forbid",
    },
    "cograil": {
        "keyword": "Arc_Behavior_Cograil",
        "note": "Flying interlocking tooth-rail. Grind contact 1/2mv^2. Own module, not Saw.",
    },
    "glyph": {
        "keyword": "Arc_Behavior_Glyph",
        "note": "Floor etch glyph that arms then latches or nests. Not Device Mine.",
        "ship": "forbid",
    },
    "watch_rune": {
        "keyword": "Arc_Behavior_WatchRune",
        "note": "Watching hardpoint: Photonics beam or Bindings wire. Not Device Turret.",
        "ship": "forbid",
    },
    "lane": {
        "keyword": "Arc_Behavior_Lane",
        "note": "Linear or rectangular zone along look. Not Field sphere.",
    },
    "star_spike": {
        "keyword": "Arc_Behavior_StarSpike",
        "note": "Hard-light pin spike or rising dazzle spike. Not Bloom, not Flight Pierce alone.",
    },
    "umbra": {
        "keyword": "Arc_Behavior_Umbra",
        "note": "Umbra pool, optics shutter, or shadow hinge door. Not Liquid, not Cloak alone.",
        "ship": "forbid",
    },
    "stake": {
        "keyword": "Arc_Behavior_Stake",
        "note": "Planted Photonics hard-light stake that ticks as a short ally hardpoint. Not Device Drone.",
        "ship": "forbid",
    },
    "prism": {
        "keyword": "Arc_Behavior_Prism",
        "note": "Reflect or split the next incoming Flight round. Not CatchProjectile alone, not Ward alone.",
        "ship": "forbid",
    },
    "cryo_crust": {
        "keyword": "Arc_Behavior_CryoCrust",
        "note": "Brittle cryonic crust payload: slow plus shatter bonus on next Kinetics hit. Not Imbue.",
    },
    "tactics_dash": {
        "keyword": "Arc_Behavior_TacticsDash",
        "note": "Sideways flank dash with shove. Not Boost Dash alone.",
        "ship": "forbid",
    },
    "breach_mark": {
        "keyword": "Arc_Behavior_BreachMark",
        "note": "Hull-seam mark payload: next friendly shot into the mark spends leftover as a breach pulse.",
    },
    "tracer_net": {
        "keyword": "Arc_Behavior_TracerNet",
        "note": "Tracer web payload that marks bodies for the next friendly volleys. Not Seeking.",
    },
    "pilot_seal": {
        "keyword": "Arc_Behavior_PilotSeal",
        "note": "DEST seal on a tagged machine: repair tick plus ward. Not Repair sphere alone.",
        "ship": "forbid",
    },
    "grav_tether": {
        "keyword": "Arc_Behavior_GravTether",
        "note": "Short gravitic tether yank then hold. Not Wave Pull ray, not Chain.",
    },
    "lattice": {
        "keyword": "Arc_Behavior_Lattice",
        "note": "Voltaic thread lattice around the caster. Accuracy tax and shock on contact. Not Cloak alone.",
        "ship": "forbid",
    },
}

# Opt id -> primary behaviors, hazard, stem, kind (proj/fx/none), prompts
OPT = {
    "OptEscapement": {
        "behaviors": ["horology"],
        "hazard": "",
        "stem": "",
        "kind": "",
        "slot": "payload",
    },
    "OptFurnaceBreath": {
        "behaviors": ["steam_cone"],
        "hazard": "Arc_Hazd_OptFurnaceBreath",
        "stem": "furnacebreath",
        "kind": "fx",
        "slot": "form",
        "proj_len": 0.55,
        "prompt": "single short stubby steam exhalation capsule with hard pressure ridges, solid reconstructable volume, Clockwork Conduit projectile, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no glow, no trail, no hand, no aura, no smoke, no creature",
        "fx_prompt": "single ruptured steam pressure shell husk with cracked alloy ridges, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand, no fog plume",
    },
    "OptRatchetBind": {
        "behaviors": ["ratchet"],
        "hazard": "Arc_Hazd_OptRatchet",
        "stem": "ratchet",
        "kind": "fx",
        "slot": "form",
        "ship": "forbid",
        "prompt": "single machined ratchet clamp assembly with one-way teeth and alloy collar, hard surface CAD product render, Clockwork Conduit, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no glow, no trail, no hand",
        "fx_prompt": "single locked ratchet clamp husk with seized one-way teeth, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptGlyphLatch": {
        "behaviors": ["glyph", "restrain"],
        "hazard": "Arc_Hazd_OptGlyphLatch",
        "stem": "glyphlatch",
        "kind": "fx",
        "slot": "trigger",
        "ship": "forbid",
        "fx_prompt": "single etched floor glyph plate with latch tines raised, hard alloy Runics seal, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptWatchbeam": {
        "behaviors": ["watch_rune", "beam"],
        "hazard": "Arc_Hazd_OptWatchbeam",
        "stem": "watchbeam",
        "kind": "fx",
        "slot": "trigger",
        "ship": "forbid",
        "fx_prompt": "single watching hardpoint rune turret head with thin beam aperture, hard alloy, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptBreachMark": {
        "behaviors": ["breach_mark"],
        "hazard": "Arc_Hazd_OptBreachMark",
        "stem": "breachmark",
        "kind": "fx",
        "slot": "payload",
        "fx_prompt": "single compact hull-seam mark stamp with chevron etch, iron Tactics marker, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptCoverFan": {
        "behaviors": ["lane", "ward"],
        "hazard": "Arc_Hazd_OptCoverFan",
        "stem": "coverfan",
        "kind": "fx",
        "slot": "form",
        "fx_prompt": "single hard-light barricade wedge panel, Photonics fence segment, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptSuppressLane": {
        "behaviors": ["lane", "pulse"],
        "hazard": "Arc_Hazd_OptSuppressLane",
        "stem": "suppresslane",
        "kind": "fx",
        "slot": "form",
        "fx_prompt": "single linear tracer lane rail with chevron tread, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptUmbraPool": {
        "behaviors": ["umbra"],
        "hazard": "Arc_Hazd_OptUmbraPool",
        "stem": "umbrapool",
        "kind": "fx",
        "slot": "form",
        "ship": "forbid",
        "fx_prompt": "single low umbra pool shell with tar-black rim, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand, no fog plume",
    },
    "OptStarNail": {
        "behaviors": ["star_spike", "pierce"],
        "hazard": "Arc_Hazd_OptStarNail",
        "stem": "starnail",
        "kind": "proj",
        "slot": "form",
        "proj_len": 0.62,
        "prompt": "single hard-light spike nail with faceted Photonics shaft and pointed tip, solid reconstructable volume, Illumination Conduit projectile, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no glow, no trail, no hand",
        "fx_prompt": "single embedded hard-light nail scar shell, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptEclipseShutter": {
        "behaviors": ["umbra", "cloak"],
        "hazard": "Arc_Hazd_OptEclipseShutter",
        "stem": "eclipseshutter",
        "kind": "fx",
        "slot": "form",
        "ship": "forbid",
        "fx_prompt": "single eclipse shutter disc with closed iris petals, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptHardlightFence": {
        "behaviors": ["lane", "ward"],
        "hazard": "Arc_Hazd_OptHardlightFence",
        "stem": "hardlightfence",
        "kind": "fx",
        "slot": "form",
        "fx_prompt": "single linear hard-light fence segment etched as a floor rail with upright panels, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptMirrorShard": {
        "behaviors": ["prism", "bounce"],
        "hazard": "Arc_Hazd_OptMirrorShard",
        "stem": "mirrorshard",
        "kind": "proj",
        "slot": "payload",
        "proj_len": 0.48,
        "prompt": "single spinning hard-light mirror shard with faceted reflective faces, solid reconstructable volume, Photonics Conduit projectile, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no glow, no trail, no hand",
        "fx_prompt": "single cracked mirror shard husk after reflect, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptIonShear": {
        "behaviors": ["lane", "push"],
        "hazard": "Arc_Hazd_OptIonShear",
        "stem": "ionshear",
        "kind": "fx",
        "slot": "form",
        "fx_prompt": "single ionized air shear ribbon shell, thin elongated Atmospherics plate, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptVoidSink": {
        # Keep honest well + energy_leach
        "behaviors": ["well", "energy_leach"],
        "hazard": "Arc_Hazd_Well",
        "stem": "",
        "kind": "",
        "slot": "form",
    },
    "OptCograil": {
        "behaviors": ["cograil", "pierce"],
        "hazard": "Arc_Hazd_OptCograil",
        "stem": "cograil",
        "kind": "proj",
        "slot": "form",
        "proj_len": 0.70,
        "prompt": "single interlocking gear-tooth rail projectile, elongated alloy saw-rail with stacked cog teeth along one edge, hard surface CAD product render, Clockwork Conduit projectile, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no glow, no trail, no hand, no aura, no smoke, no creature",
        "fx_prompt": "single broken cograil tooth husk with stripped gear teeth, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptMainspringTrap": {
        "behaviors": ["horology", "slam"],
        "hazard": "Arc_Hazd_OptMainspring",
        "stem": "mainspring",
        "kind": "fx",
        "slot": "trigger",
        "ship": "forbid",
        "fx_prompt": "single wound mainspring trap cartridge with coiled alloy spring visible through slots, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptPilotSeal": {
        "behaviors": ["pilot_seal", "ward"],
        "hazard": "Arc_Hazd_OptPilotSeal",
        "stem": "pilotseal",
        "kind": "fx",
        "slot": "payload",
        "ship": "forbid",
        "fx_prompt": "single DEST seal plate for machine integrity, hexagonal alloy wafer, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptSigilNest": {
        "behaviors": ["glyph", "cluster"],
        "hazard": "Arc_Hazd_OptSigilNest",
        "stem": "sigilnest",
        "kind": "fx",
        "slot": "trigger",
        "ship": "forbid",
        "fx_prompt": "single nest of tiny floor glyphs clustered on a plate, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptOathwire": {
        "behaviors": ["watch_rune", "restrain"],
        "hazard": "Arc_Hazd_OptOathwire",
        "stem": "oathwire",
        "kind": "fx",
        "slot": "trigger",
        "ship": "forbid",
        "fx_prompt": "single watching hardpoint that feeds a thin binding wire spool, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptFlankPush": {
        "behaviors": ["tactics_dash", "push"],
        "hazard": "",
        "stem": "",
        "kind": "",
        "slot": "form",
        "ship": "forbid",
    },
    "OptKillbox": {
        "behaviors": ["lane", "pulse"],
        "hazard": "Arc_Hazd_OptKillbox",
        "stem": "killbox",
        "kind": "fx",
        "slot": "form",
        "fx_prompt": "single rectangular killbox frame with hard corners, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptTracerNet": {
        "behaviors": ["tracer_net"],
        "hazard": "",
        "stem": "",
        "kind": "",
        "slot": "payload",
    },
    "OptLumenSpike": {
        "behaviors": ["star_spike", "pierce"],
        "hazard": "Arc_Hazd_OptLumenSpike",
        "stem": "lumenspike",
        "kind": "proj",
        "slot": "form",
        "proj_len": 0.68,
        "prompt": "single rising hard-light lumen spike with star facet tip, elongated Photonics lance, solid reconstructable volume, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no glow, no trail, no hand",
        "fx_prompt": "single lumen spike impact scar shell, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptShadowHinge": {
        "behaviors": ["umbra", "shadowphase"],
        "hazard": "Arc_Hazd_OptShadowHinge",
        "stem": "shadowhinge",
        "kind": "fx",
        "slot": "form",
        "ship": "forbid",
        "fx_prompt": "single umbra door hinge frame with closed shadow panel, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptPrismWard": {
        "behaviors": ["prism", "splitter"],
        "hazard": "Arc_Hazd_OptPrismWard",
        "stem": "prismward",
        "kind": "fx",
        "slot": "form",
        "ship": "forbid",
        "fx_prompt": "single self-carried prism plate ward with faceted Photonics faces, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptBeaconStake": {
        "behaviors": ["stake", "beam"],
        "hazard": "Arc_Hazd_OptBeaconStake",
        "stem": "beaconstake",
        "kind": "fx",
        "slot": "form",
        "ship": "forbid",
        "fx_prompt": "single planted hard-light beacon stake with Photonics tip and alloy shaft, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptPressureLid": {
        "behaviors": ["lane", "storm"],
        "hazard": "Arc_Hazd_OptPressureLid",
        "stem": "pressurelid",
        "kind": "fx",
        "slot": "form",
        "fx_prompt": "single pressure dome lid shell, low Atmospherics cap, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptCryoTooth": {
        "behaviors": ["cryo_crust", "stun"],
        "hazard": "Arc_Hazd_OptCryoTooth",
        "stem": "cryotooth",
        "kind": "proj",
        "slot": "payload",
        "proj_len": 0.42,
        "prompt": "single cryonic bite tooth projectile with brittle ice crust ridges, solid reconstructable volume, Cryonics Conduit projectile, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no glow, no trail, no hand",
        "fx_prompt": "single shattered cryo tooth husk, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptGravTether": {
        "behaviors": ["grav_tether", "chain"],
        "hazard": "Arc_Hazd_OptGravTether",
        "stem": "gravtether",
        "kind": "fx",
        "slot": "form",
        "fx_prompt": "single short gravitic tether core with iron mass weight, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
    "OptStaticVeilLite": {
        "behaviors": ["lattice"],
        "hazard": "Arc_Hazd_OptStaticLattice",
        "stem": "staticlattice",
        "kind": "fx",
        "slot": "form",
        "ship": "forbid",
        "fx_prompt": "single voltaic lattice cage of interlocking plasma threads around a hollow core, solid reconstructable volume, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand",
    },
}


def main() -> int:
    cat = json.loads(CATALOG.read_text(encoding="utf-8"))
    beh = cat.setdefault("behaviors", {})
    for key, spec in BEHAVIORS.items():
        row = {"keyword": spec["keyword"], "note": spec["note"]}
        if spec.get("ship"):
            row["ship"] = spec["ship"]
        beh[key] = row

    by_id = {s["id"]: s for s in cat["spells"]}
    missing = []
    for sid, spec in OPT.items():
        spell = by_id.get(sid)
        if not spell:
            missing.append(sid)
            continue
        spell["behaviors"] = list(spec["behaviors"])
        if spec.get("hazard"):
            spell["hazard"] = spec["hazard"]
        elif "hazard" in spell and not spec.get("hazard"):
            spell.pop("hazard", None)
        if spec.get("stem"):
            spell["stem"] = spec["stem"]
        if spec.get("slot"):
            spell["slot"] = spec["slot"]
        if spec.get("ship"):
            spell["ship"] = spec["ship"]
        if spec.get("prompt"):
            spell["proj_prompt"] = spec["prompt"]
        if spec.get("fx_prompt"):
            spell["fx_prompt"] = spec["fx_prompt"]
        if spec.get("proj_len"):
            spell["proj_len"] = spec["proj_len"]
        if spec.get("kind"):
            spell["mesh_kind"] = spec["kind"]

    CATALOG.write_text(json.dumps(cat, indent=2) + "\n", encoding="utf-8")
    print(f"behaviors now {len(beh)}; Opt wired {len(OPT) - len(missing)}; missing {missing}")

    # Drop stale "No new C++" line in bridge docstring.
    text = BRIDGE.read_text(encoding="utf-8")
    text2 = text.replace(
        "No new C++: every spell hangs an existing Arc_Behavior_*.\n",
        "Opt* themes use dedicated Arc_Behavior_* modules (Horology, Cograil, …).\n",
    )
    if text2 != text:
        BRIDGE.write_text(text2, encoding="utf-8")
        print("bridge docstring updated")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
