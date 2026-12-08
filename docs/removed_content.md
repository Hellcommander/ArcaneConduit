# Content taken out of the plugins by the repair (2026-12-04)

Two kinds of subrecords were dropped because the game's classes have no part that reads them (`tools/record_repairs.json` says why). Nothing else is gone: `python -m pforge diff <old> <new>` finds no record and no other subrecord missing in any of the 11 plugins (`PluginForge/docs/audit/<plugin>.diff.md`). This page keeps what the dropped subrecords held, complete, so it can be put back or moved somewhere the game does read. To keep them in the plugins after all, delete the `drop` rule and rebuild.

## ArcaneConduit.esm: descriptions of misc items (41)

| item | name | description |
|---|---|---|
| Arc_Misc_MagitechReagentVial | Empty Reagent Vial | Empty vial. Fill it with a Magi-Tech reagent before socketing. |
| Arc_Misc_MagitechReagentFireEssence | Fire Essence Vial | Glowing ember liquid. Fire reagent for launcher sockets. |
| Arc_Misc_MagitechReagentIceCrystal | Ice Crystal Vial | Frozen reagent. Frost for launcher sockets. |
| Arc_Misc_MagitechReagentOilPowder | Oil Powder Pouch | Oily powder. Fire-leaning reagent for launcher sockets. |
| Arc_Misc_MagitechReagentPoisonCloud | Poison Gas Canister | Caustic reagent. Acid for launcher sockets. |
| Arc_Misc_MagitechReagentCatalyst | Catalyst Powder Satchel | Accelerant crystals. Storm-leaning reagent for launcher sockets. |
| Arc_Misc_MagitechStoneCoreCommon | Arcane Core (Common) | Simple translucent core. Empty socket stone, not consumed. |
| Arc_Misc_MagitechStoneCoreRefined | Refined Core (Rare) | Refined socket stone. Empty reagent, not consumed. |
| Arc_Misc_MagitechStoneCoreArcane | Arcane Core (Epic) | Epic socket stone. Empty reagent, not consumed. |
| Arc_Misc_MagitechStoneCoreApex | Apex Core (Legendary) | Legendary socket stone. Empty reagent, not consumed. |
| Arc_Misc_MagitechStoneFire | Fire Spellstone | Fire-infused spellstone. Sockets on Magi-Tech casters; not consumed. |
| Arc_Misc_MagitechStoneIce | Frost Spellstone | Frost-infused spellstone. Sockets on Magi-Tech casters; not consumed. |
| Arc_Misc_MagitechStoneLightning | Storm Spellstone | Storm-infused spellstone. Sockets on Magi-Tech casters; not consumed. |
| Arc_Misc_MagitechStoneNature | Nature Spellstone | Nature-infused spellstone. Heal-leaning caster socket; not consumed. |
| Arc_Misc_MagitechStoneArcane | Arcane Spellstone | Arcane-infused spellstone. Caster socket; not consumed. |
| Arc_Misc_MagitechStoneVoid | Void Spellstone | Void-infused spellstone. Shadow-leaning caster socket; not consumed. |
| Arc_Misc_MagitechStoneCosmic | Cosmic Spellstone | Cosmic-infused spellstone. Caster socket; not consumed. |
| Arc_Misc_MagitechStoneTemporal | Temporal Spellstone | Temporal-infused spellstone. Caster socket; not consumed. |
| Arc_Misc_MagitechCoreEssence | Essence Crystal | Minion essence feed. Magi-Tech construct fuel. |
| Arc_Misc_MagitechCoreElemental | Elemental Shard | Elemental minion enhancement shard. |
| Arc_Misc_MagitechCoreBerserker | Berserker Core | Volatile core. Grants berserker fury to compatible constructs. |
| Arc_Misc_MagitechCoreEvolution | Evolution Catalyst | Rare catalyst that evolves a Magi-Tech minion loadout. |
| Arc_Misc_MagitechMechCoreSerpentCoil | Serpent-Class Coil Mech Core | Hover-snake Magi-Tech construct. Single body; visual segments later. |
| Arc_Misc_MagitechMechCoreCentipedeAssault | Centipede-Class Assault Mech Core | Ground-crawler Magi-Tech construct. Single body; visual segments later. |
| Arc_Misc_MagitechMechCoreModularWalker | Modular Walker Mech Core | Bipedal stacked AT-mech. Single body; ship-deployable hull piece. |
| Arc_Misc_MagitechMechCoreTrainSiege | Train-Class Siege Mech Core | Rail-crawler siege platform. Single body; not per-car Havok. |
| Arc_Misc_MagitechMechCoreAetherWarden | Aether Warden Core | Support mech. Shield projection and tether anchors. |
| Arc_Misc_MagitechMechCoreFluxStrider | Flux Strider Core | Hit-and-run skirmisher mech. Blade dash and burst overdrive. |
| Arc_Misc_MagitechMechCoreIronBloom | Iron Bloom Core | Heavy sustain mech. Healing auras and petal projectiles. |
| Arc_Misc_MagitechMechCoreNullHarrier | Null Harrier Core | Disruption mech. Teleportation and EMP. |
| Arc_Misc_MagitechMechCoreShardwright | Shardwright Core | Adaptive offense mech. Sheds and reabsorbs shards. |
| Arc_Misc_MagitechMechCoreHelixBastion | Helix Bastion Core | Mobile artillery platform with a spiral turret array. |
| Arc_Misc_MagitechMechCorePhaseSwarm | Phase Swarm Mech Core | A swarm controller mech that spawns detachable microdrones. Can reabsorb drones for healing or form defensive shields. Drones use simple flocking AI. |
| Arc_Misc_MagitechMechCoreHydraChassis | Hydra Chassis Form Core | A modular mech chassis with swappable beast-inspired components. Can adapt its configuration for different combat roles by swapping head, mid, tail, and leg modules. |
| Arc_Misc_MagitechMechCoreCrystal | Crystal Form Core | Crystal defensive with reflection |
| Arc_Misc_MagitechMechCoreBladeCyclone | Blade Cyclone Form Core | Spinning blades dealing radial damage |
| Arc_Misc_MagitechMechCoreCoilSerpent | Coil Serpent Mech Core | A highly articulated serpentine mech that constricts and stuns targets. Features wave-based locomotion and segmented body for extreme flexibility. |
| Arc_Misc_MagitechMechCoreSpiderWeaver | Spider Weaver Mech Core | A quadraped mech inspired by spiders. Features web-based crowd control, wall climbing, and trap-setting abilities. The cockpit is nestled in the central body segment. |
| Arc_Misc_MagitechMechCoreEchoWalker | Echo Walker Mech Core | An electronic warfare mech that emits pulses to scramble enemy controls and reveal cloaked units. Features a rotating sensor array for detection. |
| Arc_Misc_MagitechMechCoreBiped | Biped Form Core | Balanced walk/jump/dash for general exploration and combat |
| Arc_Misc_MagitechMechCoreVoid | Void Form Core | Void teleport with debuffs |

