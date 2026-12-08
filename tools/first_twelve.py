"""Unique-asset base spells (first twelve plus later runes such as Shardball).

Authoring helper: catalog SPELs, fx_catalog jobs, HAZD stems, FLP reaction
sidecars. Run:

  python tools/first_twelve.py apply

Does not compile the ESM. Does not start TRELLIS. Stills go through Cursor
GenerateImage -> SFMAG/dist/jobs/<id>/input/reference.png, then
    run_fx_batch.py run --id proj_neutrino (etc).
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
CATALOG = ROOT / "ArcaneConduit" / "spells" / "catalog.json"
FX_CATALOG = ROOT / "ArcaneConduit" / "tools" / "fx_catalog.json"
SEGMENTS = ROOT / "Data" / "SFSE" / "Plugins" / "MadScience" / "Segments"
SEGMENTS_SRC = ROOT / "SFCoreFixes" / "plugins" / "FluidProbe" / "Segments"

# Each row is one complete base rune (not a payload grafted onto another shape).
# Mutations stay grid modifiers / OnImpact triggers — Mini Meteorite pattern.
SPELLS = [
    {
        "id": "NeutrinoBurst",
        "name": "Neutrino Burst",
        "school": "Phasics",
        "inspired_by": "weakly interacting particles, soul burn",
        "archetype": "phase",
        "magnitude": 18,
        "area": 0,
        "duration": 0,
        "cost": 14,
        "behaviors": ["pierce"],
        "material": "mist",
        "hazard": "Arc_Hazd_Neutrino",
        "stem": "neutrino",
        "hazd_tpl": "T_HAZD_WARP",
        "hazd_name": "Neutrino Burst",
        "proj_len": 0.42,
        "proj_surface": "energy",
        "absorb": ["plasma", "glass", "prismatic_solvent"],
        "weak": "plasma",
        "resist": "metal",
        "desc": "A faint shimmering orb that barely couples to armour. It passes through matter and dumps energy inside — fantasy soul-burn from weakly interacting particles. Unique mesh, not Void Needle.",
        "proj_prompt": "single faint translucent glass orb projectile, barely visible hollow sphere with a thin machined equatorial ring, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no glow, no trail, no hand",
        "fx_prompt": "sci-fi faint glass shatter shell, thin cracked hollow sphere, hard surface, studio product photo, orthographic view, centered, plain grey background, no glow",
    },
    {
        "id": "ChromaticPulse",
        "name": "Chromatic Pulse Shot",
        "school": "Photonics",
        "inspired_by": "prismatic dispersion, refractive fracture",
        "archetype": "dazzle",
        "magnitude": 22,
        "area": 0,
        "duration": 0,
        "cost": 16,
        "behaviors": ["cluster"],
        "material": "prismatic_solvent",
        "hazard": "Arc_Hazd_Chromatic",
        "stem": "chromatic",
        "hazd_tpl": "T_HAZD_MOTES",
        "hazd_name": "Chromatic Pulse",
        "proj_len": 0.5,
        "proj_surface": "energy",
        "absorb": ["mist", "glass", "plasma"],
        "weak": "glass",
        "resist": "tar",
        "desc": "A rainbow-sheen orb. On impact the shell splits into color-coded bands that divide the parent's energy — photonic dispersion. Unique mesh, not Whiteout.",
        "proj_prompt": "single faceted prism orb projectile, machined crystal polyhedron with rainbow sheen facets, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi prismatic fracture shell, cracked rainbow crystal dome, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "PsiWaveBolt",
        "name": "Psi-Wave Bolt",
        "school": "Voltaics",
        "inspired_by": "neural decoherence, EM interference",
        "archetype": "em",
        "magnitude": 12,
        "area": 0,
        "duration": 0,
        "cost": 15,
        "behaviors": ["homing"],
        "material": "mist",
        "hazard": "Arc_Hazd_PsiWave",
        "stem": "psi",
        "hazd_tpl": "T_HAZD_WARP",
        "hazd_name": "Psi-Wave Bolt",
        "proj_len": 0.48,
        "proj_surface": "energy",
        "absorb": ["plasma", "mercury", "copper"],
        "weak": "mercury",
        "resist": "sludge",
        "desc": "A purple-blue dart that steers toward neural tissue and dumps EM into the same meter shock weapons drain. Unique mesh, not Neural Stun.",
        "proj_prompt": "single slender violet-blue neural dart projectile, elongated machined crystal needle with a ring collar, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi psychic interference shell, cracked violet glass lens, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "MicroSingularity",
        "name": "Micro-Singularity Pellet",
        "school": "Gravitics",
        "inspired_by": "localized gravity pocket, micro collapse",
        "archetype": "contact",
        "magnitude": 28,
        "area": 0,
        "duration": 0,
        "cost": 18,
        "behaviors": ["pierce"],
        "material": "iron",
        "hazard": "Arc_Hazd_MicroSingularity",
        "stem": "singularity",
        "hazd_tpl": "T_HAZD_WELL",
        "hazd_name": "Micro-Singularity",
        "proj_len": 0.32,
        "proj_surface": "hard",
        "absorb": ["metal", "iron", "magnetite", "lodestone_milk"],
        "weak": "magnetite",
        "resist": "mist",
        "desc": "A tiny collapsing gravity pocket. Distinct from the Singularity payload: this complete rune flies, punches, and yanks. Unique dense mesh.",
        "proj_prompt": "single tiny dense black metal sphere projectile, heavy machined ball with a faint equatorial groove, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no glow, no hand",
        "fx_prompt": "sci-fi gravity collapse shell, dark metal inverted bowl, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "BioLuminalSpore",
        "name": "Bio-Luminal Spore Shot",
        "school": "Vitalics",
        "inspired_by": "bioluminescent spore, photonic bio-emission",
        "archetype": "contact",
        "magnitude": 20,
        "area": 0,
        "duration": 0,
        "cost": 14,
        "behaviors": ["cluster"],
        "material": "gel",
        "hazard": "Arc_Hazd_BioSpore",
        "stem": "spore",
        "hazd_tpl": "T_HAZD_MOTES",
        "hazd_name": "Bio-Luminal Spore",
        "proj_len": 0.4,
        "proj_surface": "organic",
        "absorb": ["blood", "water", "slime", "gel"],
        "weak": "ember",
        "resist": "water",
        "desc": "A glowing organic spore. Impact sheds bioluminescent dust that divides the parent's energy. Unique mesh, not Harvestbloom.",
        "proj_prompt": "single organic spore capsule projectile, smooth oval seed with faint vein ridges, hard ceramic-like surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no hand, no plant",
        "fx_prompt": "sci-fi bioluminescent dust shell, cracked seed husk dome, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "EntropyCrystal",
        "name": "Entropy Crystal Dart",
        "school": "Entropy",
        "inspired_by": "entropy extraction, cryogenic phase shift",
        "archetype": "slow",
        "magnitude": 24,
        "area": 0,
        "duration": 6,
        "cost": 16,
        "behaviors": ["pierce"],
        "material": "slush",
        "hazard": "Arc_Hazd_EntropyCrystal",
        "stem": "entropy_crystal",
        "hazd_tpl": "T_HAZD_SWIRL",
        "hazd_name": "Entropy Crystal",
        "proj_len": 0.52,
        "proj_surface": "ice",
        "absorb": ["lava", "ember", "water", "ice", "slush"],
        "weak": "ember",
        "resist": "ice",
        "desc": "A transparent shard that steals heat as it flies. Rapid cooling on punch-through. Unique mesh, not Rimeshard.",
        "proj_prompt": "single transparent ice crystal dart projectile, sharp hexagonal frost shard, machined ice, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi frost-fracture shell, cracked ice sphere, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "FusionEmber",
        "name": "Fusion Ember Shot",
        "school": "Pyrolysis",
        "inspired_by": "micro-fusion ignition, plasma venting",
        "archetype": "contact",
        "magnitude": 32,
        "area": 0,
        "duration": 0,
        "cost": 15,
        "behaviors": ["pierce"],
        "material": "ember",
        "hazard": "Arc_Hazd_FusionEmber",
        "stem": "fusion",
        "hazd_tpl": "T_HAZD_FLAME",
        "hazd_name": "Fusion Ember",
        "proj_len": 0.38,
        "proj_surface": "molten",
        "absorb": ["oil", "volatile", "wood", "ice", "ember"],
        "weak": "oil",
        "resist": "ceramic",
        "desc": "A tiny fusion-reactor pellet. Distinct from Emberlance (payload) and Mini Meteorite (volley). Unique mesh that vents plasma on punch-through.",
        "proj_prompt": "single tiny fusion-reactor pellet projectile, compact brass cylinder with heat-vent seams and a ceramic core cap, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi fusion vent shell, cracked orange ceramic dome with vent slits, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "PhaseMistCapsule",
        "name": "Phase Mist Capsule",
        "school": "Phasics",
        "inspired_by": "partial matter decoherence, phase mist",
        "archetype": "phase",
        "magnitude": 16,
        "area": 0,
        "duration": 0,
        "cost": 17,
        "behaviors": ["cluster"],
        "material": "mist",
        "hazard": "Arc_Hazd_PhaseMist",
        "stem": "phase_mist",
        "hazd_tpl": "T_HAZD_WARP",
        "hazd_name": "Phase Mist",
        "proj_len": 0.45,
        "proj_surface": "energy",
        "absorb": ["prismatic_solvent", "slime", "tar", "mist"],
        "weak": "prismatic_solvent",
        "resist": "iron",
        "desc": "A capsule that fails into flickering decoherence mist. Unique mesh, not Phaseveil.",
        "proj_prompt": "single phase-mist capsule projectile, short frosted glass cylinder with metal end caps, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi flickering mist shell, cracked frosted glass dome, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "IonLance",
        "name": "Ion Lance Pellet",
        "school": "Voltaics",
        "inspired_by": "ionization trail, dielectric breakdown",
        "archetype": "arc",
        "magnitude": 28,
        "area": 0,
        "duration": 0,
        "cost": 14,
        "behaviors": ["pierce"],
        "material": "plasma",
        "hazard": "Arc_Hazd_IonLance",
        "stem": "ion_lance",
        "hazd_tpl": "T_HAZD_MOTES",
        "hazd_name": "Ion Lance",
        "proj_len": 0.58,
        "proj_surface": "energy",
        "absorb": ["copper", "mercury", "water", "metal", "plasma"],
        "weak": "water",
        "resist": "plastic",
        "desc": "A pellet that ionizes air along its path. Distinct from Linearc (payload) and Sustained Arc (beam). Unique conductive mesh.",
        "proj_prompt": "single ion-lance pellet projectile, elongated copper coil slug with ridged conductive fins, hard metal surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi ionization burst shell, cracked copper lattice dome, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "FerroShard",
        "name": "Ferro-Shard Bolt",
        "school": "Kinetics",
        "inspired_by": "ferromagnetic coupling, lodestone shard",
        "archetype": "contact",
        "magnitude": 30,
        "area": 0,
        "duration": 0,
        "cost": 16,
        "behaviors": ["pierce"],
        "material": "lodestone_milk",
        "hazard": "Arc_Hazd_FerroShard",
        "stem": "ferro",
        "hazd_tpl": "T_HAZD_SINK",
        "hazd_name": "Ferro-Shard",
        "proj_len": 0.5,
        "proj_surface": "hard",
        "absorb": ["metal", "iron", "magnetite", "alloy", "lodestone_milk"],
        "weak": "acid",
        "resist": "plastic",
        "desc": "A magnetic shard that couples to metal. Distinct from Mass Driver Pellet and Magnetorb. Unique ferrous mesh.",
        "proj_prompt": "single ferromagnetic shard bolt projectile, faceted lodestone metal spike with a magnetic sheen, hard machined surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi magnetic shard burst shell, cracked iron-ore dome, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "ExoticCapsule",
        "name": "Exotic Matter Capsule",
        "school": "Entropy",
        "inspired_by": "exotic matter decay, vacuum fluctuation",
        "archetype": "decay",
        "magnitude": 20,
        "area": 0,
        "duration": 0,
        "cost": 18,
        "behaviors": ["pierce"],
        "material": "slime",
        "hazard": "Arc_Hazd_ExoticCapsule",
        "stem": "exotic_capsule",
        "hazd_tpl": "T_HAZD_WARP",
        "hazd_name": "Exotic Matter Capsule",
        "proj_len": 0.44,
        "proj_surface": "energy",
        "absorb": ["tar", "plasma", "prismatic_solvent", "slime"],
        "weak": "plasma",
        "resist": "gold",
        "desc": "A contained exotic-matter capsule. Distinct from Exotic Burst Pod (that one clusters on contact). Unique sealed mesh; vacuum fluctuation rides the punch.",
        "proj_prompt": "single exotic-matter capsule projectile, short pitted metal vial with a dark swirling-core window, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi vacuum fluctuation shell, cracked dark containment dome, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "TemporalEcho",
        "name": "Temporal Echo Shot",
        "school": "Phasics",
        "inspired_by": "temporal shear, afterimage decoherence",
        "archetype": "slow",
        "magnitude": 22,
        "area": 0,
        "duration": 0,
        "cost": 16,
        "behaviors": ["bounce"],
        "material": "prismatic_solvent",
        "hazard": "Arc_Hazd_TemporalEcho",
        "stem": "temporal_echo",
        "hazd_tpl": "T_HAZD_WARP",
        "hazd_name": "Temporal Echo",
        "proj_len": 0.5,
        "proj_surface": "energy",
        "absorb": ["mist", "plasma", "slush", "prismatic_solvent"],
        "weak": "slush",
        "resist": "metal",
        "desc": "A round that leaves afterimages. Each rebound is a time-lag copy. Unique mesh, not Clockveil. Socket Echo Repeat for a delayed second strike at the hit.",
        "proj_prompt": "single temporal-echo projectile, slender glass rod with stacked afterimage collars, hard surface, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi time-lag echo shell, cracked layered glass dome, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "Shardball",
        "name": "Crystalline Shardball",
        "school": "Kinetics",
        "inspired_by": "rigidbody crystal sphere, shatter into razor fragments",
        "archetype": "contact",
        "magnitude": 24,
        "area": 0,
        "duration": 0,
        "cost": 18,
        "behaviors": ["bounce", "cluster"],
        "material": "ice",
        "hazard": "Arc_Hazd_Shardball",
        "stem": "shardball",
        "hazd_tpl": "T_HAZD_MOTES",
        "hazd_name": "Crystalline Shardball",
        "proj_len": 0.48,
        "proj_surface": "ice",
        "absorb": ["metal", "ember", "water", "ice"],
        "weak": "ember",
        "resist": "ice",
        "shard_count": 12,
        "desc": "A faceted crystalline ice sphere with a cool inner glow. It hops while coherence holds, then shatters; shards flash with edge glint and trailing streaks. Fragments divide the remaining 1/2mv^2; the snap does not also bank a full kinetic Strike. Unique mesh, not Cryo Shard Cluster (instant split) and not Chromatic Pulse (photonic bands).",
        "proj_prompt": "single faceted crystalline ice sphere projectile with cool white-blue inner glow, hard-cut ice polyhedron facets, not jewelry diamond, no yellow amber gold, CAD product render, studio product photo, orthographic side view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "sci-fi crystalline ice shatter shell, faceted ice sphere bursting into razor shards with bright edge glint and trailing ice streaks, cool cyan-white ice only, no yellow amber, hard surface, studio product photo, orthographic view, centered, plain grey background",
    },
    {
        "id": "CausticVineOrb",
        "name": "Caustic Vine Orb",
        "school": "Bindings",
        "inspired_by": "pressurized acid vessel on vine tethers; grab, throw, rupture dump",
        "archetype": "contact",
        "magnitude": 40,
        "area": 200,
        "duration": 0,
        "cost": 28,
        "behaviors": ["vine_orb"],
        "material": "caustic_vapor",
        "hazard": "Arc_Hazd_VineOrb",
        "stem": "vineorb",
        "hazd_tpl": "T_HAZD_MOTES",
        "hazd_name": "Caustic Vine Orb",
        "proj_len": 0.42,
        "proj_surface": "organic",
        "absorb": ["metal", "flesh", "water"],
        "weak": "water",
        "resist": "acid",
        "vine_count": 6,
        "desc": "Hold to draw: wet fibrous plant-muscle tendrils latch a hostile while a translucent orb of swirling caustic liquid pressurizes. Release flings the vessel; impact ruptures with a sharp crack and spray hiss, dumping caustic_vapor liquid + mist gas (OilFire), constricts the latched host, and leaves a bubbling green/black hazard puddle. Vine_* = plant_rubber. Unique vs Flytrap / Liquid glob.",
        "proj_prompt": "single translucent organic membrane orb filled with swirling caustic neon-green liquid with dark green-black undertow, wet fibrous plant tendrils trailing from it with glowing toxic green tips, living plant muscle cords not thorns not leaves, wet sheen, studio product photo, orthographic three-quarter view, centered, plain grey background, no metal, no machine, no canister, no trail, no hand",
        "fx_prompt": "single ruptured translucent organic caustic orb husk cracked open, swirling green liquid only as thin wet film and droplets on the shell, wet fibrous vine tendrils flung outward with glowing toxic tips, living plant not metal, studio product photo, orthographic view, centered, plain grey background, no spray cone volume, no fog plume, no machine, no hand",
    },
    {
        "id": "DragonBreath",
        "name": "Dragon Breath",
        "school": "Pyrolysis",
        "inspired_by": "charged elemental exhalation; cone of living flame",
        "archetype": "contact",
        "magnitude": 28,
        "area": 180,
        "duration": 0,
        "cost": 22,
        "behaviors": ["dragon_breath"],
        "material": "ember",
        "hazard": "Arc_Hazd_DragonBreath",
        "stem": "dragonbreath",
        "hazd_tpl": "T_HAZD_FLAME",
        "hazd_name": "Dragon Breath",
        "proj_len": 0.50,
        "proj_surface": "hard",
        "absorb": ["oil", "volatile", "wood", "ice", "ember"],
        "weak": "water",
        "resist": "ember",
        "desc": "Hold to charge: breath pressure and column coherence build. Release fires a short dense cone; hold past max charge for a sustained stream. Damage is 1/2 m v^2 across the cone with radial and angular falloff. Dual-cast swaps the elemental payload. Overpressure collapses leftover into a blast and lingering ember hazard. Unique vs Chaos Spray and Sustained Arc.",
        "proj_prompt": "single concentrated roaring ember breath core, dense knot of living flame energy with heat-distorted edges and ember motes, condensed spell-energy exhalation not a dragon skull not ammo not a gun, studio product photo, orthographic three-quarter view, centered, plain grey background, no trail, no hand",
        "fx_prompt": "scorched heat-distorted lingering burn shell, cracked ember crust with roaring inner glow and ember motes, hazard field husk not a dragon, studio product photo, orthographic view, centered, plain grey background, no creature, no hand",
    },
    {
        "id": "FlameLance",
        "name": "Flame Lance",
        "school": "Pyrolysis",
        "inspired_by": "charged thrown flame spear (manga / Chaos Firelance)",
        "archetype": "contact",
        "magnitude": 32,
        "area": 220,
        "duration": 0,
        "cost": 20,
        "behaviors": ["flame_lance"],
        "material": "ember",
        "hazard": "Arc_Hazd_FlameLance",
        "stem": "flamelance",
        "hazd_tpl": "T_HAZD_FLAME",
        "hazd_name": "Flame Lance",
        "proj_len": 0.72,
        "proj_surface": "hard",
        "absorb": ["oil", "volatile", "wood", "ice", "ember"],
        "weak": "water",
        "resist": "ember",
        "desc": "Hold to condense a solidified spear of arcane fire at the muzzle. Release throws the lance as a high-speed 1/2mv^2 projectile with a living FLP flame trail. Impact dumps heat, MaterialID combustion, and an optional Groundburst AOE; leftover plants Arc_Hazd_FlameLance. Distinct from Dragon Breath (sustained cone) and Magma Orb (slow vessel).",
        "proj_prompt": "single solid elongated ember lance core, tapered spear of condensed living flame energy with hard molten ridges and a bright orange-yellow core, cracked lava-glass surface, focused heat bolt not a wide cone not a dragon skull not ammo not a gun, studio product photo, orthographic three-quarter view, centered, plain solid grey background, no trail, no glow halo, no sparks, no smoke, no hand",
        "fx_prompt": "single scorched elongated lance-burn hazard shell, cracked ember crust shaped like a focused heat scar with roaring inner glow, solid reconstructable volume not a spray cone not a dragon, studio product photo, orthographic view, centered, plain solid grey background, no creature, no hand, no fog plume",
    },
    {
        "id": "MagmaOrb",
        "name": "Magma Orb",
        "school": "Pyrolysis",
        "inspired_by": "dense iron/ember vessel holding lava, liquid iron, and ember; slow, catastrophic rupture",
        "archetype": "contact",
        "magnitude": 32,
        "area": 210,
        "duration": 6,
        "cost": 26,
        "behaviors": ["magma_orb"],
        "material": "ember",
        "hazard": "Arc_Hazd_MagmaOrb",
        "stem": "magmaorb",
        "hazd_tpl": "T_HAZD_FLAME",
        "hazd_name": "Magma Orb",
        "proj_len": 0.48,
        "proj_surface": "molten",
        "absorb": ["wood", "ice", "oil", "ember", "flesh"],
        "weak": "water",
        "resist": "ember",
        "desc": "A dense pressurized iron/ember vessel holding lava, liquid iron, and ember. Slow, high impulse, heat along the path. Stages advance FLP HP (crack=) and scale the same mesh over a lifetime slice; rupture dumps a lava pool, fire nova, and slag. Extra emitters fatten mass and pool radius, not count. Bounce / Cluster / Field rescale basaltic / pyroclastic / sulfuric. Unique vs Mini Meteorite (sky volley) and Dragon Breath (cone).",
        "proj_prompt": "single intact magma orb projectile, perfectly round dense sphere of black pitted cast-iron crust soaked with ember glow and orange-hot veins, pressurized iron vessel filled with molten lava liquid iron and ember, glowing orange-yellow core visible through thin heat cracks in a closed solid metal shell, heavy mass silhouette, closed solid iron ball not glass not ceramic not a burst shell, not a cracked ceramic dome, not an explosion, not a fireball, not a ring, not a meteor lump, studio product photo, orthographic three-quarter view, centered, plain grey background, no trail, no hand, no sparks, no lava splash",
        "fx_prompt": "single ruptured magma orb husk, cracked-open dense iron shell after explosion, thick black pitted metal crust split into jagged petals with glowing orange-hot inner surfaces and ember soot, molten lava and liquid iron pooled as a thin film with slag fragments on the broken shell, violent eruption leftover not glass not a fireball volume, not a meteor, not a dragon, studio product photo, orthographic view, centered, plain grey background, no spray cone, no fog plume, no hand",
    },
]


def _spell_record(s: dict) -> dict:
    rec = {
        "id": s["id"],
        "name": s["name"],
        "school": s["school"],
        "inspired_by": s["inspired_by"],
        "archetype": s["archetype"],
        "magnitude": s["magnitude"],
        "area": s["area"],
        "duration": s["duration"],
        "cost": s["cost"],
        "behaviors": list(s["behaviors"]),
        "material": s["material"],
        "hazard": s["hazard"],
        "desc": s["desc"],
    }
    return rec


def _proj_job(s: dict) -> dict:
    job = {
        "id": f"proj_{s['stem']}",
        "kind": "projectile",
        "name": f"proj_{s['stem']}",
        "school": s["school"],
        "length": s["proj_len"],
        "prompt": s["proj_prompt"],
        "spell": s["id"],
        "material_id": s["material"],
        "material": f"Materials/ArcaneConduit/proj_{s['stem']}.mat",
    }
    if s["proj_surface"] != "hard":
        job["surface"] = s["proj_surface"]
        if s["proj_surface"] == "organic":
            job["organic"] = True
    return job


def _fx_job(s: dict) -> dict:
    return {
        "id": f"fx_{s['stem']}",
        "kind": "fx",
        "name": f"fx_{s['stem']}",
        "school": s["school"],
        "diameter": 2.4,
        "anchor": "center",
        "prompt": s["fx_prompt"],
        "spell": s["id"],
        "material_id": s["material"],
        "material": f"Materials/ArcaneConduit/fx_{s['stem']}.mat",
    }


def _flp_magmaorb() -> dict:
    # Dense iron hull. Three distinct pressurized liquids in the middle —
    # lava, liquid iron (id 25), ember — not a magma_core Composite mix.
    # Cookbook crack= HP; no projectile mesh swap. Missing nodes ignored.
    core = {
        "group": "core",
        "hidden": 1,
        "hp": 48,
        "break": "hide",
        "impulse": 1.8,
        "hazard": "fire",
        "radius": 48,
        "absorb": "water,ice,oil",
        "compress": 0.28,
    }
    return {
        "comment": (
            "Magma Orb SFSE + FLP. Dense iron hull (magma_vessel=iron+ember), "
            "not glass. Three Internal_* liquids: lava, iron (liquid metal 25), "
            "ember. Plugin PackCore/VentCore emit those IDs; do not vent "
            "magma_core mix. Cookbook crack= advances HP; no mesh swap. "
            "Missing nodes ignored."
        ),
        "segments": [
            {
                "id": "magmaorb_shell",
                "node": "*",
                "mat": "magma_vessel",
                "group": "hull",
                "absorb": "water,ice,oil,wood",
                "hp": 160,
                "crack": 0.66,
                "break": "detach",
                "impulse": 2.4,
                "leak": "lava",
                "splash": "ember",
                "drip": 0.8,
                "swell": 0.22,
                "reveal": "Internal_Lava",
                "chain": "core",
                "chaindmg": 24,
                "weak": "water",
                "resist": "ember",
                "hazard": "fire",
                "radius": 64,
            },
            {
                **core,
                "id": "magmaorb_lava",
                "node": "Internal_Lava",
                "mat": "lava",
                "leak": "lava",
                "splash": "lava",
                "drip": 0.45,
                "compress": 0.32,
            },
            {
                **core,
                "id": "magmaorb_iron",
                "node": "Internal_Iron",
                "mat": "iron",
                "leak": "iron",
                "splash": "iron",
                "drip": 0.35,
                "compress": 0.38,
            },
            {
                **core,
                "id": "magmaorb_ember",
                "node": "Internal_Ember",
                "mat": "ember",
                "leak": "ember",
                "splash": "ember",
                "drip": 0.50,
                "compress": 0.22,
            },
        ],
    }


def _flp(s: dict) -> dict:
    if s.get("stem") == "magmaorb":
        return _flp_magmaorb()
    core = {
        "id": s["stem"],
        "node": "*",
        "mat": s["material"],
        "absorb": ",".join(s["absorb"]),
        "hp": 18,
        "break": "detach",
        "impulse": 3.5,
        "leak": s["material"],
        "drip": 0.8,
        "weak": s["weak"],
        "resist": s["resist"],
        "swell": 0.22,
    }
    segments = [core]
    shards = int(s.get("shard_count") or 0)
    for i in range(shards):
        segments.append(
            {
                "id": f"{s['stem']}_shard_{i:02d}",
                "node": f"Shard_{i:02d}",
                "mat": s["material"],
                "hp": 8,
                "break": "detach",
                "impulse": 4.5,
                "group": "shards",
            }
        )
    vines = int(s.get("vine_count") or 0)
    for i in range(vines):
        segments.append(
            {
                "id": f"{s['stem']}_vine_{i:02d}",
                "node": f"Vine_{i:02d}",
                "mat": s["material"],
                "hp": 6,
                "break": "detach",
                "impulse": 2.5,
                "group": "vines",
            }
        )
    return {
        "comment": (
            f"Reaction sidecar for {s['name']}. Stem matches proj_{s['stem']} / "
            f"fx_{s['stem']}. ReactIncoming uses mat= vs absorb=. Shatter spells "
            f"list Shard_00..NN; VineOrb lists Vine_00..NN. Missing nodes ignored."
        ),
        "segments": segments,
    }


def apply() -> int:
    cat = json.loads(CATALOG.read_text(encoding="utf-8"))
    have = {s.get("id") for s in cat["spells"]}
    added = 0
    for spec in SPELLS:
        if spec["id"] in have:
            continue
        cat["spells"].append(_spell_record(spec))
        added += 1
    CATALOG.write_text(json.dumps(cat, indent=2) + "\n", encoding="utf-8")

    fx = json.loads(FX_CATALOG.read_text(encoding="utf-8"))
    have_jobs = {j.get("id") for j in fx["jobs"]}
    insert_at = next(i for i, j in enumerate(fx["jobs"]) if str(j.get("id", "")).startswith("fb_"))
    new_jobs = []
    for spec in SPELLS:
        for job in (_proj_job(spec), _fx_job(spec)):
            if job["id"] not in have_jobs:
                new_jobs.append(job)
                have_jobs.add(job["id"])
    fx["jobs"][insert_at:insert_at] = new_jobs
    FX_CATALOG.write_text(json.dumps(fx, indent=2) + "\n", encoding="utf-8")

    SEGMENTS.mkdir(parents=True, exist_ok=True)
    SEGMENTS_SRC.mkdir(parents=True, exist_ok=True)
    for spec in SPELLS:
        body = json.dumps(_flp(spec), indent=2) + "\n"
        for stem in (f"proj_{spec['stem']}", f"fx_{spec['stem']}"):
            (SEGMENTS / f"{stem}.flp.json").write_text(body, encoding="utf-8")
            (SEGMENTS_SRC / f"{stem}.flp.json").write_text(body, encoding="utf-8")

    print(f"catalog +{added} SPELs (now {len(cat['spells'])})")
    print(f"fx_catalog +{len(new_jobs)} jobs")
    print(f"FLP sidecars {len(SPELLS) * 2} stems -> {SEGMENTS}")
    return 0


def dump_hazd() -> None:
    print("HAZD_MESH extras:")
    for s in SPELLS:
        print(f'    "{s["hazard"]}": "fx_{s["stem"]}.nif",')
    print("factory extras:")
    for s in SPELLS:
        print(f'        ("{s["hazard"]}", {s["hazd_tpl"]}, "{s["hazd_name"]}"),')


def qa() -> int:
    """mesh_quality gates + snapshot tris/dims for proj_* and fx_* stems."""
    import sys as _sys

    _sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
    from mesh_quality import job_mesh_ok, largest_geometry_mesh  # type: ignore

    jobs = ROOT / "SFMAG" / "dist" / "jobs"
    data = ROOT / "Data" / "Meshes" / "ArcaneConduit"
    print("id\tok\treason\tglb_mb\tprep_mb\tmesh_max\tnif\ttris\tdims")
    for kind in ("proj", "fx"):
        for spec in SPELLS:
            stem = spec["stem"]
            ident = f"{kind}_{stem}"
            job = jobs / ident
            nif = data / f"{ident}.nif"
            if not (job / "input").exists():
                print(f"{ident}\tFalse\tno job\t0\t0\t0\t{nif.is_file()}\t\t")
                continue
            ok, reason = job_mesh_ok(job)
            glb = job / "input" / "model.glb"
            prep = job / "prep" / "model_prep.glb"
            glb_mb = round(glb.stat().st_size / 1e6, 2) if glb.is_file() else 0
            prep_mb = round(prep.stat().st_size / 1e6, 2) if prep.is_file() else 0
            mesh_max = largest_geometry_mesh(job / "sgb_export")
            tris = dims = ""
            jj = job / "job.json"
            if jj.is_file():
                payload = json.loads(jj.read_text(encoding="utf-8"))
                snaps = payload.get("snapshots") or {}
                prefer = (
                    snaps.get(f"installed_{ident}")
                    or snaps.get("export")
                    or snaps.get("generated")
                    or {}
                )
                if isinstance(prefer, dict) and prefer.get("tris"):
                    tris = prefer.get("tris")
                    dims = prefer.get("dimensions")
            print(
                f"{ident}\t{ok}\t{reason}\t{glb_mb}\t{prep_mb}\t{mesh_max}\t"
                f"{nif.is_file()}\t{tris}\t{dims}"
            )
    return 0


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "apply"
    if cmd == "hazd":
        dump_hazd()
        raise SystemExit(0)
    if cmd == "qa":
        raise SystemExit(qa())
    raise SystemExit(apply())
