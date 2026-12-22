"""Native missiles for SorceressCosmicMagic and reusable starter deliveries."""
from copy import deepcopy

PROJ = "Arc_Proj_Imported_d2_fx_"
EXPL = "Arc_Expl_Imported_d2_fx_"


def missile(body, speed, reach, gravity, impact=None, motion=None):
    result = dict(delivery="aimed", record=[PROJ+body, speed, reach, gravity, "", 0, 0, "", 0, 0])
    if impact:
        result["impactShape"] = [impact, 100, 100]
    if motion:
        result["motion"] = motion
    return result


def cosmic(parts):
    # Build a fresh component set even for callers testing mutated input.
    parts = deepcopy(parts)

    def add(name, school, material, effects, pattern, description):
        uid = "arendeth_cm_" + name.lower().replace(" ", "_")
        if uid in parts["presets"]:
            raise ValueError(uid)
        parts["presets"][uid] = dict(name=name, school=school, material=material,
            source="SorceressCosmicMagic", pattern=uid, payload=uid, description=description)
        parts["patterns"][uid] = pattern
        parts["payloads"][uid] = effects

    add("Star Shard", "Pyrolysis", "ember", [["contact", 25, 0, 0]],
        missile("cm_starshard", 62, 55, 6, "FlameLance", [0, 3, 0, 0]),
        "Falling Star. A fast burning shard with three piercing passes.")
    add("Starfire Lance", "Voltaics", "plasma", [["arc", 34, 0, 0], ["dazzle", 0, 0, 3]],
        missile("cm_starlance", 75, 60, 0, motion=[0, 3, 0, 0]),
        "Pierce and dazzle enemies in the lance's path.")
    add("Umbra Well", "Cryonics", "slush", [["slow", 27, 0, 6], ["contact", 14, 0, 0]],
        missile("cm_voidshard_a", 35, 40, 30, "Well"),
        "Launch a void shard that opens a gravity well on impact.")
    pin = missile("cm_voidshard_b", 50, 38, 20, "Pull")
    pin["contacts"] = [["Stun", 100, 100]]
    add("Gravity Pin", "Kinetics", "iron", [["contact", 32, 0, 0], ["slow", 42, 0, 3]],
        pin, "Umbra Well variant. Pull and stun on impact instead of leaving a well.")
    blast = missile("cm_voidshard_c", 44, 42, 25, "Pulse")
    blast["record"][4:] = [EXPL+"cm_voidchip", 0, 0, "", 5, 18]
    add("Cosmic Blast", "Cryonics", "slush", [["slow", 95, 0, 2], ["contact", 30, 0, 0]],
        blast, "Burst at the point of collision and briefly slow the struck enemy.")

    add("Gravity Drag", "Kinetics", "iron", [["slow", 30, 0, 4]],
        missile("cm_voidchip", 46, 35, 10, "Pull"),
        "The Soulash amplifier's gravitational drag as a standalone missile.")
    for name, key, duration in (("Stellar Ward", "CosmicStellarWard", 12),
                                ("Astral Step", "CosmicAstralStep", 1)):
        add(name, "Vitalics", "gel", [["mend", 1, 0, duration]],
            dict(delivery="self", passives=[key]),
            "Self-cast cosmic technique. Swap Mend for your own caster effects.")

    # The four D2R payloads share each cast's trajectory and use matching crater and debris art.
    for name, speed, gravity, radius, damage, count, spread in (
        ("Meteorite Slam", 38, 90, 3, 18, 2, 48),
        ("Asteroid Drop", 32, 135, 5, 32, 3, 65),
        ("Meteorite Swarm", 42, 70, 3, 12, 4, 90),
        ("Planet Cracker", 30, 155, 8, 55, 4, 80),
    ):
        for suffix, rock, school, material, impact, extra in (
            ("", "stone", "Kinetics", "iron", "Push", []),
            (" Molten Descent", "molten", "Pyrolysis", "ember", "Meteorite", []),
            (" Voidfall", "void", "Cryonics", "slush", "Pull", [["slow", 40, 0, 4]]),
            (" Thunderstrike", "storm", "Voltaics", "plasma", "ElectricCharge", [["arc", 18, 0, 0]]),
        ):
            shot = missile("cm_meteor_"+rock, speed, 55, gravity,
                           "Splitter" if name == "Meteorite Swarm" else impact)
            if name == "Meteorite Swarm" and impact != "Meteorite":
                shot["contacts"] = [[impact, 100, 100]]
            shot["record"][4:] = [EXPL+"cm_crater_rim_"+rock, count, spread,
                                  PROJ+"cm_chunk_"+rock, radius, damage]
            add(name+suffix, school, material, [["contact", damage+8, 0, 0]]+extra, shot,
                f"Call down {'a shower of' if name == 'Meteorite Swarm' else 'a'} {rock} {'meteors' if name == 'Meteorite Swarm' else 'meteor'}. Impact scatters {count} fragments.")
    return parts


def starters(catalog):
    """Keep the original Grid layouts and expose independent, editable copies."""
    rows = {row["id"]: row for row in catalog["spells"]}
    result = []
    for key, material, body, speed, gravity, impact, motion in (
        ("BallLightning", "plasma", "sel_stormorb", 12, 0, "LightningOrb", None),
        ("ElectricOrb", "plasma", "sel_stormnode", 24, 5, "ElectricOrb", [35, 0, 0, 0]),
        ("Emberlance", "ember", "rc_shard_ember", 65, 8, "FlameLance", None),
        ("Shearwind", "mist", "sel_spear", 55, 0, "Push", None),
        ("MagmaOrb", "ember", "ctk_ember_chunk", 25, 90, "MagmaOrb", None),
        ("Razorstorm", "gel", "akn_razor_disc", 48, 35, "Saw", [0, 0, 0, 3]),
        ("ChaosSpray", "gel", "sel_omnibolt", 40, 45, "ChaosBalls", [0, 0, 0, 2]),
    ):
        row = rows[key]
        effect = catalog["archetypes"][row["archetype"]]["edid"]
        spec = missile(body, speed, 45, gravity, impact, motion)
        spec.update(school=row["school"], material=material, mod=[1, 0, 0, 100, 100],
                    effects=[[effect, row["magnitude"], row["duration"]]],
                    target="actor", when=None, payload=None)
        result.append(dict(name=row["name"], recipe=spec))
    return result