## MadScience_MagitechShifter.esm: descriptions of misc items (4)

| item | name | description |
|---|---|---|
| Arc_Misc_ShifterCoreBastion | Shifter Bastion Core | Siege form. Heavy plating, slow stride, flame and blade arrays. |
| Arc_Misc_ShifterCoreStrider | Shifter Strider Core | Pursuit form. Light frame, jet bursts and blink hops. |
| Arc_Misc_ShifterCoreArcanist | Shifter Arcanist Core | Conduit form. Thin hull, void phasing and binding chains. Unstable: drains Essence while held. |
| Arc_Misc_ShifterCoreWright | Shifter Wright Core | Field-work form. Repair aura, tractor chains, drone assembly. |

## MadScience_FluidBombs.esm: destructible data on statics (18)

Every one: one destruction stage that destroys the object and sets off the explosion.

| static | health | explosion | stage flags |
|---|---|---|---|
| FLP_Blast_Water_Charge | 40 | FLP_Blast_Water_Explosion | 0x06 |
| FLP_Blast_Oil_Charge | 40 | FLP_Blast_Oil_Explosion | 0x06 |
| FLP_Blast_OilFire_Charge | 40 | FLP_Blast_OilFire_Explosion | 0x06 |
| FLP_Blast_Lava_Charge | 40 | FLP_Blast_Lava_Explosion | 0x06 |
| FLP_Blast_Acid_Charge | 40 | FLP_Blast_Acid_Explosion | 0x06 |
| FLP_Blast_Blood_Charge | 40 | FLP_Blast_Blood_Explosion | 0x06 |
| FLP_Blast_Glass_Charge | 40 | FLP_Blast_Glass_Explosion | 0x06 |
| FLP_Blast_Salt_Charge | 40 | FLP_Blast_Salt_Explosion | 0x06 |
| FLP_Blast_Plasma_Charge | 40 | FLP_Blast_Plasma_Explosion | 0x06 |
| FLP_Blast_Bleach_Charge | 40 | FLP_Blast_Bleach_Explosion | 0x06 |
| FLP_Blast_Volatile_Charge | 40 | FLP_Blast_Volatile_Explosion | 0x06 |
| FLP_Blast_Magnetite_Charge | 40 | FLP_Blast_Magnetite_Explosion | 0x06 |
| FLP_Blast_BleachAcid_Charge | 40 | FLP_Blast_BleachAcid_Explosion | 0x06 |
| FLP_Blast_MercuryAmalgam_Charge | 40 | FLP_Blast_MercuryAmalgam_Explosion | 0x06 |
| FLP_Blast_AcidCopper_Charge | 40 | FLP_Blast_AcidCopper_Explosion | 0x06 |
| FLP_Blast_SaltBrine_Charge | 40 | FLP_Blast_SaltBrine_Explosion | 0x06 |
| FLP_Blast_PlasmaSilver_Charge | 40 | FLP_Blast_PlasmaSilver_Explosion | 0x06 |
| FLP_Blast_PaperFire_Charge | 40 | FLP_Blast_PaperFire_Explosion | 0x06 |

