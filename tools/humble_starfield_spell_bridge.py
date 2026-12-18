"""Option packs -> Starfield Arcane Conduit catalog rows.

Original Conduit names and gun deliveries. Pack keys are internal only.
No publisher credits or third-party titles ship in spell metadata.
Opt* themes use dedicated Arc_Behavior_* modules (Horology, Cograil, …).

Clockwork is its own school (gear / horology / steam / construct), not Synthetics.

  python tools/humble_starfield_spell_bridge.py          # merge into catalog
  python tools/humble_starfield_spell_bridge.py --dry-run
  python tools/spell_design.py validate
  python tools/spell_design.py compile                   # after validate
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import sys
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = sfpaths.GAME_ROOT
CATALOG = ROOT / "ArcaneConduit" / "spells" / "catalog.json"
SCHOOLS_JSON = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "schools.json"
SCHOOLS_DEPLOY = ROOT / "Data" / "SFSE" / "Plugins" / "ArcaneConduit" / "schools.json"
OSFUI_CATALOG = (
    ROOT / "Data" / "SFSE" / "Plugins" / "OSFUI" / "views"
    / "arendeth.arcane-conduit" / "grid" / "catalog.json"
)

# Internal pack keys only — never ship titles/credits/publishers.
BOOKS = {
    key: {"file": "", "title": key, "credit": "", "house": "conduit", "publisher": ""}
    for key in (
        "wardlight", "battle", "clockwork", "illumination", "rune", "vault",
        "munitions", "fauna", "nightops", "frontier", "surge",
    )
}

# Retired pack keys → current (migrate catalog / picker on merge).
PACK_MIGRATE = {
    "angelic": "wardlight",
    "lost": "vault",
    "dice": "munitions",
    "foes": "fauna",
    "ravencall": "nightops",
    "borderland": "frontier",
    "borderland_pg": "frontier",
    "encounters": "surge",
}

SCHOOL_DEFS = {
    "Clockwork": {
        "material": "alloy",
        "note": "Gear-law school: horology, steam, and construct ticks. Not Synthetics nanites and not Phasics frame-drag.",
        "kinds": {
            "gear": "cogs, darts, grinding discs",
            "horology": "escapements, stored ticks, bottled time",
            "steam": "furnace pressure, superheated vapor",
            "construct": "winding, lock-armor, machine-union",
        },
    },
    "Runics": {
        "material": "alloy",
        "note": "Inscribed floor glyphs and watching hardpoints. Etch, arm, then proximity or timer dumps the warhead (mine), or a watching rune ticks a ray (turret). Not a thrown bolt, not Bindings tethers, not Charged Rune (Synthetics payload tag).",
        "kinds": {
            "glyph": "floor mine — walk onto it, it dumps",
            "watch": "hardpoint rune that ticks at whoever enters range",
        },
    },
    "Tactics": {
        "material": "iron",
        "note": "Battle-flow: positioning, trenches, siege hardpoints. Distinct from Kinetics (raw motion).",
        "kinds": {
            "maneuver": "weapon and body positioning",
            "siege": "emplacements and earthworks",
        },
    },
    "Illumination": {
        "material": "mist",
        "note": "Star and shadow as one optics domain. Distinct from Photonics (glare only) and Abyssal (void tissue).",
        "kinds": {
            "star": "hard light, fall, orbs",
            "shadow": "shroud, grip, well",
        },
    },
}


# Behaviors that desync when CastShipPower uses the seated pilot as caster.
SHIP_FORBID_BEHAVIORS = frozenset({
    "shrinkwarp", "dash", "cloak", "ward", "slowtime", "cellg", "air",
    "imbue", "regrow", "extract", "portal", "tendril", "mine", "turret", "drone",
    "lift", "crush", "throw", "slam", "gyre", "plate", "scatter", "restrain",
    "frenzy", "calm",
    # Opt SFSE modules (caster-self / plant / dash) — keep ship CastPower forbid.
    "horology", "ratchet", "glyph", "watch_rune", "umbra", "stake", "prism",
    "tactics_dash", "pilot_seal", "lattice",
})


def S(
    sid: str,
    name: str,
    school: str,
    book: str,
    concept: str,
    archetype: str,
    desc: str,
    *,
    mag: float = 22.0,
    area: int = 0,
    duration: int = 0,
    cost: float = 16.0,
    life: float | None = None,
    behaviors: list[str] | None = None,
    hazard: str = "",
    material: str = "",
    kind: str = "",
    hidden: bool = False,
    ship: str = "",
    slot: str = "",
) -> dict:
    # `book` / `concept` are authoring keys only — never shipped in catalog
    # metadata (no publisher credits, no "inspired by" lines).
    _ = concept
    if book not in BOOKS:
        raise KeyError(f"unknown pack key: {book}")
    behs = behaviors or []
    spec: dict = {
        "id": sid,
        "name": name,
        "school": school,
        "archetype": archetype,
        "magnitude": mag,
        "area": area,
        "duration": duration,
        "cost": cost,
        "behaviors": behs,
        "desc": desc,
        "pack": book,
        "kind": kind,
        "picker": True,
        "hidden": hidden,
    }
    if life is not None:
        spec["life"] = life
    if hazard:
        spec["hazard"] = hazard
    if material:
        spec["material"] = material
    if slot:
        spec["slot"] = slot
    if ship:
        spec["ship"] = ship
    elif SHIP_FORBID_BEHAVIORS.intersection(behs):
        spec["ship"] = "forbid"
    return spec


# Original Conduit runes. Mechanics are Starfield gun deliveries that already exist.
SPELLS: list[dict] = [
    # --- Wardlight / hard-light wards ---
    S(
        "HumbleHaloBuffer", "Glare Film", "Photonics", "wardlight", "",
        "fortify",
        "A thin white-light film on the next wound. The first hit against you (or a tagged ally) spends a 1d4-scale essence slice and then drops. Dual-cast hangs the film on whatever delivery it rides. Cheap, one-shot, not Ablative.",
        mag=8, duration=8, cost=8, life=8.0, behaviors=["cloak"], material="mist",
    ),
    S(
        "HumbleIntercessor", "Shoulder Ghost", "Photonics", "wardlight", "",
        "fortify",
        "A head-and-shoulders light construct that stays at a tagged ally's shoulder and eats the next two incoming shots. It is a drone with a DEST budget, no heal field, no tethers. Break dumps leftover as a dazzle pop.",
        mag=18, duration=10, cost=18, life=10.0, behaviors=["drone"],
        hazard="Arc_Hazd_Warp", material="mist",
    ),
    S(
        "HumbleWrathBrand", "Whitefire Edge", "Photonics", "wardlight", "",
        "arc",
        "Coats the Conduit bash and the next melee swing in white fire. Hits dump kinetic plus a Photonics sear; aberrations and constructs flinch (dazzle tick). Dual-cast onto a saw or flail so the brand rides the spinning edge. ",
        mag=24, duration=10, cost=16, life=10.0, behaviors=["imbue"], material="ember",
    ),
    S(
        "HumbleHaloCrown", "Glare Ring", "Photonics", "wardlight", "",
        "dazzle",
        "A standing ring of hard light around the caster. Hostiles in the radius take a Photonics-grade accuracy tax each tick; dual-cast an element and the halo carries it. Recast replaces. Distinct from Static Veil (Voltaics return) and Hardlight (parry plate).",
        mag=16, area=220, duration=10, cost=16, life=10.0, behaviors=["cloak"], material="mist",
    ),
    S(
        "HumblePinionspur", "Wake Thrust", "Photonics", "wardlight", "",
        "boost",
        "Suit thrust with a hard-light wake. Tap lunges along aim; iron sights hold altitude and tick a short beam down look. Dual-cast payloads ride the wake. Same Boostpack delivery as Dash, as a hard-light wake rather than a pack.",
        mag=20, duration=8, cost=18, life=8.0, behaviors=["dash"], material="mist",
    ),
    S(
        "HumbleSanctuarySeal", "Bulkhead Seal", "Runics", "wardlight", "",
        "fortify",
        "Etches a floor seal that stands a spherical boundary. Incoming hostiles and their shots pay a Will/EM tax to cross; failed crossings take Photonics contact. Concentration is the DEST body. Distinct from Aegis (self parry) — this is a place.",
        mag=20, area=360, duration=12, cost=26, life=12.0, behaviors=["field", "ward"],
        hazard="Arc_Hazd_Warp", material="mist", kind="seal",
    ),
    S(
        "HumbleSealFortitude", "Parry Node", "Runics", "wardlight", "",
        "fortify",
        "Payload tag: embeds a named seal-node into the delivery. The wearer (or the shot's next ally hit) gets a short native parry window — catch, restore, redirect. Dual-cast onto Charged Rune or any live bolt. One seal at a time; recast replaces.",
        mag=22, duration=8, cost=14, life=8.0, behaviors=["charged_runes", "ward"],
        hazard="Arc_Hazd_ChargedRunes", material="alloy", kind="seal",
    ),
    # --- Battle magic (Tactics school) ---
    S(
        "HumbleSidestep", "Sidestep Pulse", "Tactics", "battle", "",
        "boost",
        "A five-meter bodily shove on you or a tagged ally along look. Not a teleport: it fails through walls. Dual-cast onto a dash so the lunge exits sideways. Extra emitters add bodies, not distance.",
        mag=12, duration=1, cost=10, life=4.0, behaviors=["dash", "push"], material="gel",
    ),
    S(
        "HumbleTarKettle", "Tar Kettle", "Pyrolysis", "battle", "",
        "decay",
        "Lobs a shallow kettle of boiling tar. The glob is GPU liquid; impact leaves a cling field that dumps heat and knocks sprinting bodies prone. Dual-cast a frost payload and it skins over into a brittle crust.",
        mag=28, area=300, duration=8, cost=18, life=8.0, behaviors=["liquid", "field"],
        hazard="Arc_Hazd_Well", material="ember",
    ),
    S(
        "HumbleFoxhole", "Foxhole Cut", "Tactics", "battle", "",
        "contact",
        "Dumps leftover into the floor along a short line and leaves difficult terrain — a speaker-cone trench, not a dig animation. Hostiles crossing eat Kinetics contact. Groundburst conversion if the hanging shot hits static world geom first.",
        mag=18, area=280, duration=10, cost=18, life=10.0, behaviors=["field", "groundburst"],
        hazard="Arc_Hazd_Well", material="iron",
    ),
    S(
        "HumbleShockfront", "Shockfront", "Tactics", "battle", "",
        "arc",
        "A shell that expands from the muzzle and hits each body once as it passes. Energy spreads over the surface so damage falls as 1/r^2. Dual-cast a decay payload and the front poisons as it goes. Not Bloom (that is leftover dump).",
        mag=32, area=420, duration=0, cost=20, life=3.5, behaviors=["pulse"], material="plasma",
    ),
    S(
        "HumbleVenomFan", "Venom Fan", "Osmotics", "battle", "",
        "decay",
        "Fractures on contact into solvent darts that DIVIDE the parent's energy. Each fragment leaves at v/sqrt(N). Dual-cast onto Flight so the fan is the shot; socket as a payload and it is the rupture. Not Hydra (no extra essence heads).",
        mag=16, area=160, duration=6, cost=16, life=3.5, behaviors=["cluster", "pierce"], material="sludge",
    ),
    S(
        "HumbleSiegeHardpoint", "Siege Hardpoint", "Tactics", "battle", "",
        "arc",
        "Stands a heavier turret than Hardpoint: slower tick, bigger leftover, DEST body a gun can chew. Dual-cast an element and the hardpoint fires that. Starve it or swap loadouts and the leftover is the blast.",
        mag=22, duration=12, cost=24, life=12.0, behaviors=["turret"],
        hazard="Arc_Hazd_Turret", material="alloy",
    ),
    S(
        "HumbleMarchingPlate", "Marching Plate", "Tactics", "battle", "",
        "fortify",
        "A plate of held bodies and graviton mass that walks with you. The DEST construct is the shield; the bodies are mass in the way. Swap loadout and the plate becomes the shockwave. Distinct from Ablative (self parry window).",
        mag=26, area=180, duration=10, cost=22, life=10.0, behaviors=["plate"], material="alloy",
    ),
    S(
        "HumbleFaultshear", "Faultshear", "Tactics", "battle", "",
        "contact",
        "Thrusts the ground up along the aim line. Spaces become a Kinetics field; bodies in the cut go prone and eat collision damage. Groundburst if the hanging shot kisses terrain first. Does not chew ship hulls — interiors no-op.",
        mag=40, area=200, duration=0, cost=28, life=3.5, behaviors=["groundburst", "slam"],
        hazard="Arc_Hazd_Well", material="iron",
    ),
    # --- Clockwork: own school, four magic types (gear / horology / steam / construct) ---
    S(
        "HumbleTickHalt", "Tick Halt", "Clockwork", "clockwork", "",
        "slow",
        "Horology type. Freezes the escapement on servos and joints — a stored tick, not Phasics frame-drag. Constructs take the full halt; meat staggers. Dual-cast hangs it on a bolt. Not Clockveil (that rides you).",
        mag=14, duration=4, cost=8, life=4.0, behaviors=["stun"], material="alloy", kind="horology",
    ),
    S(
        "HumbleGearPendulum", "Gear Pendulum", "Clockwork", "clockwork", "",
        "contact",
        "Horology type. A graviton core on an inelastic tether, dressed as a clock-weight. Iron sights wind the period; release lets centripetal force throw it. Impact is 1/2 m v^2.",
        mag=28, duration=0, cost=16, life=3.5, behaviors=["flail"],
        hazard="Arc_Hazd_Flail", material="alloy", kind="horology",
    ),
    S(
        "HumbleTimeflask", "Timeflask", "Clockwork", "clockwork", "",
        "slow",
        "Horology type. A thrown flask of stored ticks. The field is bottled time you place, not a dilation bubble that rides you (Clockveil) and not a Phasics Chronofield.",
        mag=18, area=280, duration=8, cost=24, life=8.0, behaviors=["field", "slowtime"],
        hazard="Arc_Hazd_Warp", material="alloy", kind="horology",
    ),
    S(
        "HumbleChronoskip", "Chronoskip", "Clockwork", "clockwork", "",
        "boost",
        "Horology type. A mainspring lunge that spends stored ticks to skip a beat along look. Same Boostpack delivery as Dash, not a warp tunnel (Shrinkwarp) and not a Dimensional Rift.",
        mag=20, duration=4, cost=18, life=4.0, behaviors=["dash"], material="alloy", kind="horology",
    ),
    S(
        "HumbleCogstorm", "Cogstorm", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. A cone of toothed physics balls. Each carries mass, ricochets, and Construct durability. Damage is 1/2 m v^2; allies take reduced hits.",
        mag=12, area=260, duration=0, cost=18, life=3.5, behaviors=["chaos_balls"],
        material="alloy", kind="gear",
    ),
    S(
        "HumbleNeedleVolley", "Needle Volley", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. A clockwork dart spray — not Needle Shower (spectral ice). Forks the live shot into children of the same SPEL, then each child pierces one more body. Budget divides.",
        mag=10, duration=0, cost=18, life=2.8, behaviors=["forking", "pierce"],
        material="alloy", kind="gear",
    ),
    S(
        "HumbleGearWard", "Gear Ward", "Clockwork", "clockwork", "",
        "fortify",
        "Gear type. A spinning cog-plate. Catch a volley inside the window and the teeth spend that energy back as shrapnel. Distinct from Hardlight (photonic) and Ablative (graviton).",
        mag=32, duration=1, cost=14, life=8.0, behaviors=["ward"], material="alloy", kind="gear",
    ),
    S(
        "HumbleClockgrind", "Clockgrind", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. Spinning discs that chew DEST integrity. Energy is 1/2 m v^2 + 1/2 I omega^2. Dual-cast embed so a disc sticks and keeps grinding. Not Razorstorm.",
        mag=22, duration=6, cost=18, life=6.0, behaviors=["saw", "embed"],
        material="alloy", kind="gear",
    ),
    S(
        "HumbleFurnaceVent", "Furnace Vent", "Clockwork", "clockwork", "",
        "contact",
        "Steam type. Dumps boiler pressure as a pulse of superheated vapor. Socket Groundburst and a terrain kiss becomes a steam crater. Not Pyrolysis bloom — this is pressure, not fuel.",
        mag=36, area=380, duration=0, cost=20, life=3.5, behaviors=["pulse", "groundburst"],
        material="ember", kind="steam",
    ),
    S(
        "HumbleSteamWhistle", "Steam Whistle", "Clockwork", "clockwork", "",
        "dazzle",
        "Steam type. A furnace scream: pulse of heat plus a dazzle tax on optics and inner ear. Dual-cast onto Furnace Vent so the crater also shrieks.",
        mag=20, area=340, duration=4, cost=14, life=4.0, behaviors=["storm"],
        material="ember", kind="steam",
    ),
    S(
        "HumbleMainspring", "Mainspring", "Clockwork", "clockwork", "",
        "fortify",
        "Construct type. Winds a parked drone or turret back up: restores DEST integrity, then ticks repair. Overflow becomes a corruption DOT on the machine. Not Overclock (that is your body, Synthetics).",
        mag=40, duration=8, cost=16, life=8.0, behaviors=["repair"],
        material="alloy", kind="construct",
    ),
    S(
        "HumbleSeizurePlate", "Seizure Plate", "Clockwork", "clockwork", "",
        "slow",
        "Construct type. Pins a hostile inside their own rig — joints seize, boostpack throttle dies. Dual-cast onto a bolt so the hit is the lock.",
        mag=18, duration=6, cost=16, life=6.0, behaviors=["restrain"],
        material="alloy", kind="construct",
    ),
    S(
        "HumbleClockshell", "Clockshell", "Clockwork", "clockwork", "",
        "fortify",
        "Construct type. A wound mainspring plate on you: catch, restore, redirect, then the leftover winds the next drone you own. Distinct from Gear Ward (teeth vs hull).",
        mag=40, duration=1, cost=16, life=8.0, behaviors=["ward"],
        material="alloy", kind="construct",
    ),
    S(
        "HumbleClockunion", "Clockunion", "Clockwork", "clockwork", "",
        "fortify",
        "Construct type. A seeker that docks with the nearest allied construct and shares DEST as one pool. Not Repair Drone (Vitalics) and not Amalgam (corpses).",
        mag=22, duration=10, cost=20, life=10.0, behaviors=["drone"],
        hazard="Arc_Hazd_Turret", material="alloy", kind="construct",
    ),
    S(
        "HumbleHeartstop", "Servo Seize", "Clockwork", "clockwork", "",
        "slow",
        "Construct type. A directed halt on a machine heart — servos, reactors, boostpack governors. Meat staggers; robots eat the full stun. Dual-cast onto Tick Halt so the bolt is the key turning.",
        mag=24, duration=5, cost=14, life=5.0, behaviors=["stun"],
        material="alloy", kind="construct",
    ),
    # --- Illumination (star and shadow as one school) ---
    S(
        "HumbleStarprick", "Starprick", "Illumination", "illumination", "",
        "dazzle",
        "A cantrip pin of stellar-grade glare. Cheap, fast, optics and inner ear go to static. Dual-cast onto any bolt to make the whole branch a flashbang without swapping schools.",
        mag=10, area=80, duration=3, cost=6, life=4.0, behaviors=[], material="mist",
    ),
    S(
        "HumbleUmbralShroud", "Umbral Shroud", "Illumination", "illumination", "",
        "phase",
        "Shadow type. An aura of borrowed night that rides you. Hostiles in the radius take kinetic DPS plus dual-cast payloads. Recast replaces. Distinct from Shadowphase (shot flicker) and Cloak on Photonics.",
        mag=14, area=200, duration=10, cost=16, life=10.0, behaviors=["cloak"],
        material="tar", kind="shadow",
    ),
    S(
        "HumbleLumenOrb", "Lumen Orb", "Illumination", "illumination", "",
        "dazzle",
        "One drifting ball of hard light. Extra emitters fatten mass and arc reach, not count. Stores photonic potential, blinds conductors, collapses leftover into a blast. Field / Bounce / Homing on the same SPEL pick a flavor. Not Lightning Orb.",
        mag=20, duration=8, cost=16, life=8.0, behaviors=["lightning_orb"],
        hazard="Arc_Hazd_Warp", material="mist",
    ),
    S(
        "HumbleShadeGrip", "Shade Grip", "Illumination", "illumination", "",
        "wielder",
        "A ring of writhing umbral arms around the caster. Each tip seeks, latches, squeezes, and drains. Extra projectiles add arms. Live arms tax essence; an empty reservoir snaps them into the leftover blast.",
        mag=18, duration=8, cost=20, life=8.0, behaviors=["tendril"], material="tar",
    ),
    S(
        "HumbleTwinlightPlate", "Twinlight Plate", "Illumination", "illumination",
        "",
        "fortify",
        "A timed plate that is half glare, half void. Catch a volley inside the window and the plate spends that energy back as Photonics dazzle plus a short phase flicker on you. Miss the timing and it is just a hit. Dual-cast an element onto the return.",
        mag=36, duration=1, cost=16, life=8.0, behaviors=["ward", "shadowphase"],
        material="mist",
    ),
    S(
        "HumbleMeteoricGleam", "Meteoric Gleam", "Illumination", "illumination", "",
        "contact",
        "A volley of molten-light rigidbodies. Damage is 1/2 m v^2 plus a dazzle tick; break dumps shards and a crater of glare. Extra emitters multiply count. Dual-cast well / field / bloom stay as delivery flavors. Not Mini Meteorite (that is mass and heat).",
        mag=20, area=200, duration=0, cost=24, life=3.5, behaviors=["meteorite"],
        hazard="Arc_Hazd_Well", material="mist",
    ),
    S(
        "HumbleUmbralWell", "Umbral Well", "Illumination", "illumination", "",
        "contact",
        "A seething dark sphere that pulls bodies in and drinks them. The well itself is not the wound; the collisions and the drain are. Distinct from Shadow Vortex (caster-ridden singularity) — this is a thrown place. Extra emitters deepen the pull.",
        mag=16, area=320, duration=8, cost=24, life=8.0, behaviors=["well"],
        hazard="Arc_Hazd_Well", material="tar",
    ),
    # --- Runics: floor glyphs, not thrown bolts ---
    S(
        "HumbleBladehail", "Bladehail", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch on the floor (mine). After the arm delay, proximity or the timer rains the stored blades as the warhead. Extra emitters thicken one glyph — more yield, not a handful of copies. Guns chew the DEST body. Distinct from Razorstorm (a thrown Kinetics saw).",
        mag=18, area=180, duration=12, cost=20, life=12.0, behaviors=["mine", "charged_runes"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleSpectrumLance", "Spectrum Lance", "Runics", "rune", "",
        "dazzle",
        "Ground trigger. A watching rune (turret) etched on the floor that ticks a cycling Photonics ray at whoever enters range. Starve it or swap loadouts and leftover charge is the blast. Distinct from a held muzzle beam.",
        mag=16, duration=10, cost=18, life=10.0, behaviors=["turret", "charged_runes"],
        hazard="Arc_Hazd_Turret", material="prismatic_solvent", kind="watch",
    ),
    S(
        "HumbleRuneclap", "Runeclap", "Runics", "rune", "",
        "arc",
        "Ground trigger. Etch a thunder-glyph on the floor. Arm delay, then proximity dumps a voltaic pulse. Dual-cast hangs the glyph on a shot so impact is the sketch finishing on that patch of ground. Distinct from Thunderclap (Voltaics form).",
        mag=34, area=220, duration=12, cost=18, life=12.0, behaviors=["mine", "charged_runes"],
        hazard="Arc_Hazd_Mine", material="plasma", kind="glyph",
    ),
    S(
        "HumbleDriftboulder", "Driftboulder", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch on the floor; when it trips, the warhead is a rolling packed-slush mass that grows while it lives. Groundburst if the hanging shot kisses terrain first. Distinct from Mini Meteorite (sky volley).",
        mag=30, area=180, duration=12, cost=20, life=12.0, behaviors=["mine", "groundburst"],
        hazard="Arc_Hazd_Mine", material="slush", kind="glyph",
    ),
    S(
        "HumbleGrudgeEdge", "Grudge Edge", "Runics", "rune", "",
        "decay",
        "Ground trigger. A spite-glyph on the floor. The first hostile to arm it eats a stored grudge stack as Entropy and an energy leach. Not an imbue on your bash — the floor holds the tally until someone steps.",
        mag=16, area=160, duration=12, cost=14, life=12.0, behaviors=["mine", "energy_leach"],
        hazard="Arc_Hazd_Mine", material="slime", kind="glyph",
    ),
    S(
        "HumbleElkward", "Elkward", "Runics", "rune", "",
        "fortify",
        "Ground trigger. Algiz etched on the floor or a wall: a watching ward. Hostiles crossing the arm radius pay a tax; failed crossings take contact. Distinct from Bulkhead Seal (place ward) — this is a hunter's rune.",
        mag=20, area=280, duration=14, cost=18, life=14.0, behaviors=["mine", "ward"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    # --- Vault pack (oddities / solvent / entropy) ---
    S(
        "HumbleChainbind", "Chainbind", "Bindings", "vault", "",
        "wielder",
        "Blood-and-alloy threads on the nearest hostiles. Each thread is a latch plus a yank, not a Havok rope. Fails to cast if nobody is in range. Dual-cast a voltaic payload and the chains arc. Distinct from Host of Chains (no hop).",
        mag=20, duration=8, cost=18, life=8.0, behaviors=["weave"], material="alloy",
    ),
    S(
        "HumbleEchoTwin", "Echo Twin", "Phasics", "vault", "",
        "phase",
        "A flickering construct that hops toward prey and ticks a radius — your outline, one second late. Phase here means skipped frames, not an engine collision flag. Extra emitters deepen the echo, not a second body.",
        mag=16, duration=8, cost=20, life=8.0, behaviors=["wraith"], material="prismatic_solvent",
    ),
    S(
        "HumbleHexjitter", "Hexjitter", "Entropy", "vault", "",
        "contact",
        "Payload tag: misfortune rides whatever delivery it sockets onto. Raises Overheat misfire risk on the victim's next few shots and may crackle TriggerChaos while the branch is live. Dual-cast onto Flight. Distinct from Wildmagic (that mutates you).",
        mag=8, duration=8, cost=12, life=8.0, behaviors=["wildmagic"],
        hazard="Arc_Hazd_Wildmagic", material="slime",
    ),
    S(
        "HumbleBlackoutDome", "Blackout Dome", "Photonics", "vault", "",
        "dazzle",
        "A thrown volume where optics go to static and HUDs drop. Field ticks dazzle; dual-cast phase and bodies inside also skip frames. Not Umbral Shroud (that rides you).",
        mag=18, area=300, duration=8, cost=16, life=8.0, behaviors=["field"],
        hazard="Arc_Hazd_Warp", material="mist",
    ),
    S(
        "HumblePhotonicEdge", "Lumenblade", "Photonics", "vault", "",
        "contact",
        "A hard-light disc that spends arcane to phase-slash through a body and keep going. Energy is 1/2 m v^2 + spin. Dual-cast imbue so bash swings also cut as light. Not Whitefire Edge (hard-light melee coat).",
        mag=26, duration=0, cost=16, life=3.5, behaviors=["saw", "pierce"], material="mist",
    ),
    S(
        "HumbleBeadstorm", "Beadstorm", "Pyrolysis", "vault", "",
        "contact",
        "A handful of fused beads on a high-arc fuse. Overlay keeps the parent mesh; hits peel links until the compressed spell Fire()s. Dual-cast frost / iron / luck beads by hanging Cryonics, Synthetics, or Wildmagic on the same SPEL.",
        mag=20, area=240, duration=0, cost=16, life=5.0, behaviors=["lobbing_grenade", "cluster"],
        hazard="Arc_Hazd_LobbingGrenade", material="ember",
    ),
    S(
        "HumbleSlimepail", "Slimepail", "Osmotics", "vault", "",
        "decay",
        "Lost Magic base. Hurls a bucket-glob of living solvent. It falls under density, splashes, and clings; nearby slime merges. Extra projectiles pack into one thicker mass. Distinct from Arcane Sludge only in the dump — this is a thrown vessel, not a stream.",
        mag=26, area=0, duration=0, cost=16, life=8.0, behaviors=["liquid"], material="sludge",
    ),
    S(
        "HumbleBlackexhale", "Blackexhale", "Abyssal", "vault", "",
        "decay",
        "Lost Magic base. Hold builds breath pressure, release a short dense cone of tar-vapor. Dual-cast payloads are the element. Collapse dumps leftover and plants a haze. Not Dragon Breath (that is Pyrolysis fire).",
        mag=28, duration=0, cost=20, life=3.5, behaviors=["dragon_breath"], material="tar",
    ),
    S(
        "HumbleSerpentcloak", "Serpentcloak", "Bindings", "vault", "",
        "decay",
        "Lost Magic base. An aura of writhing coils that rides you. Hostiles in the radius take kinetic DPS plus dual-cast payloads. Recast replaces. Distinct from Shade Grip (thrown arms) — this stays on the caster.",
        mag=16, area=220, duration=10, cost=16, life=10.0, behaviors=["cloak", "tendril"],
        material="alloy",
    ),
    S(
        "HumbleBastion", "Bastion", "Bindings", "vault", "",
        "fortify",
        "Lost Magic base. A denser timed plate with a short native parry window. Catch, restore, redirect. More budget than Hardlight so a burst still fits.",
        mag=50, duration=1, cost=18, life=8.0, behaviors=["ward"], material="alloy",
    ),
    S(
        "HumbleBeesting", "Beesting", "Osmotics", "vault", "",
        "decay",
        "Lost Magic base. A burst of latching drones that drain and heat the Conduit while they live. The heat is the drawback of keeping them in the world. Extra emitters are extra seekers that divide essence.",
        mag=12, duration=8, cost=18, life=8.0, behaviors=["parasite"], material="sludge",
    ),
    S(
        "HumbleToadaura", "Toadaura", "Abyssal", "vault", "",
        "decay",
        "Lost Magic base. A clinging toad-god haze that rides you. Hostiles in the radius take solvent DPS; dual-cast a pyro payload and the cloud flashes. Recast replaces.",
        mag=18, area=240, duration=10, cost=18, life=10.0, behaviors=["cloak"], material="tar",
    ),
    S(
        "HumbleWailoffate", "Wail of Fate", "Entropy", "vault", "",
        "contact",
        "Lost Magic trigger. Socket on OnKill / OnImpact; a root tap no-ops. Dual-cast hangs it on any live delivery. Fire() opens a short chaos wail at the hanging origin — wild fork plus a pulse. Distinct from Tableflip (encounter surge) and Hexjitter (victim unluck).",
        mag=16, area=280, duration=0, cost=16, life=3.5, behaviors=["storm", "wildmagic"],
        hazard="Arc_Hazd_Wildmagic", material="slime",
    ),
    S(
        "HumbleGrimharvest", "Grimharvest", "Entropy", "vault", "",
        "decay",
        "Lost Magic trigger. Socket on OnKill; a root tap no-ops. Dual-cast hangs it. On Fire, harvest kinetic and residual arcane into PotentialEnergy and open a viscous slow field. Allies are never siphoned unless Risk Mode.",
        mag=14, duration=6, cost=14, life=6.0, behaviors=["energy_leach"], material="slime",
    ),
    S(
        "HumbleSkullfuse", "Skullfuse", "Entropy", "vault", "",
        "contact",
        "Lost Magic trigger. Socket on OnBreak / OnKill; a root tap no-ops. The hanging shot ruptures into fragment skulls that DIVIDE the parent's energy. Distinct from Cluster Bomb only in the cue — same rupture math.",
        mag=18, area=200, duration=0, cost=16, life=3.5, behaviors=["cluster_bomb"],
        hazard="Arc_Hazd_ClusterBomb", material="slime",
    ),
    S(
        "HumbleAfterclot", "Afterclot", "Vitalics", "vault", "",
        "wielder",
        "Lost Magic trigger. Socket on OnImpact; a root tap no-ops. Dual-cast hangs a clotting pin at the hit: they can be shot, they cannot leave. Collapse is the leftover yank becoming a blast.",
        mag=16, duration=6, cost=14, life=6.0, behaviors=["restrain"], material="gel",
    ),
    S(
        "HumbleYawp", "Yawp", "Tactics", "vault", "",
        "dazzle",
        "Lost Magic trigger. Socket on WhenHurt / OnSpawn; a root tap no-ops. Fire() is a shout-pulse that taxes optics and spikes aggression in the radius (frenzy hold). Distinct from Shockfront (that is a base wave you throw).",
        mag=18, area=300, duration=4, cost=12, life=4.0, behaviors=["storm", "frenzy"],
        material="gel",
    ),
    S(
        "HumbleWarningshout", "Hailshot Cue", "Tactics", "battle", "",
        "dazzle",
        "Battle trigger. Socket on WhenHurt / OnSpawn; a root tap no-ops. Fire() marks threats in a short pulse of glare so the next volley tracks. Distinct from Sidestep (that is a base lunge).",
        mag=10, area=260, duration=3, cost=10, life=4.0, behaviors=["storm"],
        material="iron", kind="maneuver",
    ),
    S(
        "HumbleNightfall", "Blackout Drop", "Tactics", "battle", "",
        "dazzle",
        "Battle trigger. Socket on OnImpact; a root tap no-ops. Fire() drops a local blackout field at the hanging origin. Distinct from Blackout Dome (that is a base you throw).",
        mag=14, area=300, duration=6, cost=14, life=6.0, behaviors=["storm"],
        material="iron", kind="siege",
    ),
    S(
        "HumbleUnluck", "Unluck", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a misfortune-glyph on the floor. The first hostile to arm it eats a wildmagic misfire on their next few shots. Distinct from Hexjitter (Lost payload tag) and Wildmagic (your overheat).",
        mag=8, area=160, duration=12, cost=12, life=12.0, behaviors=["mine", "wildmagic"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleSnowblind", "Snowblind", "Runics", "rune", "",
        "dazzle",
        "Ground trigger. Etch a stare-glyph on the floor. Proximity dumps glare-and-rime at whoever armed it. Distinct from Starprick (Illumination payload).",
        mag=16, area=200, duration=12, cost=12, life=12.0, behaviors=["mine"],
        hazard="Arc_Hazd_Mine", material="slush", kind="glyph",
    ),
    S(
        "HumbleLastrays", "Last Rays", "Illumination", "illumination", "",
        "dazzle",
        "Illumination trigger. Socket on OnKill; a root tap no-ops. Fire() dumps a dying-star bloom at the corpse. Distinct from Meteoric Gleam (that is a base volley).",
        mag=28, area=260, duration=0, cost=18, life=3.5, behaviors=["storm", "bloom"],
        material="mist", kind="star",
    ),
    # --- Rune Magic expansion (all floor triggers) ---
    S(
        "HumbleOathglyph", "Oathglyph", "Runics", "rune", "",
        "wielder",
        "Ground trigger. Etch a vow-glyph on the floor. The first hostile to arm it is pinned by gravitic oath-tines — they can be shot, they cannot leave. Distinct from Afterclot (impact pin) — the floor holds the vow.",
        mag=18, area=160, duration=12, cost=16, life=12.0, behaviors=["mine", "restrain"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleBrotherblade", "Brotherblade", "Runics", "rune", "",
        "contact",
        "Ground trigger. A watching rune that ticks a twin-edge cut at whoever enters range — ally-shaped warhead, not a bash imbue. Starve it and leftover charge is the blast.",
        mag=20, duration=10, cost=18, life=10.0, behaviors=["turret", "charged_runes"],
        hazard="Arc_Hazd_Turret", material="alloy", kind="watch",
    ),
    S(
        "HumbleBrittlemark", "Brittlemark", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a fracture-glyph. Proximity dumps a shatter warhead that DIVIDES leftover into fragments. Distinct from Skullfuse (break trigger) — this is a floor sketch.",
        mag=22, area=180, duration=12, cost=16, life=12.0, behaviors=["mine", "cluster"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleBoreasmark", "Boreasmark", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a winter-glyph. When it trips, packed slush and a terrain dump crack the floor cold. Groundburst if the hanging shot kisses geom first.",
        mag=28, area=200, duration=12, cost=18, life=12.0, behaviors=["mine", "groundburst"],
        hazard="Arc_Hazd_Mine", material="slush", kind="glyph",
    ),
    S(
        "HumbleGiftcurse", "Giftcurse", "Runics", "rune", "",
        "contact",
        "Ground trigger. A bait-glyph. The first hostile to arm it eats a wildmagic misfire gift on their next shots. Distinct from Unluck (plain misfortune) and Hexjitter (payload tag).",
        mag=10, area=160, duration=12, cost=14, life=12.0, behaviors=["mine", "wildmagic"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleFlurryglyph", "Flurryglyph", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a flake-storm glyph. Proximity forks the warhead into children of the same spell that DIVIDE the budget. Distinct from Needle Volley (thrown gear).",
        mag=14, area=180, duration=12, cost=16, life=12.0, behaviors=["mine", "forking"],
        hazard="Arc_Hazd_Mine", material="slush", kind="glyph",
    ),
    S(
        "HumbleFreezefogRune", "Freezefog Rune", "Runics", "rune", "",
        "slow",
        "Ground trigger. Etch a fog-glyph. Proximity opens a cryo volume that ticks chill and slows sprint. Distinct from Boreasmark (terrain crack) — this is a place of vapor.",
        mag=16, area=280, duration=12, cost=16, life=12.0, behaviors=["mine", "field"],
        hazard="Arc_Hazd_Mine", material="slush", kind="glyph",
    ),
    S(
        "HumbleHoofcharm", "Hoofcharm", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a trip-glyph. Proximity dumps a shove along the glyph's face — bodies stumble, not a Boostpack lunge. Distinct from Sidestep (self shove).",
        mag=18, area=160, duration=12, cost=12, life=12.0, behaviors=["mine", "push"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleTupilakGrip", "Tupilak Grip", "Runics", "rune", "",
        "decay",
        "Ground trigger. A watching rune that latches and siphons kinetic plus residual arcane into PotentialEnergy. Distinct from Grudge Edge (spite stack) — this drinks motion.",
        mag=16, duration=10, cost=16, life=10.0, behaviors=["turret", "energy_leach"],
        hazard="Arc_Hazd_Turret", material="slime", kind="watch",
    ),
    S(
        "HumblePackmark", "Packmark", "Runics", "rune", "",
        "dazzle",
        "Ground trigger. Etch a howl-glyph. Proximity spikes aggression in the arm radius (frenzy hold) and taxes optics. Distinct from Yawp (WhenHurt shout).",
        mag=14, area=240, duration=12, cost=14, life=12.0, behaviors=["mine", "frenzy"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleHeroSteel", "Hero Steel", "Runics", "rune", "",
        "fortify",
        "Ground trigger. Etch a champion-glyph. Hostiles crossing the arm pay a tax; failed crossings take contact. Distinct from Elkward (Algiz hunter mark) — this is a duelist's floor steel.",
        mag=22, area=260, duration=14, cost=18, life=14.0, behaviors=["mine", "ward"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleHodsgift", "Hodsgift", "Runics", "rune", "",
        "dazzle",
        "Ground trigger. A watching rune that ticks a blind-gift ray — Photonics dazzle on whoever enters. Starve it and leftover is the blast.",
        mag=14, duration=10, cost=14, life=10.0, behaviors=["turret", "charged_runes"],
        hazard="Arc_Hazd_Turret", material="mist", kind="watch",
    ),
    S(
        "HumbleJotunjest", "Jotunjest", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a giant's-joke glyph. Proximity dumps a heavy pulse shell — energy falls as 1/r^2. Distinct from Shockfront (muzzle wave).",
        mag=36, area=280, duration=12, cost=18, life=12.0, behaviors=["mine", "pulse"],
        hazard="Arc_Hazd_Mine", material="iron", kind="glyph",
    ),
    S(
        "HumbleLokigift", "Lokigift", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a trickster-glyph. The first hostile to arm it eats a wild fork on their next shots — chaos dressed as a gift. Distinct from Giftcurse (bait misfire) and Tableflip (encounter table).",
        mag=12, area=160, duration=12, cost=14, life=12.0, behaviors=["mine", "wildmagic"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    S(
        "HumbleHearthmark", "Hearthmark", "Runics", "rune", "",
        "fortify",
        "Ground trigger. Etch a hearth-glyph. Proximity opens a warm standing volume — comfort field for allies, heat tax for hostiles. Not a self cloak.",
        mag=14, area=260, duration=14, cost=14, life=14.0, behaviors=["mine", "field"],
        hazard="Arc_Hazd_Mine", material="ember", kind="glyph",
    ),
    S(
        "HumbleMosquitobane", "Mosquitobane", "Runics", "rune", "",
        "contact",
        "Ground trigger. Etch a swarm-banish glyph. Proximity dumps a tight pulse of micro-shrapnel that clears tiny seekers and taxes soft tissue. Distinct from Beesting (latching drones).",
        mag=12, area=200, duration=12, cost=10, life=12.0, behaviors=["mine", "pulse"],
        hazard="Arc_Hazd_Mine", material="alloy", kind="glyph",
    ),
    # --- Wardlight expansion ---
    S(
        "HumbleChariotWake", "Blaze Wake", "Photonics", "wardlight", "",
        "arc",
        "A rolling shockwave of white fire along look — the chariot is the shell, not a Boostpack. Pulse hits once as it passes; dual-cast hangs a lingering glare field at the far edge. Distinct from Wake Thrust (suit thrust).",
        mag=34, area=380, duration=4, cost=22, life=4.0, behaviors=["pulse", "field"],
        hazard="Arc_Hazd_Warp", material="ember",
    ),
    S(
        "HumbleHeavenlyCrown", "High Glare", "Photonics", "wardlight", "",
        "dazzle",
        "A taller hard-light diadem that rides you. Hostiles in the radius take accuracy tax and a Photonics sear tick. Recast replaces. Distinct from Glare Ring (smaller ring) — this is the high seat.",
        mag=20, area=260, duration=12, cost=20, life=12.0, behaviors=["cloak"], material="mist",
    ),
    S(
        "HumbleQuintessence", "Ether Distill", "Photonics", "wardlight", "",
        "fortify",
        "Payload tag: embeds a fifth-essence node on the live shot. Charge accumulates; OnImpact Burst is a Photonics dazzle AoE. Dual-cast onto any delivery. Distinct from Seal of Fortitude (parry node).",
        mag=18, duration=8, cost=14, life=8.0, behaviors=["charged_runes"],
        hazard="Arc_Hazd_ChargedRunes", material="mist", kind="seal",
    ),
    S(
        "HumbleGreaterSanctuary", "Wide Ward", "Runics", "wardlight", "",
        "fortify",
        "A larger floor ward than Bulkhead Seal: thicker DEST boundary, longer arm, same Will/EM tax to cross. Failed crossings take Photonics contact. Distinct from Borderseal (checkpoint ward).",
        mag=28, area=480, duration=16, cost=32, life=16.0, behaviors=["field", "ward"],
        hazard="Arc_Hazd_Warp", material="mist", kind="seal",
    ),
    # --- Battle expansion ---
    S(
        "HumbleHobble", "Pin Tine", "Tactics", "battle", "",
        "wielder",
        "Pins a limb or landing gear between gravitic tines. They can be shot; they cannot leave. Dual-cast onto a bolt so the hit is the pin. Distinct from Afterclot (impact clot) and Tinepin (dice pin).",
        mag=16, duration=8, cost=14, life=8.0, behaviors=["restrain"], material="iron", kind="maneuver",
    ),
    S(
        "HumbleSpurkick", "Spurkick", "Tactics", "battle", "",
        "contact",
        "A shove along look aimed at an allied construct or tagged body — accelerates them, not you. Dual-cast onto pulse so the shell carries the spur. Distinct from Sidestep (self shove).",
        mag=18, duration=0, cost=12, life=3.5, behaviors=["push"], material="iron", kind="maneuver",
    ),
    S(
        "HumbleMassPlate", "Mass Plate", "Tactics", "battle", "",
        "fortify",
        "A wide timed plate shared with nearby tagged allies. Catch, restore, redirect. More budget than Hardlight so a burst still fits the group. Distinct from Marching Plate (walking DEST wall).",
        mag=44, duration=1, cost=20, life=8.0, behaviors=["ward"], material="alloy", kind="siege",
    ),
    S(
        "HumbleSharecut", "Sharecut", "Tactics", "battle", "",
        "mend",
        "Drains a slice of your essence into a repair pulse on a tagged ally or construct — overflow becomes a short corruption DOT on the donor if you overpay. Distinct from Mainspring (machine wind).",
        mag=28, duration=4, cost=16, life=4.0, behaviors=["repair"], material="gel", kind="maneuver",
    ),
    S(
        "HumbleWrestwind", "Gust Pry", "Tactics", "battle", "",
        "contact",
        "A muzzle shell that shoves as it expands — pulse once, then leftover push along aim. Dual-cast frost and the front skins brittle. Distinct from Shockfront (damage wave without the shove stack).",
        mag=28, area=360, duration=0, cost=18, life=3.5, behaviors=["pulse", "push"], material="mist", kind="maneuver",
    ),
    S(
        "HumbleSuddenDawn", "Flarebreak", "Tactics", "battle", "",
        "dazzle",
        "A thrown glare volume that blooms hard light at the aim point. Field ticks dazzle; dual-cast pyro and the dawn flashes. Distinct from Nightfall (blackout trigger).",
        mag=20, area=300, duration=6, cost=16, life=6.0, behaviors=["field"],
        hazard="Arc_Hazd_Warp", material="mist", kind="siege",
    ),
    S(
        "HumbleWatchfulMoon", "Moonshaft", "Tactics", "battle", "",
        "dazzle",
        "A standing silver volume that marks hostiles for the next volley — optics tax, not a self shroud. Distinct from Warning Shout (WhenHurt pulse).",
        mag=14, area=320, duration=10, cost=14, life=10.0, behaviors=["field"],
        hazard="Arc_Hazd_Warp", material="mist", kind="siege",
    ),
    S(
        "HumbleBattlespeech", "Battlespeech", "Tactics", "battle", "",
        "fortify",
        "An aura that rides you: allies in the radius get a short fortify tick; hostiles take a morale tax. Recast replaces. Distinct from Sharecut (one repair pulse).",
        mag=12, area=280, duration=12, cost=16, life=12.0, behaviors=["cloak"], material="gel", kind="maneuver",
    ),
    S(
        "HumbleReposition", "Slide Order", "Tactics", "battle", "",
        "boost",
        "A longer Sidestep: bodily shove on you or a tagged ally along look, fails through walls. Dual-cast onto dash so the exit is sideways. Extra emitters add bodies, not distance.",
        mag=14, duration=1, cost=12, life=4.0, behaviors=["dash", "push"], material="gel", kind="maneuver",
    ),
    S(
        "HumbleHolyGround", "Claimed Deck", "Tactics", "battle", "",
        "fortify",
        "Claims a patch of floor: hostiles crossing pay a tax; failed crossings take Photonics contact. Distinct from Bulkhead Seal (place ward) — this is a battle line.",
        mag=18, area=320, duration=12, cost=20, life=12.0, behaviors=["field", "ward"],
        hazard="Arc_Hazd_Warp", material="mist", kind="siege",
    ),
    S(
        "HumbleInstantFort", "Instant Redoubt", "Tactics", "battle", "",
        "fortify",
        "Dumps leftover into a standing earthwork volume — difficult terrain and cover-shaped DEST. Groundburst if the hanging shot kisses geom first. Distinct from Foxhole (line trench).",
        mag=22, area=300, duration=12, cost=22, life=12.0, behaviors=["field", "groundburst"],
        hazard="Arc_Hazd_Well", material="iron", kind="siege",
    ),
    S(
        "HumbleOutflank", "Outflank", "Tactics", "battle", "",
        "contact",
        "Payload tag: seeking lock plus angular steer on the hanging shot so the next volley prefers flank angles. Dual-cast onto Flight. Allies are never locked.",
        mag=10, duration=6, cost=12, life=6.0, behaviors=["seeking"], material="iron", kind="maneuver",
    ),
    S(
        "HumbleCostlyVictory", "Pyrrhic Bloom", "Tactics", "battle", "",
        "contact",
        "Battle trigger. Socket on OnKill; a root tap no-ops. Fire() dumps leftover as a bloom at the corpse — you paid, the field pays back. Distinct from Last Rays (star bloom).",
        mag=24, area=240, duration=0, cost=16, life=3.5, behaviors=["bloom"], material="iron", kind="siege",
    ),
    S(
        "HumbleFumblehex", "Fumblehex", "Tactics", "battle", "",
        "contact",
        "Battle trigger. Socket on OnImpact; a root tap no-ops. Fire() hangs misfortune on the victim's next shots — wildmagic misfire, not your Overheat. Distinct from Hexjitter (Lost payload).",
        mag=10, duration=8, cost=12, life=8.0, behaviors=["wildmagic"],
        hazard="Arc_Hazd_Wildmagic", material="slime", kind="maneuver",
    ),
    S(
        "HumbleMassHobble", "Mass Pin", "Tactics", "battle", "",
        "wielder",
        "Battle trigger. Socket on OnImpact; a root tap no-ops. Fire() pins nearby hostiles with gravitic tines in a short radius. Distinct from Hobble (root form pin).",
        mag=14, area=200, duration=6, cost=16, life=6.0, behaviors=["restrain"], material="iron", kind="maneuver",
    ),
    # --- Clockwork expansion ---
    S(
        "HumbleFistIron", "Iron Knuckle", "Clockwork", "clockwork", "",
        "contact",
        "Construct type. Coats the Conduit bash in wound-steel. Hits dump kinetic into DEST integrity on machines; meat gets a shove. Dual-cast onto saw so the disc is the fist.",
        mag=28, duration=10, cost=14, life=10.0, behaviors=["imbue"], material="alloy", kind="construct",
    ),
    S(
        "HumbleAnimateConstruct", "Wind-Up Ally", "Clockwork", "clockwork", "",
        "fortify",
        "Construct type. A parked seeker that wakes as an allied machine with a DEST budget. Extra emitters deepen one body, not a swarm. Break dumps leftover as shrapnel. Distinct from Clockunion (dock share).",
        mag=20, duration=12, cost=22, life=12.0, behaviors=["drone"],
        hazard="Arc_Hazd_Turret", material="alloy", kind="construct",
    ),
    S(
        "HumbleFindFlaw", "Flawmark", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. Payload tag: hits do not stop the round — energy bleed, armor ignore, multi-hit. Dual-cast onto any bolt. Distinct from Pierce (contact shape) — this is the flaw scan.",
        mag=12, duration=0, cost=12, life=3.5, behaviors=["piercing"], material="alloy", kind="gear",
    ),
    S(
        "HumbleMachineLoad", "Payload Wind", "Clockwork", "clockwork", "",
        "wielder",
        "Construct type. Pins a hostile inside their own mass budget — joints seize under load. Dual-cast onto a bolt. Distinct from Seizure Plate (lock armor) — this is weight, not a key.",
        mag=18, duration=8, cost=16, life=8.0, behaviors=["restrain"], material="alloy", kind="construct",
    ),
    S(
        "HumbleArmoredHeart", "Core Plate", "Clockwork", "clockwork", "",
        "fortify",
        "Construct type. A wound-steel plate over the chest: catch, restore, redirect. Distinct from Clockshell (mainspring return) and Gear Ward (teeth).",
        mag=40, duration=1, cost=16, life=8.0, behaviors=["ward"], material="alloy", kind="construct",
    ),
    S(
        "HumbleClockspin", "Clockspin", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. Charged programmable spin on the hanging shot — tighten / unwind / orbital. Stacks with homing. Dual-cast onto Magma hangs as flavor. Distinct from Flight Spiral (simpler corkscrew).",
        mag=14, duration=0, cost=12, life=3.5, behaviors=["spirally"], material="alloy", kind="gear",
    ),
    S(
        "HumbleGremlins", "Cogmites", "Clockwork", "clockwork", "",
        "decay",
        "Construct type. A burst of latching machine-mites that drain DEST and heat the Conduit while they live. Extra emitters are extra seekers that divide essence. Distinct from Beesting (solvent).",
        mag=12, duration=8, cost=18, life=8.0, behaviors=["parasite"], material="alloy", kind="construct",
    ),
    S(
        "HumbleCatapult", "Gearfling", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. High-arc ballistic fuse on a wound-steel mass. Overlay keeps the parent mesh; fuse Fire()s the compressed spell. Dual-cast frost / iron by hanging Cryonics or Synthetics.",
        mag=26, area=220, duration=0, cost=16, life=5.0, behaviors=["lobbing_grenade"],
        hazard="Arc_Hazd_LobbingGrenade", material="alloy", kind="gear",
    ),
    S(
        "HumbleRobeshards", "Shard Mantle", "Clockwork", "clockwork", "",
        "fortify",
        "Gear type. A timed plate that spends a caught volley back as fragment shards that DIVIDE the parent's energy. Miss the timing and it is just a hit.",
        mag=36, duration=1, cost=18, life=8.0, behaviors=["ward", "cluster"], material="alloy", kind="gear",
    ),
    S(
        "HumbleTimelessEngine", "Tick Reservoir", "Clockwork", "clockwork", "",
        "slow",
        "Horology type. A placed field of stored ticks — bottled time you plant, not a bubble that rides you. Distinct from Timeflask (thrown flask) and Clockveil (self).",
        mag=20, area=300, duration=10, cost=26, life=10.0, behaviors=["field", "slowtime"],
        hazard="Arc_Hazd_Warp", material="alloy", kind="horology",
    ),
    S(
        "HumbleCloudCogs", "Cogcloud", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. A shell of toothed fragments that expands from the muzzle and hits once as it passes. Energy falls as 1/r^2. Distinct from Cogstorm (thrown chaos balls).",
        mag=22, area=340, duration=0, cost=16, life=3.5, behaviors=["pulse"], material="alloy", kind="gear",
    ),
    S(
        "HumbleCallHunter", "Seek Round", "Clockwork", "clockwork", "",
        "contact",
        "Construct type. A seeker that homes at a capped turn rate and detonates on contact. Distinct from Animate Construct (parked ally) — this is the hunt round.",
        mag=24, duration=8, cost=20, life=8.0, behaviors=["drone"],
        hazard="Arc_Hazd_Turret", material="alloy", kind="construct",
    ),
    S(
        "HumbleHellforging", "Furnace Brand", "Clockwork", "clockwork", "",
        "decay",
        "Steam type. Hurls a furnace-glob of living liquid iron. It falls under density, splashes, and clings. Extra projectiles pack into one thicker mass. Distinct from Furnace Vent (pressure pulse).",
        mag=30, duration=0, cost=18, life=8.0, behaviors=["liquid"], material="ember", kind="steam",
    ),
    S(
        "HumbleSphereOrder", "Order Globe", "Clockwork", "clockwork", "",
        "fortify",
        "Horology type. A standing volume where chaos misfires damp and Construct ticks stabilize. Dual-cast an element and the sphere carries it. Distinct from Timeless Engine (stored ticks).",
        mag=16, area=300, duration=10, cost=18, life=10.0, behaviors=["field"],
        hazard="Arc_Hazd_Warp", material="alloy", kind="horology",
    ),
    S(
        "HumbleRepairMetal", "Alloy Mend", "Clockwork", "clockwork", "",
        "mend",
        "Construct type. Directed repair on machines and DEST — tissue no-ops. Overflow becomes a short corruption DOT on the donor machine if you overheal. Distinct from Mainspring (wind a parked drone).",
        mag=36, duration=6, cost=14, life=6.0, behaviors=["repair"], material="alloy", kind="construct",
    ),
    S(
        "HumbleMachineSacrifice", "Chassis Rupture", "Clockwork", "clockwork", "",
        "contact",
        "Construct trigger. Socket on OnBreak; a root tap no-ops. Fire() ruptures the hanging machine shot into fragment munitions that DIVIDE remaining PE. Distinct from Skullfuse (skull cue).",
        mag=20, area=200, duration=0, cost=16, life=3.5, behaviors=["cluster_bomb"],
        hazard="Arc_Hazd_ClusterBomb", material="alloy", kind="construct",
    ),
    S(
        "HumbleOverclock", "Servo Race", "Clockwork", "clockwork", "",
        "slow",
        "Construct type. Payload tag: a directed haste-halt on machine hearts — servos race then seize. Dual-cast onto Tick Halt. Distinct from Heartstop (full halt) and Synthetics Overclock (your body).",
        mag=16, duration=5, cost=12, life=5.0, behaviors=["stun"], material="alloy", kind="construct",
    ),
    S(
        "HumbleTireless", "Unflagging Spring", "Clockwork", "clockwork", "",
        "fortify",
        "Horology type. A mainspring film that refuses fatigue — DEST keeps ticking while the film lasts. Dual-cast hangs it on a tagged ally. Distinct from Armored Shell (plate) and Armored Heart (core ward).",
        mag=14, duration=12, cost=12, life=12.0, behaviors=["cloak"], material="alloy", kind="horology",
    ),
    S(
        "HumbleAbsCommand", "Halt Edict", "Clockwork", "clockwork", "",
        "slow",
        "Construct type. A spoken halt that freezes machine wills in a short radius — servos lock, drones park. Meat gets a stagger. Distinct from Tick Halt (one hanging shot) and Heartstop (single-core kill).",
        mag=18, area=240, duration=6, cost=18, life=6.0, behaviors=["stun", "field"],
        hazard="Arc_Hazd_Warp", material="alloy", kind="construct",
    ),
    S(
        "HumbleMachinesoul", "Chassis Host", "Clockwork", "clockwork", "",
        "boost",
        "Construct type. You host a parked chassis — Host rides the alloy body until break. Overflow dumps as a short repair tick on the shell. Distinct from Clockunion (field marriage) and Animate Construct (parked ally).",
        mag=22, duration=12, cost=20, life=12.0, behaviors=["host"], material="alloy", kind="construct",
    ),
    S(
        "HumbleMachinespeech", "Alloy Handshake", "Clockwork", "clockwork", "",
        "contact",
        "Construct type. Payload tag: a pulse that marks machines for the next volley and opens a short targeting handshake. Dual-cast onto Flight. Distinct from Analyze Device (strip integrity) and Find the Flaw (weakpoint).",
        mag=10, duration=6, cost=10, life=6.0, behaviors=["pulse"], material="alloy", kind="construct",
    ),
    S(
        "HumbleImbueGear", "Socket Charge", "Clockwork", "clockwork", "",
        "contact",
        "Construct type. Payload tag: hang a live effect on a machine or munition so the next Fire() carries it. Dual-cast onto any bolt. Distinct from Charged Runes (Synthetics etch) and Mainspring (rewind a drone).",
        mag=14, duration=8, cost=14, life=8.0, behaviors=["imbue"], material="alloy", kind="construct",
    ),
    S(
        "HumbleAnalyzeDevice", "Integrity Probe", "Clockwork", "clockwork", "",
        "contact",
        "Construct type. Payload tag: strips a machine's integrity and reads DEST into your reservoir. Dual-cast onto Flight. Distinct from Find the Flaw (mark only) and Extract (flora/loot).",
        mag=12, duration=0, cost=12, life=3.5, behaviors=["extract", "energy_leach"], material="alloy", kind="construct",
    ),
    S(
        "HumbleGodchains", "Lawbind Links", "Clockwork", "clockwork", "",
        "contact",
        "Horology type. Divine-law chains that bind constructs and meat alike — Host of Chains delivery with alloy ticks. Distinct from Bindsteel (rune trigger) and Clockunion (soft marriage).",
        mag=24, duration=8, cost=22, life=8.0, behaviors=["host_of_chains"],
        hazard="Arc_Hazd_HostOfChains", material="alloy", kind="horology",
    ),
    S(
        "HumbleCosmicWheel", "Escapement Orbit", "Clockwork", "clockwork", "",
        "slow",
        "Horology type. Rewinds local tick rate in a volume — SlowTime field with a gravitic tug toward the hub. Distinct from Chronoskip (dash skip) and Timeless Engine (stored ticks).",
        mag=20, area=320, duration=8, cost=24, life=8.0, behaviors=["slowtime", "pull"],
        hazard="Arc_Hazd_Warp", material="alloy", kind="horology",
    ),
    S(
        "HumblePowerRestore", "Restore Cant", "Clockwork", "clockwork", "",
        "mend",
        "Construct type. A spoken restore that repairs DEST in a short radius — machines first, tissue last. Dual-cast blooms a second mend tick. Distinct from Repair Metal (directed single) and Mass Repair (wider).",
        mag=40, area=200, duration=4, cost=18, life=6.0, behaviors=["repair", "bloom"],
        hazard="Arc_Hazd_Warp", material="alloy", kind="construct",
    ),
    # --- Illumination expansion ---
    S(
        "HumbleSilhouette", "Cutout Flash", "Illumination", "illumination", "",
        "dazzle",
        "Payload tag: a cheap optics-and-inner-ear flash on whatever delivery it sockets. Dual-cast onto any bolt. Distinct from Starprick (stellar pin) — this is the cut-out shape.",
        mag=8, area=100, duration=3, cost=6, life=4.0, behaviors=[], material="mist", kind="shadow",
    ),
    S(
        "HumbleShadebite", "Umbra Tooth", "Illumination", "illumination", "",
        "contact",
        "Shadow type. A close-range umbra tooth that snaps and leaches. Dual-cast pierces. Distinct from Shade Grip (arms) and Slither (thrown sheet).",
        mag=20, duration=0, cost=12, life=3.5, behaviors=["maw", "energy_leach"], material="tar", kind="shadow",
    ),
    S(
        "HumbleShadeblind", "Umbra Blank", "Illumination", "illumination", "",
        "dazzle",
        "Shadow type. A thrown optics-kill in the umbra — field ticks dazzle. Dual-cast cloak and you cut out for a beat. Distinct from Silhouette (payload flash) and Snowblind (whiteout trigger).",
        mag=14, area=220, duration=5, cost=12, life=5.0, behaviors=["field"],
        hazard="Arc_Hazd_Warp", material="tar", kind="shadow",
    ),
    S(
        "HumbleSolflare", "Hard Noon", "Illumination", "illumination", "",
        "dazzle",
        "Star type. A hard stellar flare at the aim point — field ticks dazzle and a pyro flash. Distinct from Starfall (meteors), Sudden Dawn (battle glare), and Lumen Orb (held light).",
        mag=28, area=360, duration=4, cost=22, life=4.0, behaviors=["field", "bloom"],
        hazard="Arc_Hazd_Warp", material="mist", kind="star",
    ),
    S(
        "HumbleGuidingStar", "Star Path", "Illumination", "illumination", "",
        "contact",
        "Payload tag: target lock plus angular steer on any ranged shot. Never locks allies. Dual-cast onto Flight. Distinct from Outflank (flank preference) — this is the star path.",
        mag=10, duration=6, cost=12, life=6.0, behaviors=["seeking"], material="mist", kind="star",
    ),
    S(
        "HumbleSlither", "Tar Ribbon", "Illumination", "illumination", "",
        "decay",
        "Shadow type. Hurls a living tar-ribbon that falls under density and clings. Extra projectiles pack into one thicker mass. Distinct from Shade Grip (arms) — this is a thrown sheet.",
        mag=22, duration=0, cost=16, life=8.0, behaviors=["liquid"], material="tar", kind="shadow",
    ),
    S(
        "HumbleCompellingFate", "Fate Snag", "Illumination", "illumination", "",
        "contact",
        "Payload tag: misfortune rides the hanging shot — wildmagic misfire risk on the victim's next few shots. Dual-cast onto Flight. Distinct from Flickering Fate (phase flicker).",
        mag=10, duration=8, cost=12, life=8.0, behaviors=["wildmagic"],
        hazard="Arc_Hazd_Wildmagic", material="mist", kind="star",
    ),
    S(
        "HumbleShadowTrove", "Umbra Cache", "Illumination", "illumination", "",
        "phase",
        "Shadow type. A thrown volume of borrowed night where optics drop and dual-cast payloads tick. Distinct from Umbral Shroud (self aura) and Blackout Dome (Photonics).",
        mag=16, area=280, duration=8, cost=16, life=8.0, behaviors=["field"],
        hazard="Arc_Hazd_Warp", material="tar", kind="shadow",
    ),
    S(
        "HumbleBlackHand", "Null Palm", "Illumination", "illumination", "",
        "wielder",
        "Shadow type. A ring of umbral grips around the caster. Each tip seeks, latches, squeezes, and drains. Extra projectiles add arms. Distinct from Shade Grip only in the cue — denser, shorter.",
        mag=20, duration=6, cost=20, life=6.0, behaviors=["tendril"], material="tar", kind="shadow",
    ),
    S(
        "HumbleFlickeringFate", "Phase Flicker", "Illumination", "illumination", "",
        "phase",
        "Payload tag: the live shot flickers Phased Out then Phased In. Dual-cast onto any bolt. Distinct from Compelling Fate (misfortune) and Shadowphase on a generic rune.",
        mag=12, duration=0, cost=14, life=3.5, behaviors=["shadowphase"], material="mist", kind="shadow",
    ),
    S(
        "HumbleIcyGrasp", "Ether Rime", "Illumination", "illumination", "",
        "wielder",
        "Star type. Catches a limb in ether-rime and buries the hold. They can be shot; they cannot leave. Dual-cast onto flail. Distinct from Hobble (battle pin) — this is cold star ice.",
        mag=18, duration=8, cost=16, life=8.0, behaviors=["restrain"], material="slush", kind="star",
    ),
    S(
        "HumbleStarryVision", "Starseer", "Illumination", "illumination", "",
        "dazzle",
        "Star type. A standing optics volume that taxes enemy HUDs and lights the aim cone. Not a self cloak — a placed star-map field.",
        mag=12, area=300, duration=10, cost=14, life=10.0, behaviors=["field"],
        hazard="Arc_Hazd_Warp", material="mist", kind="star",
    ),
    S(
        "HumbleStarsHeart", "Stellar Core", "Illumination", "illumination", "",
        "contact",
        "Star type. A seething light sphere that pulls bodies in and drinks them. The well itself is not the wound; collisions and the drain are. Distinct from Umbral Well (dark) — this is a stellar core.",
        mag=18, area=300, duration=8, cost=24, life=8.0, behaviors=["well"],
        hazard="Arc_Hazd_Well", material="mist", kind="star",
    ),
    S(
        "HumbleSummonStar", "Call Star", "Illumination", "illumination", "",
        "dazzle",
        "Star type. A hardpoint that ticks a dazzle ray at the nearest hostile. Starve it or swap loadouts and leftover charge is the blast. Distinct from Spectrum Lance (prismatic rune).",
        mag=16, duration=10, cost=18, life=10.0, behaviors=["turret"],
        hazard="Arc_Hazd_Turret", material="mist", kind="star",
    ),
    # --- Vault extras ---
    S(
        "HumbleWebhold", "Webhold", "Bindings", "vault", "",
        "wielder",
        "Lost Magic base. A crawling mass of sticky threads that restrains as it moves. The zone is the body; anything inside is held until the mass ruptures. Distinct from Chainbind (yank threads).",
        mag=18, area=240, duration=10, cost=18, life=10.0, behaviors=["mass"], material="alloy",
    ),
    S(
        "HumbleVitriolsheet", "Vitriolsheet", "Osmotics", "vault", "",
        "decay",
        "Lost Magic base. A hanging weather of solvent that lashes and clings. Dual-cast hangs it; Fire() opens the sheet at the hanging origin. Distinct from Slimepail (thrown bucket).",
        mag=20, area=320, duration=8, cost=18, life=8.0, behaviors=["storm", "liquid"], material="sludge",
    ),
    S(
        "HumbleGravefilm", "Gravefilm", "Entropy", "vault", "",
        "decay",
        "Lost Magic base. An aura of grave-chill that rides you. Hostiles in the radius take Entropy DPS; dual-cast payloads ride the film. Recast replaces.",
        mag=16, area=200, duration=10, cost=16, life=10.0, behaviors=["cloak"], material="slime",
    ),
    S(
        "HumbleMagmabead", "Magmabead", "Pyrolysis", "vault", "",
        "contact",
        "Lost Magic base. A pressurized magma orb that stores heat and dumps on break. Field / Bounce / Homing on the same SPEL pick a flavor. Distinct from Beadstorm (fused beads).",
        mag=28, duration=8, cost=20, life=8.0, behaviors=["magma_orb"],
        hazard="Arc_Hazd_Well", material="lava",
    ),
    # Ice Wall skipped — Conduit already has Frostwall (Arc_Spell_Frostwall / Arc_Behavior_Frostwall).
    S(
        "HumbleHushfield", "Hushfield", "Atmospherics", "vault", "",
        "slow",
        "Lost Magic base. A thrown volume where optics and shout cues go to static — storm ticks a mute tax. Dual-cast hangs it. Distinct from Blackout Dome (glare).",
        mag=14, area=300, duration=8, cost=14, life=8.0, behaviors=["field", "storm"],
        hazard="Arc_Hazd_Warp", material="mist",
    ),
    S(
        "HumbleBloodlet", "Bloodlet", "Vitalics", "vault", "",
        "decay",
        "Lost Magic base. A superficial but persistent wound on living tissue. Dual-cast onto imbue or saw. Constructs no-op. Distinct from Bleedchannel (dice bash).",
        mag=10, duration=10, cost=10, life=10.0, behaviors=["imbue"], material="gel",
    ),
    S(
        "HumbleIronrain", "Ironrain", "Kinetics", "vault", "",
        "contact",
        "Lost Magic base. A volley of rigidbody mass. Damage is 1/2 m v^2; break dumps shards and a crater. Extra emitters multiply count. Distinct from Meteoric Gleam (light).",
        mag=22, area=220, duration=0, cost=20, life=3.5, behaviors=["meteorite"],
        hazard="Arc_Hazd_Well", material="iron",
    ),
    S(
        "HumbleMirrorstep", "Mirrorstep", "Phasics", "vault", "",
        "phase",
        "Lost Magic base. A flickering construct that hops toward prey one second late — your outline. Extra emitters deepen the echo. Distinct from Echo Twin only in the cue.",
        mag=14, duration=8, cost=18, life=8.0, behaviors=["wraith"], material="prismatic_solvent",
    ),
    S(
        "HumbleThornburst", "Thornburst", "Vitalics", "vault", "",
        "contact",
        "Lost Magic base. Fractures on contact into thorn fragments that DIVIDE the parent's energy. Dual-cast onto Flight. Distinct from Venom Fan (solvent).",
        mag=14, area=160, duration=0, cost=14, life=3.5, behaviors=["cluster", "pierce"], material="gel",
    ),
    S(
        "HumbleSoulleech", "Soulleech", "Entropy", "vault", "",
        "decay",
        "Lost Magic trigger. Socket on OnKill; a root tap no-ops. Fire() harvests residual arcane into PotentialEnergy. Distinct from Grimharvest (kinetic too).",
        mag=12, duration=6, cost=14, life=6.0, behaviors=["energy_leach"], material="slime",
    ),
    S(
        "HumbleBoneburst", "Boneburst", "Entropy", "vault", "",
        "contact",
        "Lost Magic trigger. Socket on OnBreak; a root tap no-ops. Fire() ruptures into bone fragments that DIVIDE remaining energy. Distinct from Skullfuse (skull cue).",
        mag=18, area=180, duration=0, cost=14, life=3.5, behaviors=["cluster_bomb"],
        hazard="Arc_Hazd_ClusterBomb", material="slime",
    ),
    S(
        "HumbleFearpulse", "Fearpulse", "Abyssal", "vault", "",
        "dazzle",
        "Lost Magic trigger. Socket on WhenHurt / OnSpawn; a root tap no-ops. Fire() is a shout-pulse that taxes optics and spikes aggression. Distinct from Yawp (battle shout).",
        mag=16, area=280, duration=4, cost=12, life=4.0, behaviors=["storm", "frenzy"], material="tar",
    ),
    S(
        "HumbleVinebind", "Vinebind", "Vitalics", "vault", "",
        "wielder",
        "Lost Magic trigger. Socket on OnImpact; a root tap no-ops. Fire() pins the target in living vine mass. Distinct from Webhold (crawling mass form).",
        mag=16, duration=8, cost=14, life=8.0, behaviors=["restrain"], material="gel",
    ),
    S(
        "HumbleAshcloud", "Ashcloud", "Pyrolysis", "vault", "",
        "decay",
        "Lost Magic trigger. Socket on OnImpact; a root tap no-ops. Fire() opens a pyro haze at the hanging origin. Distinct from Vitriolsheet (solvent rain).",
        mag=18, area=300, duration=6, cost=14, life=6.0, behaviors=["storm"], material="ember",
    ),
    S(
        "HumbleNullpulse", "Nullpulse", "Phasics", "vault", "",
        "phase",
        "Lost Magic trigger. Socket on OnImpact; a root tap no-ops. Fire() dumps a short phase pulse that taxes active fields in the radius. Distinct from Dimensional Rift (warp mouth).",
        mag=14, area=240, duration=0, cost=16, life=3.5, behaviors=["pulse", "shadowphase"],
        material="prismatic_solvent",
    ),
    # --- Munitions / close-combat Conduit options ---
    S(
        "HumbleTwinarc", "Twinarc", "Kinetics", "munitions", "",
        "contact",
        "One swing, two bodies. The pulse hits the aim target and the next nearest hostile in reach with the same roll. Dual-cast onto imbue so bash is the slash; onto saw so the disc is. Extra emitters add a third body, not a second pulse.",
        mag=22, area=160, duration=0, cost=12, life=3.5, behaviors=["pulse", "imbue"],
        material="gel",
    ),
    S(
        "HumbleBindsteel", "Bindsteel", "Kinetics", "munitions", "",
        "fortify",
        "A short native parry that also catches the incoming Flight round (or TES projectile) and holds it. Absorb / reflect / detonate are release modes on one SPEL. Dual-cast an element onto the return. Timing is the SFSE frame tick.",
        mag=20, duration=1, cost=14, life=8.0, behaviors=["ward", "catch_projectile"],
        material="iron",
    ),
    S(
        "HumbleBleedchannel", "Bleedchannel", "Vitalics", "munitions", "",
        "decay",
        "A superficial but persistent wound on living tissue. The hit is cheap; the tick is the point. One bleed per body — recast refreshes. Dual-cast onto imbue or saw. Constructs and robots no-op.",
        mag=8, duration=10, cost=10, life=10.0, behaviors=["imbue"], material="gel",
    ),
    S(
        "HumblePlatecrack", "Platecrack", "Kinetics", "munitions", "",
        "contact",
        "A single committed bash that spends leftover into DEST integrity on armored targets. Hits meat as a shove; hits plate as a peel. Dual-cast onto imbue. Magical / shielded plate shrugs unless you also hang a Synthetics payload.",
        mag=36, duration=0, cost=14, life=3.5, behaviors=["imbue"], material="iron",
    ),
    S(
        "HumbleLancesurge", "Lance Surge", "Kinetics", "munitions", "",
        "boost",
        "If you have been moving along look, the dash dumps extra 1/2 m v^2 on the first body you hit and tries to slam them. Standing still is just a lunge. Dual-cast a payload onto the wake.",
        mag=28, duration=4, cost=16, life=4.0, behaviors=["dash", "slam"], material="gel",
    ),
    S(
        "HumbleTinepin", "Tinepin", "Kinetics", "munitions", "",
        "wielder",
        "Catches a limb between gravitic tines and buries the hold in the floor. They can be shot; they cannot leave. Strength/Dex analogue is DEST stress on the pin. Dual-cast onto flail so the tether is the tines.",
        mag=18, duration=8, cost=16, life=8.0, behaviors=["restrain"], material="iron",
    ),
    # --- Fauna / solvent organism kits ---
    S(
        "HumbleSporeburst", "Sporeburst", "Osmotics", "fauna", "",
        "decay",
        "A rolling fungal body that ruptures into a spore bloom. The glob is GPU liquid; death is DeathOf motes plus a clinging haze. Dual-cast a pyro payload and the cloud flashes. Not Arcane Sludge (that clings without the burst).",
        mag=24, area=280, duration=6, cost=18, life=6.0, behaviors=["liquid", "bloom"],
        material="sludge",
    ),
    S(
        "HumbleGoldmaw", "Goldmaw", "Kinetics", "fauna", "",
        "contact",
        "A short-range bite that prefers metal. Conductive and alloy targets take the full 1/2 m v^2 plus an energy leach; flesh gets a lesser grab. Dual-cast onto flail so the core is the maw. Distinct from Horror Maw (that is a ground wound).",
        mag=32, duration=4, cost=18, life=4.0, behaviors=["energy_leach", "imbue"],
        material="iron",
    ),
    S(
        "HumbleHemofond", "Hemofond", "Osmotics", "fauna", "",
        "decay",
        "A cluster of latching fronds that drink. Each arm seeks, latches, and siphons; extra emitters add fronds. Live arms tax essence. Distinct from Shade Grip (umbral) — this is solvent tissue.",
        mag=16, duration=8, cost=20, life=8.0, behaviors=["tendril", "energy_leach"],
        material="sludge",
    ),
    S(
        "HumbleRiftshark", "Riftshark", "Phasics", "fauna", "",
        "contact",
        "A phase predator round: flickers out of collision, then bites. Dual-cast homing so it steers under an angular cap. Distinct from Shadowphase on a generic bolt — this is the shark, one SPEL, pierce on the bite.",
        mag=28, duration=0, cost=18, life=3.5, behaviors=["shadowphase", "homing", "pierce"],
        material="prismatic_solvent",
    ),
    # --- Ops / frontier / surge ---
    S(
        "HumbleNightreaver", "Nightreaver", "Abyssal", "nightops", "",
        "decay",
        "A night-ops cloak for raiding: you dim, hostiles in the radius take a slow tick, and dual-cast payloads ride the dark. Recast replaces. Iron sights hold it open by paying essence.",
        mag=14, area=240, duration=12, cost=16, life=12.0, behaviors=["cloak"],
        material="tar",
    ),
    S(
        "HumbleBorderseal", "Borderseal", "Bindings", "frontier", "",
        "fortify",
        "A frontier ward sketched on the floor of a cell or ship interior. Incoming hostiles pay a tax to cross; failed crossings take Bindings contact. Same family as Bulkhead Seal, but the boundary is a checkpoint — constructs and wildlife included.",
        mag=18, area=340, duration=14, cost=22, life=14.0, behaviors=["field", "ward"],
        hazard="Arc_Hazd_Warp", material="alloy",
    ),
    S(
        "HumbleRoadhex", "Roadhex", "Atmospherics", "frontier", "",
        "slow",
        "A weather seed for the next stretch of ground: mud, crosswind, and a light slow on sprinting bodies. Dual-cast hangs it on any live delivery and Fire()s at impact. Extra emitters fatten radius and StrikeCount. Not Mini Twister.",
        mag=12, area=300, duration=10, cost=14, life=10.0, behaviors=["storm"],
        material="mist",
    ),
    S(
        "HumbleTableflip", "Tableflip", "Entropy", "surge", "",
        "contact",
        "Payload tag: the next impact rolls a short chaos table instead of a clean hit — extra body, misfire, terrain dump, or a wild fork. Dual-cast onto Flight or a grenade. Distinct from Hexjitter (victim unluck) and Wildmagic (your overheat).",
        mag=10, duration=0, cost=14, life=3.5, behaviors=["wildmagic", "cluster_bomb"],
        hazard="Arc_Hazd_Wildmagic", material="slime",
    ),
    # --- Original Conduit themes (Clockwork / Runics / Tactics / Illumination / Photonics) ---
    S(
        "OptEscapement", "Escapement", "Clockwork", "clockwork", "",
        "slow",
        "Horology type. A single-tooth pause: the next machine action in radius skips one tick, then resumes. Dual-cast onto a bolt so the hit is the pause. Distinct from Servo Seize (full halt) and Tick Halt (hanging payload).",
        mag=14, area=120, duration=3, cost=10, life=3.5, behaviors=["horology"],
        slot="payload", material="alloy", kind="horology",
    ),
    S(
        "OptFurnaceBreath", "Furnace Breath", "Clockwork", "clockwork", "",
        "arc",
        "Steam type. A short cone of superheated vapor from the muzzle — pressure first, scald second. Dual-cast liquid and it skins into a cling film. Distinct from Furnace Vent (mine dump).",
        mag=26, area=180, duration=0, cost=14, life=3.5, behaviors=["steam_cone"],
        hazard="Arc_Hazd_OptFurnaceBreath",
        slot="form", material="ember", kind="steam",
    ),
    S(
        "OptRatchetBind", "Ratchet Bind", "Clockwork", "clockwork", "",
        "wielder",
        "Construct type. Ratcheting clamps that only tighten — each struggle click raises the hold. Dual-cast onto flail so the tether is the ratchet. Distinct from Lawbind Links (chain host).",
        mag=18, duration=8, cost=16, life=8.0, behaviors=["ratchet"],
        hazard="Arc_Hazd_OptRatchet",
        ship="forbid",
        slot="form", material="alloy", kind="construct",
    ),
    S(
        "OptGlyphLatch", "Glyph Latch", "Runics", "rune", "",
        "contact",
        "Floor glyph that arms on etch, then latches the first body that crosses — mine dump into a short restrain. Distinct from Bulkhead Seal (place ward) — this is a trip latch.",
        mag=16, area=140, duration=10, cost=14, life=10.0, behaviors=["glyph", "restrain"],
        hazard="Arc_Hazd_OptGlyphLatch",
        ship="forbid",
        slot="trigger", material="alloy", kind="glyph",
    ),
    S(
        "OptWatchbeam", "Watchbeam", "Runics", "rune", "",
        "arc",
        "Watching hardpoint: a turret rune that ticks a thin Photonics beam at whoever enters range. Arm delay, then track. Distinct from Seek Round (thrown seeker).",
        mag=18, area=280, duration=12, cost=18, life=12.0, behaviors=["watch_rune", "beam"],
        hazard="Arc_Hazd_OptWatchbeam",
        ship="forbid",
        slot="trigger", material="alloy", kind="watch",
    ),
    S(
        "OptBreachMark", "Breach Mark", "Tactics", "battle", "",
        "contact",
        "Maneuver type. Marks a hull panel or door seam; the next friendly shot into the mark spends leftover as a breach pulse. Dual-cast onto Flight. Distinct from Flawmark (machine weakpoint).",
        mag=12, duration=8, cost=12, life=8.0, behaviors=["breach_mark"],
        hazard="Arc_Hazd_OptBreachMark",
        slot="payload", material="iron", kind="siege",
    ),
    S(
        "OptCoverFan", "Cover Fan", "Tactics", "battle", "",
        "fortify",
        "Siege type. Throws a brief hard-light barricade wedge along look — accuracy tax for hostiles shooting through it, soft cover for allies. Recast replaces. Distinct from Glare Ring (self ring).",
        mag=14, area=160, duration=6, cost=14, life=6.0, behaviors=["lane", "ward"],
        hazard="Arc_Hazd_OptCoverFan",
        slot="form", material="iron", kind="siege",
    ),
    S(
        "OptSuppressLane", "Suppress Lane", "Tactics", "battle", "",
        "arc",
        "Maneuver type. A lane of tracer pulses that taxes sprint and aim along a short corridor. Dual-cast storm and the lane kicks dust. Distinct from Shockfront (expanding shell).",
        mag=20, area=240, duration=5, cost=16, life=5.0, behaviors=["lane", "pulse"],
        hazard="Arc_Hazd_OptSuppressLane",
        slot="form", material="plasma", kind="maneuver",
    ),
    S(
        "OptUmbraPool", "Umbra Pool", "Illumination", "illumination", "",
        "decay",
        "Shadow type. A low pool of umbra that clings and slows feet; dual-cast leach and it drinks DEST. Distinct from Umbral Well (pull well) and Tar Ribbon (thrown sheet).",
        mag=16, area=200, duration=8, cost=14, life=8.0, behaviors=["umbra"],
        hazard="Arc_Hazd_OptUmbraPool",
        ship="forbid",
        slot="form", material="tar", kind="shadow",
    ),
    S(
        "OptStarNail", "Star Nail", "Illumination", "illumination", "",
        "contact",
        "Star type. A hard-light spike that pins and marks for the next volley. Dual-cast pierce so it keeps going after the pin. Distinct from Starprick (payload pin).",
        mag=22, duration=6, cost=14, life=6.0, behaviors=["star_spike", "pierce"],
        hazard="Arc_Hazd_OptStarNail",
        slot="form", material="mist", kind="star",
    ),
    S(
        "OptEclipseShutter", "Eclipse Shutter", "Illumination", "illumination", "",
        "dazzle",
        "Shadow type. A brief all-spectrum shutter — optics drop to black for a beat, then snap back with a dazzle tick. Dual-cast cloak and you cut out with the shutter. Distinct from Umbra Blank (thrown umbra kill).",
        mag=12, area=260, duration=3, cost=12, life=3.5, behaviors=["umbra", "cloak"],
        hazard="Arc_Hazd_OptEclipseShutter",
        ship="forbid",
        slot="form", material="tar", kind="shadow",
    ),
    S(
        "OptHardlightFence", "Hardlight Fence", "Photonics", "wardlight", "",
        "fortify",
        "A linear hard-light fence etched on the floor. Hostiles crossing pay a Will/EM tax; failed crossings take Photonics contact. Distinct from Bulkhead Seal (sphere) — this is a line.",
        mag=18, area=300, duration=10, cost=20, life=10.0, behaviors=["lane", "ward"],
        hazard="Arc_Hazd_OptHardlightFence",
        slot="form", material="mist", kind="seal",
    ),
    S(
        "OptMirrorShard", "Mirror Shard", "Photonics", "wardlight", "",
        "contact",
        "A spinning hard-light shard that reflects the next hostile Flight round back along a capped angle. Dual-cast catch so you can hold and release. Distinct from Bindsteel (full parry catch).",
        mag=16, duration=5, cost=14, life=5.0, behaviors=["prism", "bounce"],
        hazard="Arc_Hazd_OptMirrorShard",
        slot="payload", material="mist",
    ),
    S(
        "OptIonShear", "Ion Shear", "Atmospherics", "surge", "",
        "arc",
        "A shear layer of ionized air along look — storm tick plus a lateral shove. Extra emitters fatten the ribbon. Distinct from Roadhex (ground weather seed) and Mini Twister.",
        mag=20, area=220, duration=4, cost=16, life=4.0, behaviors=["lane", "push"],
        hazard="Arc_Hazd_OptIonShear",
        slot="form", material="mist",
    ),
    S(
        "OptVoidSink", "Void Sink", "Abyssal", "vault", "",
        "decay",
        "A small abyssal sink that drinks light and DEST in a tight radius. Dual-cast pull and bodies lean in. Distinct from Umbral Well (illumination well) — this is void tissue.",
        mag=18, area=160, duration=8, cost=18, life=8.0, behaviors=["well", "energy_leach"],
        hazard="Arc_Hazd_Well",
        slot="form", material="tar",
    ),
    S(
        "OptCograil", "Cograil", "Clockwork", "clockwork", "",
        "contact",
        "Gear type. A thrown rail of interlocking teeth that grinds along look — saw contact with alloy ticks. Dual-cast embed so teeth lodge. Distinct from Clockgrind (floor grind field).",
        mag=24, duration=0, cost=14, life=3.5, behaviors=["cograil", "pierce"],
        hazard="Arc_Hazd_OptCograil",
        slot="form", material="alloy", kind="gear",
    ),
    S(
        "OptMainspringTrap", "Mainspring Trap", "Clockwork", "clockwork", "",
        "contact",
        "Horology type. Floor glyph that stores a wound spring; proximity dumps a kinetic slam and a short stun. Distinct from Glyph Latch (restrain) — this is stored torque.",
        mag=28, area=160, duration=12, cost=16, life=12.0, behaviors=["horology", "slam"],
        hazard="Arc_Hazd_OptMainspring",
        ship="forbid",
        slot="trigger", material="alloy", kind="horology",
    ),
    S(
        "OptPilotSeal", "Pilot Seal", "Clockwork", "clockwork", "",
        "fortify",
        "Construct type. A brief DEST seal on a tagged machine — repair tick plus ward against the next integrity hit. Dual-cast onto a drone. Distinct from Alloy Mend (directed repair only).",
        mag=20, duration=8, cost=14, life=8.0, behaviors=["pilot_seal", "ward"],
        hazard="Arc_Hazd_OptPilotSeal",
        ship="forbid",
        slot="payload", material="alloy", kind="construct",
    ),
    S(
        "OptSigilNest", "Sigil Nest", "Runics", "rune", "",
        "contact",
        "Cluster of tiny floor glyphs that arm as a nest — first cross dumps a mine bloom, second cross a weaker echo. Distinct from Glyph Latch (single latch).",
        mag=14, area=200, duration=14, cost=18, life=14.0, behaviors=["glyph", "cluster"],
        hazard="Arc_Hazd_OptSigilNest",
        ship="forbid",
        slot="trigger", material="alloy", kind="glyph",
    ),
    S(
        "OptOathwire", "Oathwire", "Runics", "rune", "",
        "arc",
        "Watching hardpoint that draws a thin Bindings wire to the first hostile in range and holds. Turret track plus restrain. Distinct from Watchbeam (Photonics beam).",
        mag=16, area=260, duration=10, cost=16, life=10.0, behaviors=["watch_rune", "restrain"],
        hazard="Arc_Hazd_OptOathwire",
        ship="forbid",
        slot="trigger", material="alloy", kind="watch",
    ),
    S(
        "OptFlankPush", "Flank Push", "Tactics", "battle", "",
        "boost",
        "Maneuver type. A short sideways dash that exits along a flank vector and shoves the nearest hostile. Dual-cast payload rides the wake. Distinct from Sidestep Pulse (ally shove) and Slide Order (teleport-style).",
        mag=14, duration=2, cost=12, life=4.0, behaviors=["tactics_dash", "push"],
        ship="forbid",
        slot="form", material="gel", kind="maneuver",
    ),
    S(
        "OptKillbox", "Killbox", "Tactics", "battle", "",
        "arc",
        "Siege type. Marks a rectangular volume; hostiles inside take a pulse tax each tick. Dual-cast field element hangs in the box. Distinct from Suppress Lane (corridor) and Cover Fan (barricade).",
        mag=18, area=220, duration=8, cost=18, life=8.0, behaviors=["lane", "pulse"],
        hazard="Arc_Hazd_OptKillbox",
        slot="form", material="iron", kind="siege",
    ),
    S(
        "OptTracerNet", "Tracer Net", "Tactics", "battle", "",
        "contact",
        "Maneuver type. Payload tag: the hanging shot leaves a tracer web that marks bodies for the next two friendly volleys. Dual-cast onto Flight. Distinct from Breach Mark (hull seam).",
        mag=10, duration=6, cost=10, life=6.0, behaviors=["tracer_net"],
        slot="payload", material="plasma", kind="maneuver",
    ),
    S(
        "OptLumenSpike", "Lumen Spike", "Illumination", "illumination", "",
        "arc",
        "Star type. A rising hard-light spike from the aim point that dazzles on crest and pierces on the way down. Distinct from Star Nail (pin) and Hard Noon (flare volume).",
        mag=26, area=140, duration=0, cost=16, life=3.5, behaviors=["star_spike", "pierce"],
        hazard="Arc_Hazd_OptLumenSpike",
        slot="form", material="mist", kind="star",
    ),
    S(
        "OptShadowHinge", "Shadow Hinge", "Illumination", "illumination", "",
        "boost",
        "Shadow type. A brief umbra door along look — dash through, then the hinge snaps and taxes whoever follows. Distinct from Eclipse Shutter (optics kill) and Wake Thrust (Photonics suit thrust).",
        mag=16, duration=4, cost=14, life=4.0, behaviors=["umbra", "shadowphase"],
        hazard="Arc_Hazd_OptShadowHinge",
        ship="forbid",
        slot="form", material="tar", kind="shadow",
    ),
    S(
        "OptPrismWard", "Prism Ward", "Photonics", "wardlight", "",
        "fortify",
        "A self-carried prism plate that splits the next incoming Flight round into weaker forks. Recast replaces. Distinct from Mirror Shard (reflect) and Glare Film (one-hit film).",
        mag=18, duration=8, cost=16, life=8.0, behaviors=["prism", "splitter"],
        hazard="Arc_Hazd_OptPrismWard",
        ship="forbid",
        slot="form", material="mist",
    ),
    S(
        "OptBeaconStake", "Beacon Stake", "Photonics", "wardlight", "",
        "contact",
        "Plants a hard-light stake that acts as a short-lived ally turret — Photonics ticks at hostiles in range. Distinct from Watchbeam (rune hardpoint) and Shoulder Ghost (shoulder drone).",
        mag=16, area=240, duration=10, cost=18, life=10.0, behaviors=["stake", "beam"],
        hazard="Arc_Hazd_OptBeaconStake",
        ship="forbid",
        slot="form", material="mist",
    ),
    S(
        "OptPressureLid", "Pressure Lid", "Atmospherics", "surge", "",
        "slow",
        "A local pressure cap that slows projectiles and sprinting bodies in a dome. Dual-cast storm and it kicks grit. Distinct from Ion Shear (ribbon) and Sphere of Order/Order Globe (clockwork calm).",
        mag=12, area=280, duration=8, cost=14, life=8.0, behaviors=["lane", "storm"],
        hazard="Arc_Hazd_OptPressureLid",
        slot="form", material="mist",
    ),
    S(
        "OptCryoTooth", "Cryo Tooth", "Cryonics", "vault", "",
        "contact",
        "A cryonic bite that skins a brittle crust on contact — slow plus a shatter bonus on the next Kinetics hit. Dual-cast onto flail. Distinct from Ether Rime (illumination ice hold).",
        mag=20, duration=6, cost=14, life=6.0, behaviors=["cryo_crust", "stun"],
        hazard="Arc_Hazd_OptCryoTooth",
        slot="payload", material="slush",
    ),
    S(
        "OptGravTether", "Grav Tether", "Gravitics", "munitions", "",
        "wielder",
        "A short gravitic tether that yanks the aim target toward the muzzle, then holds. Dual-cast chain so it can hop once. Distinct from Ratchet Bind (clockwork clamps).",
        mag=22, duration=5, cost=16, life=5.0, behaviors=["grav_tether", "chain"],
        hazard="Arc_Hazd_OptGravTether",
        slot="form", material="iron",
    ),
    S(
        "OptStaticVeilLite", "Static Lattice", "Voltaics", "munitions", "",
        "dazzle",
        "A lattice of voltaic threads around the caster — accuracy tax and a shock tick on contact. Recast replaces. Distinct from Glare Ring (Photonics) and Clockshell (construct plate).",
        mag=14, area=200, duration=8, cost=14, life=8.0, behaviors=["lattice"],
        hazard="Arc_Hazd_OptStaticLattice",
        ship="forbid",
        slot="form", material="plasma",
    ),
    # --- Thin-theme Opt* (Osmotics / Cryonics / Abyssal / Kinetics / Entropy / Synthetics / nightops / fauna / frontier) ---
    S(
        "OptSolventFilm", "Solvent Film", "Osmotics", "vault", "",
        "decay",
        "A skin of living solvent that thins armor paint and DEST crust on contact. Dual-cast liquid so it puddles. Distinct from Slimepail (bucket splash) and Umbra Pool (shadow cling).",
        mag=16, area=160, duration=6, cost=12, life=6.0, behaviors=["liquid", "energy_leach"],
        hazard="Arc_Hazd_Well", material="slime",
    ),
    S(
        "OptOsmoticPull", "Osmotic Pull", "Osmotics", "vault", "",
        "wielder",
        "A pressure gradient that drinks fluid mass toward the muzzle — pull plus a short leach. Dual-cast chain for one hop. Distinct from Grav Tether (mass yank) and Void Sink (abyssal drink).",
        mag=18, duration=5, cost=14, life=5.0, behaviors=["pull", "energy_leach"], material="slime",
    ),
    S(
        "OptBrineMine", "Brine Mine", "Osmotics", "fauna", "",
        "contact",
        "Floor glyph of pressurized brine; proximity dumps a sting cloud and a brief slow. Distinct from Furnace Vent (steam) and Mainspring Trap (torque).",
        mag=20, area=180, duration=12, cost=14, life=12.0, behaviors=["mine", "stun"],
        hazard="Arc_Hazd_Mine", material="slime",
    ),
    S(
        "OptRimeLattice", "Rime Lattice", "Cryonics", "vault", "",
        "fortify",
        "A brittle rime cage around the caster — ward against the next kinetic hit, then shatters into a stun tick. Recast replaces. Distinct from Cryo Tooth (imbue bite) and Ether Rime (hold).",
        mag=16, duration=8, cost=14, life=8.0, behaviors=["ward", "stun"], material="slush",
    ),
    S(
        "OptFrostLane", "Frost Lane", "Cryonics", "munitions", "",
        "arc",
        "A corridor of cryonic grit along look — storm tick plus slow feet. Extra emitters fatten the lane. Distinct from Suppress Lane (tracer tax) and Pressure Lid (dome).",
        mag=18, area=260, duration=6, cost=16, life=6.0, behaviors=["storm", "field"],
        hazard="Arc_Hazd_Warp", material="slush",
    ),
    S(
        "OptNeedlestack", "Needlestack", "Cryonics", "munitions", "",
        "contact",
        "A thrown stack of cryonic needles that pierce and leave a brittle crust. Dual-cast cluster for a fan. Distinct from Needle Shower (sky volley) and Star Nail (hard-light pin).",
        mag=24, duration=0, cost=14, life=3.5, behaviors=["pierce", "cluster"], material="slush",
    ),
    S(
        "OptMawWell", "Maw Well", "Abyssal", "vault", "",
        "decay",
        "A short-lived abyssal mouth on the floor that pulls and chews DEST. Dual-cast leach deepens the drink. Distinct from Void Sink (tight drink) and Umbral Well (illumination).",
        mag=22, area=180, duration=8, cost=20, life=8.0, behaviors=["well", "maw"],
        hazard="Arc_Hazd_Well", material="tar",
    ),
    S(
        "OptPitchSheet", "Pitch Sheet", "Abyssal", "nightops", "",
        "contact",
        "A thrown sheet of void tar that sticks and slows; dual-cast restrain pins the first body. Distinct from Umbra Pool (pool) and Tar Ribbon (HumbleSlither) — this is a flying pitch sheet.",
        mag=18, duration=6, cost=14, life=6.0, behaviors=["liquid", "restrain"], material="tar",
    ),
    S(
        "OptNightBleed", "Night Bleed", "Abyssal", "nightops", "",
        "arc",
        "A thin abyssal cut along look that leaches DEST and leaves a short cloak smear on the caster. Distinct from Shadow Hinge (dash door).",
        mag=20, area=200, duration=4, cost=16, life=4.0, behaviors=["energy_leach", "cloak"], material="tar",
    ),
    S(
        "OptBreachCharge", "Breach Charge", "Kinetics", "frontier", "",
        "contact",
        "A compact kinetic brick that dumps a slam and groundburst on impact. Dual-cast onto Flight. Distinct from Breach Mark (seam mark) — this is the bang.",
        mag=30, area=160, duration=0, cost=16, life=3.5, behaviors=["slam", "groundburst"],
        hazard="Arc_Hazd_LobbingGrenade", material="iron",
    ),
    S(
        "OptKickplate", "Kickplate", "Kinetics", "frontier", "",
        "boost",
        "A boot-plate pulse that dashes forward and shoves the first body in the lane. Dual-cast payload rides the kick. Distinct from Flank Push (side vector).",
        mag=16, duration=2, cost=12, life=3.5, behaviors=["dash", "slam"], material="iron",
    ),
    S(
        "OptScatterFan", "Scatter Fan", "Kinetics", "munitions", "",
        "arc",
        "A fan of kinetic shards along look — scatter plus pierce on the center line. Extra emitters widen the cone. Distinct from Needlestack (cryo) and Cograil (gear saw).",
        mag=22, area=200, duration=0, cost=14, life=3.5, behaviors=["scatter", "pierce"], material="iron",
    ),
    S(
        "OptRotCloud", "Rot Cloud", "Entropy", "fauna", "",
        "decay",
        "A drifting rot bloom that ticks decay and slows sprint. Dual-cast storm kicks spores. Distinct from Brine Mine (sting dump) and Solvent Film (armor thin).",
        mag=18, area=240, duration=8, cost=14, life=8.0, behaviors=["field", "storm"],
        hazard="Arc_Hazd_Warp", material="slime",
    ),
    S(
        "OptBoneSnare", "Bone Snare", "Entropy", "fauna", "",
        "contact",
        "Floor glyph of calcified tendrils — proximity dumps restrain and a flesh tick. Distinct from Glyph Latch (rune latch) and Vinebind (plant).",
        mag=16, area=150, duration=10, cost=14, life=10.0, behaviors=["mine", "restrain"],
        hazard="Arc_Hazd_Mine", material="sludge",
    ),
    S(
        "OptNaniteLatch", "Nanite Latch", "Synthetics", "nightops", "",
        "contact",
        "A payload of latching nanites that repair a tagged ally machine or leach a hostile construct. Dual-cast onto Flight. Distinct from Pilot Seal (clockwork ward) and Alloy Mend.",
        mag=18, duration=8, cost=14, life=8.0, behaviors=["repair", "parasite"], material="alloy",
    ),
    S(
        "OptGhostWire", "Ghost Wire", "Synthetics", "nightops", "",
        "dazzle",
        "A brief EM smear that cloaks the caster's suit signature and taxes hostile optics. Recast replaces. Distinct from Static Lattice (shock lattice) and Silhouette (illumination).",
        mag=12, area=180, duration=6, cost=12, life=6.0, behaviors=["cloak", "field"],
        hazard="Arc_Hazd_Warp", material="plasma",
    ),
    S(
        "OptHardNoon", "Hard Noon", "Illumination", "illumination", "",
        "arc",
        "Star type. A brief noon-bright volume at the aim point — bloom dazzle plus a Photonics pulse. Distinct from Lumen Spike (rising spike) and Meteoric Gleam (volley).",
        mag=24, area=220, duration=0, cost=16, life=3.5, behaviors=["bloom", "pulse"], material="mist", kind="star",
    ),
    S(
        "OptUmbralGrip", "Umbral Grip", "Illumination", "illumination", "",
        "wielder",
        "Shadow type. Umbra tines that grip the aim target and hold. Dual-cast pull to drag them a step. Distinct from Star Nail (pin spike) and Oathwire (rune wire).",
        mag=18, duration=6, cost=14, life=6.0, behaviors=["restrain", "pull"], material="tar", kind="shadow",
    ),
    S(
        "OptGlareRail", "Glare Rail", "Photonics", "wardlight", "",
        "arc",
        "A linear hard-light rail that ticks Photonics along its length. Dual-cast beam for a thin continuous cut. Distinct from Hardlight Fence (floor line) and Watchbeam (rune turret).",
        mag=22, area=280, duration=4, cost=16, life=4.0, behaviors=["beam", "field"],
        hazard="Arc_Hazd_Warp", material="mist",
    ),
    S(
        "OptGearTick", "Gear Tick", "Clockwork", "clockwork", "",
        "contact",
        "Horology payload: the next impact skips one construct tick on the victim, then resumes. Dual-cast onto Flight. Distinct from Escapement (area pause).",
        mag=12, duration=3, cost=8, life=3.5, behaviors=["stun"], material="alloy", kind="horology",
    ),
]


# Grid slot: form = north-edge base rune; trigger = socket OnImpact/OnKill/…
# (root tap no-ops); payload = dual-cast tag, not a docked spell.
SLOT = {
    "HumbleTickHalt": "payload",
    "HumbleHeartstop": "payload",
    "HumbleHaloBuffer": "payload",
    "HumbleSealFortitude": "payload",
    "HumbleStarprick": "payload",
    "HumbleVenomFan": "payload",
    "HumbleHexjitter": "payload",
    "HumbleGrudgeEdge": "trigger",
    "HumbleBleedchannel": "payload",
    "HumblePlatecrack": "payload",
    "HumbleTwinarc": "payload",
    "HumbleSteamWhistle": "trigger",
    "HumbleFaultshear": "trigger",
    "HumbleRoadhex": "trigger",
    "HumbleTableflip": "trigger",
    "HumbleBindsteel": "trigger",
    "HumbleRuneclap": "trigger",
    "HumbleBladehail": "trigger",
    "HumbleSpectrumLance": "trigger",
    "HumbleDriftboulder": "trigger",
    "HumbleElkward": "trigger",
    "HumbleWailoffate": "trigger",
    "HumbleGrimharvest": "trigger",
    "HumbleSkullfuse": "trigger",
    "HumbleAfterclot": "trigger",
    "HumbleYawp": "trigger",
    "HumbleWarningshout": "trigger",
    "HumbleNightfall": "trigger",
    "HumbleUnluck": "trigger",
    "HumbleSnowblind": "trigger",
    "HumbleLastrays": "trigger",
    # Expansion payloads
    "HumbleQuintessence": "payload",
    "HumbleOutflank": "payload",
    "HumbleFindFlaw": "payload",
    "HumbleOverclock": "payload",
    "HumbleMachinespeech": "payload",
    "HumbleImbueGear": "payload",
    "HumbleAnalyzeDevice": "payload",
    "HumbleTireless": "payload",
    "HumbleSilhouette": "payload",
    "HumbleGuidingStar": "payload",
    "HumbleCompellingFate": "payload",
    "HumbleFlickeringFate": "payload",
    # Expansion triggers (rune pack also forced in apply_slots)
    "HumbleCostlyVictory": "trigger",
    "HumbleFumblehex": "trigger",
    "HumbleMassHobble": "trigger",
    "HumbleMachineSacrifice": "trigger",
    "HumbleAbsCommand": "trigger",
    "HumbleSoulleech": "trigger",
    "HumbleBoneburst": "trigger",
    "HumbleFearpulse": "trigger",
    "HumbleVinebind": "trigger",
    "HumbleAshcloud": "trigger",
    "HumbleNullpulse": "trigger",
    "HumbleShadeblind": "trigger",
    # Original Opt* themes
    "OptEscapement": "payload",
    "OptBreachMark": "payload",
    "OptMirrorShard": "payload",
    "OptTracerNet": "payload",
    "OptPilotSeal": "payload",
    "OptCryoTooth": "payload",
    "OptMainspringTrap": "trigger",
    "OptSigilNest": "trigger",
    "OptGearTick": "payload",
    "OptNaniteLatch": "payload",
    "OptBreachCharge": "payload",
    "OptBrineMine": "trigger",
    "OptBoneSnare": "trigger",
    "OptSolventFilm": "payload",
}


def apply_slots() -> None:
    for spec in SPELLS:
        pack = spec.get("pack") or ""
        if pack in PACK_MIGRATE:
            spec["pack"] = PACK_MIGRATE[pack]
            pack = spec["pack"]
        # Runics pack is always a floor glyph / watching hardpoint.
        if pack == "rune":
            spec["slot"] = "trigger"
        else:
            spec["slot"] = SLOT.get(spec["id"], spec.get("slot") or "form")
        if "ship" not in spec and SHIP_FORBID_BEHAVIORS.intersection(spec.get("behaviors") or []):
            spec["ship"] = "forbid"


apply_slots()


def patch_meta(cat: dict) -> None:
    meta = cat.setdefault("meta", {})
    note = str(meta.get("note") or "")
    meta["note"] = note.replace(
        "Names and text are original; inspired_by is a design note, not a copy.",
        "Names and text are original Conduit work; schools are thematic tags only.",
    ).replace(
        "the roster started at 11 physics domains and is at 15 in this file",
        "the roster started at 11 physics domains, grew to 15, then Clockwork / Runics / Tactics / Illumination",
    ) or note
    defaults = meta.setdefault("material_defaults", {})
    for school, defn in SCHOOL_DEFS.items():
        defaults.setdefault(school, defn["material"])
    meta["school_defs"] = {**(meta.get("school_defs") or {}), **SCHOOL_DEFS}
    # Drop any prior publisher / PDF credit lines from catalog meta.
    sources = [
        s for s in (meta.get("sources") or [])
        if "Kobold" not in s and "Frog God" not in s and "Necromancer" not in s
        and "Deep Magic" not in s and "Lost Spells" not in s and "Humble" not in s
    ]
    meta["sources"] = sources
    by_slot = {"form": 0, "trigger": 0, "payload": 0}
    for spec in SPELLS:
        by_slot[spec.get("slot") or "form"] = by_slot.get(spec.get("slot") or "form", 0) + 1
    meta["option_packs"] = {
        "imported": len(SPELLS),
        "forms": by_slot["form"],
        "triggers": by_slot["trigger"],
        "payloads": by_slot["payload"],
        "tool": "ArcaneConduit/tools/humble_starfield_spell_bridge.py",
        "note": "Original Conduit names and gun deliveries. No third-party titles shipped in spell metadata.",
        "schools_added": list(SCHOOL_DEFS),
    }
    meta.pop("refs_bridge", None)
    meta.pop("humble_bridge", None)


def export_schools(cat: dict) -> None:
    mapping: dict[str, str] = {}
    if SCHOOLS_JSON.is_file():
        mapping = json.loads(SCHOOLS_JSON.read_text(encoding="utf-8"))
    for spec in cat.get("spells") or []:
        name = spec.get("name") or ""
        school = spec.get("school") or ""
        sid = spec.get("id") or ""
        if name and school:
            mapping[name] = school
        if sid and school:
            mapping[sid] = school
            mapping[f"Arc_Spell_{sid}"] = school
    text = json.dumps(mapping, indent=2) + "\n"
    SCHOOLS_JSON.write_text(text, encoding="utf-8")
    if SCHOOLS_DEPLOY.parent.is_dir():
        SCHOOLS_DEPLOY.write_text(text, encoding="utf-8")


def export_picker() -> dict[str, int]:
    """Append new runes to the OSFUI grid without shuffling existing indices."""
    if not OSFUI_CATALOG.is_file():
        return {"form": 0, "trigger": 0}
    picker = json.loads(OSFUI_CATALOG.read_text(encoding="utf-8"))
    forms = picker.setdefault("form", [])
    triggers = picker.setdefault("trigger", [])
    schools = picker.setdefault("schools", {})
    packs = picker.setdefault("packs", {})
    slots = picker.setdefault("slots", {})
    kinds = picker.setdefault("kinds", {})
    hidden_default = picker.setdefault("hiddenDefault", {})
    # Never ship publisher credits in the picker.
    picker.pop("publishers", None)
    added = {"form": 0, "trigger": 0}
    form_set = set(forms)
    trig_set = set(triggers)
    # Drop renamed display names from prior exports so indices stay append-only
    # for *new* names (old strings left as tombstones if already present).
    for spec in SPELLS:
        name = spec["name"]
        slot = spec.get("slot") or "form"
        schools[name] = spec["school"]
        packs[name] = spec["pack"]
        slots[name] = slot
        if spec.get("kind"):
            kinds[name] = spec["kind"]
        if spec.get("hidden"):
            hidden_default[name] = True
        if slot == "form":
            if name not in form_set:
                forms.append(name)
                form_set.add(name)
                added["form"] += 1
        else:
            if name not in trig_set:
                triggers.append(name)
                trig_set.add(name)
                added["trigger"] += 1
            ranks = picker.setdefault("ranks", {})
            ranks.setdefault(name, "Epic" if slot == "trigger" else "Rare")
    OSFUI_CATALOG.write_text(json.dumps(picker, indent=2) + "\n", encoding="utf-8")
    return added


def merge(cat: dict, *, replace: bool) -> tuple[int, int]:
    existing = {s.get("id"): i for i, s in enumerate(cat.get("spells") or [])}
    added = 0
    updated = 0
    drop_keys = (
        "inspired_by", "publisher", "source", "ref_id", "ref_file", "stem",
    )
    for spec in SPELLS:
        sid = spec["id"]
        clean = {k: v for k, v in spec.items() if k not in drop_keys}
        if sid in existing:
            if replace:
                cat["spells"][existing[sid]] = clean
                updated += 1
            else:
                # Still strip attribution from already-merged rows.
                row = cat["spells"][existing[sid]]
                for k in drop_keys:
                    row.pop(k, None)
            continue
        cat["spells"].append(clean)
        existing[sid] = len(cat["spells"]) - 1
        added += 1
    # Scrub attribution on any leftover Humble* rows not in SPELLS.
    for row in cat.get("spells") or []:
        if str(row.get("id") or "").startswith("Humble"):
            for k in drop_keys:
                row.pop(k, None)
            if row.get("pack") in PACK_MIGRATE:
                row["pack"] = PACK_MIGRATE[row["pack"]]
            if row.get("school") == "Celestial" and row.get("pack") == "wardlight":
                row["school"] = "Photonics"
    patch_meta(cat)
    return added, updated


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--replace", action="store_true", help="overwrite existing Humble ids")
    args = ap.parse_args()

    cat = json.loads(CATALOG.read_text(encoding="utf-8"))
    added, updated = merge(cat, replace=args.replace)
    forms = sum(1 for s in SPELLS if s.get("slot") == "form")
    trigs = sum(1 for s in SPELLS if s.get("slot") == "trigger")
    pays = sum(1 for s in SPELLS if s.get("slot") == "payload")
    print(
        f"option pack: {len(SPELLS)} authored "
        f"({forms} base, {trigs} triggers, {pays} payloads), "
        f"+{added} new, {updated} replaced"
    )
    if args.dry_run:
        print("dry-run: catalog not written")
        return 0
    CATALOG.write_text(json.dumps(cat, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {CATALOG}")
    export_schools(cat)
    picked = export_picker()
    print(f"picker +{picked['form']} forms, +{picked['trigger']} triggers")
    print("next: python tools/spell_design.py validate")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