## MadScience_AlchemistBombs.esm: destructible data on statics (80)

Every one: one destruction stage that destroys the object and sets off the explosion.

| static | health | explosion | stage flags |
|---|---|---|---|
| MS_ABomb_00_Force_Charge | 50 | MS_ABomb_00_Force_Explosion | 0x06 |
| MS_ABomb_00_ForceIn_Charge | 50 | MS_ABomb_00_ForceIn_Explosion | 0x06 |
| MS_ABomb_00_LightWhite_Charge | 50 | MS_ABomb_00_LightWhite_Explosion | 0x06 |
| MS_ABomb_00_SmokeWhite_Charge | 50 | MS_ABomb_00_SmokeWhite_Explosion | 0x06 |
| MS_ABomb_01_Blur_Charge | 50 | MS_ABomb_01_Blur_Explosion | 0x06 |
| MS_ABomb_01_Fear_Charge | 50 | MS_ABomb_01_Fear_Explosion | 0x06 |
| MS_ABomb_01_Health_Charge | 50 | MS_ABomb_01_Health_Explosion | 0x06 |
| MS_ABomb_01_Oxygen_Charge | 50 | MS_ABomb_01_Oxygen_Explosion | 0x06 |
| MS_ABomb_01_Venom_Charge | 50 | MS_ABomb_01_Venom_Explosion | 0x06 |
| MS_ABomb_01_WeaknessToPoison_Charge | 50 | MS_ABomb_01_WeaknessToPoison_Explosion | 0x06 |
| MS_ABomb_02_Calm_Charge | 50 | MS_ABomb_02_Calm_Explosion | 0x06 |
| MS_ABomb_02_Corrode_Charge | 50 | MS_ABomb_02_Corrode_Explosion | 0x06 |
| MS_ABomb_02_Health_Charge | 50 | MS_ABomb_02_Health_Explosion | 0x06 |
| MS_ABomb_02_HealthFast_Charge | 50 | MS_ABomb_02_HealthFast_Explosion | 0x06 |
| MS_ABomb_02_Petrify_Charge | 50 | MS_ABomb_02_Petrify_Explosion | 0x06 |
| MS_ABomb_02_Speed_Charge | 50 | MS_ABomb_02_Speed_Explosion | 0x06 |
| MS_ABomb_02_Venom_Charge | 50 | MS_ABomb_02_Venom_Explosion | 0x06 |
| MS_ABomb_02_WeaknessToEnergy_Charge | 50 | MS_ABomb_02_WeaknessToEnergy_Explosion | 0x06 |
| MS_ABomb_03_Bleed_Charge | 50 | MS_ABomb_03_Bleed_Explosion | 0x06 |
| MS_ABomb_03_Demi_Charge | 50 | MS_ABomb_03_Demi_Explosion | 0x06 |
| MS_ABomb_03_Health_Charge | 50 | MS_ABomb_03_Health_Explosion | 0x06 |
| MS_ABomb_03_HealthEXTND_Charge | 50 | MS_ABomb_03_HealthEXTND_Explosion | 0x06 |
| MS_ABomb_03_HealthFire_Charge | 50 | MS_ABomb_03_HealthFire_Explosion | 0x06 |
| MS_ABomb_03_HealthFrost_Charge | 50 | MS_ABomb_03_HealthFrost_Explosion | 0x06 |
| MS_ABomb_03_HealthShock_Charge | 50 | MS_ABomb_03_HealthShock_Explosion | 0x06 |
| MS_ABomb_03_NerveSensitivity_Charge | 50 | MS_ABomb_03_NerveSensitivity_Explosion | 0x06 |
| MS_ABomb_03_Rage_Charge | 50 | MS_ABomb_03_Rage_Explosion | 0x06 |
| MS_ABomb_03_WeaknessToMagic_Charge | 50 | MS_ABomb_03_WeaknessToMagic_Explosion | 0x06 |
| MS_ABomb_03_XenoHealth_Charge | 50 | MS_ABomb_03_XenoHealth_Explosion | 0x06 |
| MS_ABomb_04_Control_Charge | 50 | MS_ABomb_04_Control_Explosion | 0x06 |
| MS_ABomb_04_EMHealth_Charge | 50 | MS_ABomb_04_EMHealth_Explosion | 0x06 |
| MS_ABomb_04_Health_Charge | 50 | MS_ABomb_04_Health_Explosion | 0x06 |
| MS_ABomb_04_HealthDoom_Charge | 50 | MS_ABomb_04_HealthDoom_Explosion | 0x06 |
| MS_ABomb_04_HealthEXTND_Charge | 50 | MS_ABomb_04_HealthEXTND_Explosion | 0x06 |
| MS_ABomb_04_HealthFast_Charge | 50 | MS_ABomb_04_HealthFast_Explosion | 0x06 |
| MS_ABomb_04_Paralyze_Charge | 50 | MS_ABomb_04_Paralyze_Explosion | 0x06 |
| MS_ABomb_04_Speed_Charge | 50 | MS_ABomb_04_Speed_Explosion | 0x06 |
| MS_ABomb_poison_01_Blur_Complex_Charge | 50 | MS_ABomb_poison_01_Blur_Complex_Explosion | 0x06 |
| MS_ABomb_poison_01_Fear_Complex_Charge | 50 | MS_ABomb_poison_01_Fear_Complex_Explosion | 0x06 |
| MS_ABomb_poison_01_Health_Complex_Charge | 50 | MS_ABomb_poison_01_Health_Complex_Explosion | 0x06 |
| MS_ABomb_poison_01_Oxygen_Complex_Charge | 50 | MS_ABomb_poison_01_Oxygen_Complex_Explosion | 0x06 |
| MS_ABomb_poison_01_Parasite_Complex_Charge | 50 | MS_ABomb_poison_01_Parasite_Complex_Explosion | 0x06 |
| MS_ABomb_poison_01_WeaknessToPoison_Complex_Charge | 50 | MS_ABomb_poison_01_WeaknessToPoison_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Calm_Complex_Charge | 50 | MS_ABomb_poison_02_Calm_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Corrode_Complex_Charge | 50 | MS_ABomb_poison_02_Corrode_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_EnergyResist_Complex_Charge | 50 | MS_ABomb_poison_02_EnergyResist_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_HealthFast_Complex_Charge | 50 | MS_ABomb_poison_02_HealthFast_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Health_Complex_Charge | 50 | MS_ABomb_poison_02_Health_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Paralyze_Complex_Charge | 50 | MS_ABomb_poison_02_Paralyze_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Parasite_Complex_Charge | 50 | MS_ABomb_poison_02_Parasite_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Reanimate_Complex_Charge | 50 | MS_ABomb_poison_02_Reanimate_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Speed_Complex_Charge | 50 | MS_ABomb_poison_02_Speed_Complex_Explosion | 0x06 |
| MS_ABomb_poison_02_Venom_Complex_Charge | 50 | MS_ABomb_poison_02_Venom_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_Bleed_Complex_Charge | 50 | MS_ABomb_poison_03_Bleed_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_Demi_Complex_Charge | 50 | MS_ABomb_poison_03_Demi_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_HealthCold_Complex_Charge | 50 | MS_ABomb_poison_03_HealthCold_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_HealthEXTD_Complex_Charge | 50 | MS_ABomb_poison_03_HealthEXTD_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_HealthFire_Complex_Charge | 50 | MS_ABomb_poison_03_HealthFire_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_HealthShock_Complex_Charge | 50 | MS_ABomb_poison_03_HealthShock_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_Health_Complex_Charge | 50 | MS_ABomb_poison_03_Health_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_NerveSensitivity_Complex_Charge | 50 | MS_ABomb_poison_03_NerveSensitivity_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_Parasite_Complex_Charge | 50 | MS_ABomb_poison_03_Parasite_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_Rage_Complex_Charge | 50 | MS_ABomb_poison_03_Rage_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_WeaknessToMagic_Complex_Charge | 50 | MS_ABomb_poison_03_WeaknessToMagic_Complex_Explosion | 0x06 |
| MS_ABomb_poison_03_XenoHealth_Complex_Charge | 50 | MS_ABomb_poison_03_XenoHealth_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_Control_Complex_Charge | 50 | MS_ABomb_poison_04_Control_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_EMHealth_Complex_Charge | 50 | MS_ABomb_poison_04_EMHealth_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_HealthEXTD_Complex_Charge | 50 | MS_ABomb_poison_04_HealthEXTD_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_HealthFast_Complex_Charge | 50 | MS_ABomb_poison_04_HealthFast_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_Health_Complex_Charge | 50 | MS_ABomb_poison_04_Health_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_HealthgEXTD_Complex_Charge | 50 | MS_ABomb_poison_04_HealthgEXTD_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_ParalyzeScripted_Complex_Charge | 50 | MS_ABomb_poison_04_ParalyzeScripted_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_Reanimate_Complex_Charge | 50 | MS_ABomb_poison_04_Reanimate_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_Speed_Complex_Charge | 50 | MS_ABomb_poison_04_Speed_Complex_Explosion | 0x06 |
| MS_ABomb_poison_04_Venom_Complex_Charge | 50 | MS_ABomb_poison_04_Venom_Complex_Explosion | 0x06 |
| MS_ABomb_vanilla_frag_Charge | 50 | MS_ABomb_vanilla_frag_Explosion | 0x06 |
| MS_ABomb_vanilla_shrapnel_Charge | 50 | MS_ABomb_vanilla_shrapnel_Explosion | 0x06 |
| MS_ABomb_vanilla_particle_Charge | 50 | MS_ABomb_vanilla_particle_Explosion | 0x06 |
| MS_ABomb_vanilla_impact_Charge | 50 | MS_ABomb_vanilla_impact_Explosion | 0x06 |
| MS_ABomb_vanilla_incendiary_Charge | 50 | MS_ABomb_vanilla_incendiary_Explosion | 0x06 |

## MadScience_AlchemistBombs_Hydromeycel.esm: destructible data on statics (10)

Every one: one destruction stage that destroys the object and sets off the explosion.

| static | health | explosion | stage flags |
|---|---|---|---|
| MS_ABomb_HydroPeptide_Charge | 50 | MS_ABomb_HydroPeptide_Explosion | 0x06 |
| MS_ABomb_HydroMicrobial_Charge | 50 | MS_ABomb_HydroMicrobial_Explosion | 0x06 |
| MS_ABomb_HydroCarrier_Charge | 50 | MS_ABomb_HydroCarrier_Explosion | 0x06 |
| MS_ABomb_HydroSterile_Charge | 50 | MS_ABomb_HydroSterile_Explosion | 0x06 |
| MS_ABomb_HydroCatalytic_Charge | 50 | MS_ABomb_HydroCatalytic_Explosion | 0x06 |
| MS_ABomb_HydroPolymer_Charge | 50 | MS_ABomb_HydroPolymer_Explosion | 0x06 |
| MS_ABomb_HydroAdhesive_Charge | 50 | MS_ABomb_HydroAdhesive_Explosion | 0x06 |
| MS_ABomb_HydroImmune_Charge | 50 | MS_ABomb_HydroImmune_Explosion | 0x06 |
| MS_ABomb_HydroMetabolic_Charge | 50 | MS_ABomb_HydroMetabolic_Explosion | 0x06 |
| MS_ABomb_HydroSpicule_Charge | 50 | MS_ABomb_HydroSpicule_Explosion | 0x06 |

