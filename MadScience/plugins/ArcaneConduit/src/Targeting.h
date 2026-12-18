#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Targeting
{
	// Behavior keywords authored by the spell catalog. A SPEL carrying one of
	// these is identified at cast time; no INI list is required.
	inline constexpr const char* kChainKeyword = "Arc_Behavior_Chain";
	inline constexpr const char* kSelfKeyword = "Arc_Behavior_Self";
	inline constexpr const char* kBloomKeyword = "Arc_Behavior_Bloom";
	inline constexpr const char* kFieldKeyword = "Arc_Behavior_Field";
	inline constexpr const char* kWellKeyword = "Arc_Behavior_Well";
	inline constexpr const char* kFlailKeyword = "Arc_Behavior_Flail";

	// Flight: point-mass rounds. Motion rules (spiral / homing / orbit /
	// spirally) stack as charged steering and rotation forces — dual-cast
	// hangs a second keyword instead of replacing the path. Contact rules
	// (pierce / bounce / cluster) are independent flags on the same shot.
	inline constexpr const char* kSpiralKeyword = "Arc_Behavior_Spiral";
	inline constexpr const char* kHomingKeyword = "Arc_Behavior_Homing";
	inline constexpr const char* kOrbitKeyword = "Arc_Behavior_Orbit";
	inline constexpr const char* kPierceKeyword = "Arc_Behavior_Pierce";
	inline constexpr const char* kBounceKeyword = "Arc_Behavior_Bounce";
	inline constexpr const char* kClusterKeyword = "Arc_Behavior_Cluster";

	// Wave: geometry with a clock rather than a projectile. Pull / Push are
	// force along the same muzzle line as Beam -- the cutter / beam-gun
	// analogue -- not a second module and not a BeamProjectile wrap.
	inline constexpr const char* kBeamKeyword = "Arc_Behavior_Beam";
	inline constexpr const char* kPulseKeyword = "Arc_Behavior_Pulse";
	inline constexpr const char* kPullKeyword = "Arc_Behavior_Pull";
	inline constexpr const char* kPushKeyword = "Arc_Behavior_Push";

	// Conductor Stream: Tesla-style forked cascade (hold-to-channel). Not Wave.
	inline constexpr const char* kConductorStreamKeyword = "Arc_Behavior_ConductorStream";
	// Voltspike: discrete electric bolt (pierce + chain). Not Flight / Arcbolt.
	inline constexpr const char* kVoltspikeKeyword = "Arc_Behavior_Voltspike";
	// Arcing Bolt: forward arc-cone bolt with conserved charge. Not Voltspike.
	inline constexpr const char* kArcingBoltKeyword = "Arc_Behavior_ArcingBolt";
	// Frostwall Impact: lob → ground wall + freeze pulse + shatter shards.
	inline constexpr const char* kFrostwallKeyword = "Arc_Behavior_Frostwall";

	// A plate on the caster that spends incoming health damage from a budget.
	inline constexpr const char* kWardKeyword = "Arc_Behavior_Ward";
	// Aura that rides the caster. TES CloakEffect leftover; not a Field.
	inline constexpr const char* kCloakKeyword = "Arc_Behavior_Cloak";
	// Bubble that rides the caster and scales plugin dt. TES SlowTimeEffect leftover.
	inline constexpr const char* kSlowTimeKeyword = "Arc_Behavior_SlowTime";

	// Suit thrust as a delivery. Native BoostpackEffect (archetype 48).
	inline constexpr const char* kDashKeyword = "Arc_Behavior_Dash";

	// Cell-wide gravity scale. TESObjectCELL::SetGravityScale (ID 62781),
	// interiors only. Distinct from a Well and from Nullmass / Masshold.
	inline constexpr const char* kCellGKeyword = "Arc_Behavior_CellG";

	// Cell-wide Havok NP air density. hknpWorld::SetAirDensity (ID 160601).
	// Distinct from Planet.GetPressure (blast/beam stand-in) and from Wellflip.
	inline constexpr const char* kAirKeyword = "Arc_Behavior_Air";

	// Aggro weights, not TES CalmEffect / FrenzyEffect. Frenzy is
	// trigger-branch only; calm may fire on a root tap. Same module (Sway).
	inline constexpr const char* kFrenzyKeyword = "Arc_Behavior_Frenzy";
	inline constexpr const char* kCalmKeyword = "Arc_Behavior_Calm";

	// Flora verbs. Field.cpp only walks Actors; these own the FLOR scan.
	// Native ResetFloraEffect (51) and DropResourcesEffect (52).
	inline constexpr const char* kRegrowKeyword = "Arc_Behavior_Regrow";
	inline constexpr const char* kExtractKeyword = "Arc_Behavior_Extract";

	// Abyssal horror family. One module owns all eleven, the way Flight owns six.
	inline constexpr const char* kTendrilKeyword = "Arc_Behavior_Tendril";
	inline constexpr const char* kMawKeyword = "Arc_Behavior_Maw";
	inline constexpr const char* kEyeKeyword = "Arc_Behavior_Eye";
	inline constexpr const char* kMassKeyword = "Arc_Behavior_Mass";
	inline constexpr const char* kWeaveKeyword = "Arc_Behavior_Weave";
	inline constexpr const char* kWraithKeyword = "Arc_Behavior_Wraith";
	inline constexpr const char* kSeedKeyword = "Arc_Behavior_Seed";
	inline constexpr const char* kFleshKeyword = "Arc_Behavior_Flesh";
	inline constexpr const char* kRiftKeyword = "Arc_Behavior_Rift";
	inline constexpr const char* kParasiteKeyword = "Arc_Behavior_Parasite";
	inline constexpr const char* kFlytrapKeyword = "Arc_Behavior_Flytrap";

	// Weaponized spatial rupture. Not a teleport. Flavor is the SPEL Editor ID.
	inline constexpr const char* kPortalKeyword = "Arc_Behavior_Portal";

	// Telekinesis: a held physics field. Gyre is the orbiting mode so it
	// does not collide with Flight's Arc_Behavior_Orbit.
	inline constexpr const char* kLiftKeyword = "Arc_Behavior_Lift";
	inline constexpr const char* kCrushKeyword = "Arc_Behavior_Crush";
	inline constexpr const char* kThrowKeyword = "Arc_Behavior_Throw";
	inline constexpr const char* kSlamKeyword = "Arc_Behavior_Slam";
	inline constexpr const char* kGyreKeyword = "Arc_Behavior_Gyre";
	inline constexpr const char* kPlateKeyword = "Arc_Behavior_Plate";
	inline constexpr const char* kScatterKeyword = "Arc_Behavior_Scatter";
	inline constexpr const char* kRestrainKeyword = "Arc_Behavior_Restrain";

	// Payload tag, not a delivery: kinetics wound ElectromagneticHealth and
	// the victim is SetUnconscious at zero so Non-Lethal Framework can cuff.
	inline constexpr const char* kStunKeyword = "Arc_Behavior_Stun";

	// Payload tag, not a delivery: kinetics drain ENV soak then EnvDmg so
	// Entropy rad and world rad share the HUD meter.
	inline constexpr const char* kIrradiateKeyword = "Arc_Behavior_Irradiate";

	// Payload tag, not a delivery: embeds charging rune-nodes on live shots.
	// Charge accumulates in ARC::ChargedRunes; OnImpact Burst discharges AoE.
	inline constexpr const char* kChargedRunesKeyword = "Arc_Behavior_ChargedRunes";

	// Payload tag, not a delivery: chaos amplifier — Overheat ExtraInstability,
	// TriggerChaos microbursts, Construct Dump → OnBreak InstabilityPulse.
	inline constexpr const char* kWildmagicKeyword = "Arc_Behavior_Wildmagic";

	// Payload tag, not a delivery: Magi-Tech spellshape mutations
	// (ShotPatch on the live Conduit shot). Dual-cast hangs this on any
	// gun. Unique Magi-Tech SPELs keep a real delivery keyword plus this tag.
	inline constexpr const char* kMagitechKeyword = "Arc_Behavior_Magitech";

	// Physical Magi-Tech guns / melee. Not payload tags. Wand / staff / orb /
	// device (KW_MagitechCaster), whip/flail (KW_MagitechMelee), alchemical
	// launcher Mk I–III / Flamelord (KW_MagitechLauncher).
	inline constexpr const char* kMagitechCasterKeyword = "KW_MagitechCaster";
	inline constexpr const char* kMagitechMeleeKeyword = "KW_MagitechMelee";
	inline constexpr const char* kMagitechLauncherKeyword = "KW_MagitechLauncher";

	// Physical Magi-Tech WEAP tags (not SPEL deliveries). Imbue coats
	// KW_MagitechMelee on bash and KW_MagitechLauncher on the lobbed shell.

	// Payload tag, not a delivery: self-replicating heads on impact / break.
	inline constexpr const char* kHydraKeyword = "Arc_Behavior_Hydra";

	// Payload tag, not a delivery: detonation splitter that divides one paid
	// budget into sub-munitions. Distinct from kClusterKeyword (Flight shape).
	inline constexpr const char* kClusterBombKeyword = "Arc_Behavior_ClusterBomb";

	// Payload tag, not a delivery: hits do not stop the shot. Distinct from
	// kPierceKeyword (Flight/Saw contact shape).
	inline constexpr const char* kPiercingKeyword = "Arc_Behavior_Piercing";

	// Payload tag, not a delivery: splits a live shot into children of the
	// same spell (timer / impact / proximity). Divides one budget. Distinct
	// from kHydraKeyword (pays extra heads) and kClusterBombKeyword (impact
	// rupture). Not a travel shape.
	inline constexpr const char* kForkingKeyword = "Arc_Behavior_Forking";

	// Payload tag, not a delivery: distance mitosis of a live shot.
	// Two equal halves (mirrored V) or four on a forward X. Conserved 1/N.
	// Distinct from kForkingKeyword (cone / timer / HeadStrength),
	// kClusterBombKeyword (impact scatter), and kTwiningKeyword (pair from launch).
	inline constexpr const char* kSplitterKeyword = "Arc_Behavior_Splitter";

	// Payload tag / consumption trigger: live shot becomes a field that eats
	// hostiles and other plugin rounds. Not Wildmagic, not DimRift, not Well.
	inline constexpr const char* kDevouringChaosKeyword = "Arc_Behavior_DevouringChaos";

	// Payload tag, not a delivery: target lock + angular steering on any
	// ranged shot. Distinct from kHomingKeyword (Flight/Saw travel shape).
	inline constexpr const char* kSeekingKeyword = "Arc_Behavior_Seeking";

	// Payload tag, not a delivery: programmable gravity overlay on a live
	// shot. Distinct from kCellGKeyword (cell scale) and kWellKeyword
	// (pull toward the nearest body). Not a travel shape.
	inline constexpr const char* kGravityMatrixKeyword = "Arc_Behavior_GravityMatrix";

	// Flight motion keyword: charged spin force. Dual-cast hangs it on Magma
	// / Meteorite / Flight. Distinct from kSpiralKeyword (same family, simpler
	// spin) and from kColdSpiralKeyword (Spiral Cold delivery).
	inline constexpr const char* kSpirallyKeyword = "Arc_Behavior_Spirally";

	// Payload tag, not a delivery: linked pair around a shared centerline.
	// Distinct from kSpirallyKeyword (one-shot spin), kSpiralKeyword (Flight
	// corkscrew), Forking / Splitter / ClusterBomb / Hydra. Extra emitters
	// fatten radius/rate, never a third strand.
	inline constexpr const char* kTwiningKeyword = "Arc_Behavior_Twining";

	// Payload tag, not a delivery: harvest kinetic + residual arcane into
	// PotentialEnergy and open a viscous slow field. Dual-cast hangs it.
	inline constexpr const char* kEnergyLeachKeyword = "Arc_Behavior_EnergyLeach";

	// Spell trigger, Mini Twister class: socket OnImpact / OnBreak / OnTimer.
	// A root tap no-ops. Dual-cast hangs it (IsTriggerSpell). Opens a pulsing
	// weather field at the hanging origin. Distinct from kMiniTwisterKeyword
	// (wind-column), kMagneticTwisterKeyword (magnetic delivery),
	// kGravityMatrixKeyword (force overlay), kWellKeyword (Field Well), and
	// kGroundburstKeyword (terrain-dump payload).
	inline constexpr const char* kStormKeyword = "Arc_Behavior_Storm";

	// Payload tag, not a delivery: convert a live shot that strikes terrain
	// or static world geometry into an AOE dump at that point. Actor hits
	// do not convert. Distinct from kClusterBombKeyword, Nova, Hollow Burst,
	// kStormKeyword, and Bloom.
	inline constexpr const char* kGroundburstKeyword = "Arc_Behavior_Groundburst";

	// Kinematic energy-gel rat seeker pool. Conjuration delivery, not a
	// payload tag and not a trigger. Root tap Fire()s.
	inline constexpr const char* kRatSwarmKeyword = "Arc_Behavior_RatSwarm";

	// Payload tag, not a delivery: flicker Phased Out / Phased In on a live
	// shot. Out ghosts walls (ProcessImpacts, never UpdateImpl). In hits.
	// Distinct from kPiercingKeyword, kDimRiftKeyword, kCloakKeyword, and
	// kShadowVortexKeyword.
	inline constexpr const char* kShadowphaseKeyword = "Arc_Behavior_Shadowphase";

	// Payload tag, not a delivery: high-arc ballistic fuse on any ranged
	// shot. Dual-cast hangs it. Distinct from Flight bounce, Cluster Bomb
	// (impact split), and Magma's own gravity. Still the base spell.
	inline constexpr const char* kLobbingGrenadeKeyword = "Arc_Behavior_LobbingGrenade";

	// Placeables and loitering seekers. One module owns all three.
	inline constexpr const char* kMineKeyword = "Arc_Behavior_Mine";
	inline constexpr const char* kTurretKeyword = "Arc_Behavior_Turret";
	inline constexpr const char* kDroneKeyword = "Arc_Behavior_Drone";
	inline constexpr const char* kImbueKeyword = "Arc_Behavior_Imbue";

	// Spinning discs. Motion/contact keywords on the same SPEL are read by
	// the Saw module (dispatch checks Saw before Flight). Embed sticks and grinds.
	inline constexpr const char* kSawKeyword = "Arc_Behavior_Saw";
	inline constexpr const char* kEmbedKeyword = "Arc_Behavior_Embed";

	inline constexpr const char* kChaosBallsKeyword = "Arc_Behavior_ChaosBalls";
	inline constexpr const char* kLightningOrbKeyword = "Arc_Behavior_LightningOrb";
	inline constexpr const char* kMeteoriteKeyword = "Arc_Behavior_Meteorite";
	inline constexpr const char* kColdSpiralKeyword = "Arc_Behavior_ColdSpiral";
	inline constexpr const char* kDimRiftKeyword = "Arc_Behavior_DimRift";

	// High-cost Vitalics repair sphere. Overflow becomes a 2× corruption DOT.
	inline constexpr const char* kRepairKeyword = "Arc_Behavior_Repair";

	// GPU-liquid glob / stream. MaterialID from the compiled branch.
	inline constexpr const char* kLiquidKeyword = "Arc_Behavior_Liquid";

	// Hydromancy volumes on GPU SPH. Root tap Fire()s. Not Liquid, not MiniTwister.
	inline constexpr const char* kHydroKeyword = "Arc_Behavior_Hydro";

	// Grenade-arc overhead delivery. Mouse aim picks the landing; the seed
	// lobs high so the blast arrives from above. Waterfall / Icefall / any
	// dual-cast overhead AOE. Not Hydro (the column), not LobbingGrenade.
	inline constexpr const char* kMortarKeyword = "Arc_Behavior_Mortar";

	// Living liquid construct: deformable swarm, same MaterialID on split
	// minions, merge into the leader, DeathOf, no Actor corpse.
	inline constexpr const char* kHostKeyword = "Arc_Behavior_Host";

	// Corpse-seeded Host variant. Fabrication, not reanimate. One corpse
	// per emitter; extra projectiles are the only way to eat more.
	inline constexpr const char* kAmalgamKeyword = "Arc_Behavior_Amalgam";

	// Hold-to-charge caustic vine orb. Own module (not Flight, not Flytrap).
	inline constexpr const char* kVineOrbKeyword = "Arc_Behavior_VineOrb";

	// Charged elemental cone. Own module (not ChaosBalls, not Wave Beam).
	inline constexpr const char* kDragonBreathKeyword = "Arc_Behavior_DragonBreath";

	// Focused fire volume along a spline. Own module (not Dragon Breath cone, not Wave beam).
	inline constexpr const char* kFlameLanceKeyword = "Arc_Behavior_FlameLance";

	// Elin MagicPlus ports. One SFSE module; per-spell profiles pick delivery.
	inline constexpr const char* kElinKeyword = "Arc_Behavior_Elin";

	// Magi-Tech spellshape payload tag. Not a delivery. Dual-cast hangs this
	// on any Conduit gun. MagiTechRuntime mutates the live shot (Havok
	// primitive radius/layer, pierce/bounce/homing, lifeScale). Unique
	// Magi-Tech SPELs keep a real delivery keyword plus this tag.

	// High-mass pressurized volcanic-glass sphere. Own module (not Meteorite).
	inline constexpr const char* kMagmaOrbKeyword = "Arc_Behavior_MagmaOrb";

	// Hanging capacitor trigger. Not Lightning Orb. Root tap no-ops.
	inline constexpr const char* kElectricOrbKeyword = "Arc_Behavior_ElectricOrb";

	// Micro-vortex spell trigger. Not Spiral Cold, not Gravity Matrix, not Flight.
	// Root tap no-ops. Dual-cast hangs on any live delivery.
	inline constexpr const char* kMiniTwisterKeyword = "Arc_Behavior_MiniTwister";

	// Reaction trigger: intercept / hold incoming projectiles. Root tap no-ops.
	inline constexpr const char* kCatchProjectileKeyword = "Arc_Behavior_CatchProjectile";

	// Reaction trigger: intercept → convert → reflect. Not CatchProjectile.
	// Root tap no-ops. Immediate parry counter-shot.
	inline constexpr const char* kReflectEnergyKeyword = "Arc_Behavior_ReflectEnergy";

	// Biogenesis spell trigger. Not Flora, Vine Orb, Flytrap, Horror Seed, Host.
	// Root tap no-ops. Dual-cast hangs on any live delivery.
	inline constexpr const char* kBurgeoningGrowthKeyword = "Arc_Behavior_BurgeoningGrowth";

	// Self-propagating tether delivery (Ensnare-style). Root tap lashes a
	// primary host, then living chains spread. Not Host, not Anchorchain,
	// not Flail. Dual-cast hangs payloads on this SPEL; Electric Orb / Mini
	// Twister still hang onto it as triggers.
	inline constexpr const char* kHostOfChainsKeyword = "Arc_Behavior_HostOfChains";

	// Rotating shadow singularity. Host of Chains dual-path: root tap Fire()s,
	// dual-cast Hang()s, grid branches Fire as hanging primary. Not Mini
	// Twister, not Gravity Matrix, not Dim Rift, not Cloak.
	inline constexpr const char* kShadowVortexKeyword = "Arc_Behavior_ShadowVortex";

	// Focused stored packet of electricity. Host of Chains dual-path: root tap
	// Fire()s (hold concentrates, release dumps one ArcPath strike); dual-cast
	// Hang()s; grid branches Fire as hanging primary. Not Conductor Stream,
	// not Voltspike, not Electric Orb, not Lightning Orb.
	inline constexpr const char* kElectricChargeKeyword = "Arc_Behavior_ElectricCharge";

	// Spectral Needle Shower. Host of Chains dual-path: root tap Fire()s a
	// hold-to-channel ice volley that phases gas↔needle; dual-cast Hang()s;
	// grid branches Fire as hanging primary. Not Spiral of Cold, not Frostwall.
	inline constexpr const char* kNeedleShowerKeyword = "Arc_Behavior_NeedleShower";

	// Magnetic Twister. Host of Chains dual-path: root tap Fire()s a rotating
	// magnetic vortex; dual-cast Hang()s; grid branches Fire as hanging primary.
	// Not Mini Twister, not Shadow Vortex, not Gravity Matrix.
	inline constexpr const char* kMagneticTwisterKeyword = "Arc_Behavior_MagneticTwister";

	// Shrinkwarp. Host of Chains dual-path: root tap Fire()s a hold-to-channel
	// shrink + warp tunnel; dual-cast Hang()s; grid branches Fire as hanging
	// primary. Not Boost, Shadowphase, Dim Rift, Cloak, or Portal.
	inline constexpr const char* kShrinkwarpKeyword = "Arc_Behavior_Shrinkwarp";
	// --- Opt theme modules (Clockwork / Runics / Tactics / Illumination / …) ---
	inline constexpr const char* kHorologyKeyword = "Arc_Behavior_Horology";
	inline constexpr const char* kSteamConeKeyword = "Arc_Behavior_SteamCone";
	inline constexpr const char* kRatchetKeyword = "Arc_Behavior_Ratchet";
	inline constexpr const char* kCograilKeyword = "Arc_Behavior_Cograil";
	inline constexpr const char* kGlyphKeyword = "Arc_Behavior_Glyph";
	inline constexpr const char* kWatchRuneKeyword = "Arc_Behavior_WatchRune";
	inline constexpr const char* kLaneKeyword = "Arc_Behavior_Lane";
	inline constexpr const char* kStarSpikeKeyword = "Arc_Behavior_StarSpike";
	inline constexpr const char* kUmbraKeyword = "Arc_Behavior_Umbra";
	inline constexpr const char* kStakeKeyword = "Arc_Behavior_Stake";
	inline constexpr const char* kPrismKeyword = "Arc_Behavior_Prism";
	inline constexpr const char* kCryoCrustKeyword = "Arc_Behavior_CryoCrust";
	inline constexpr const char* kTacticsDashKeyword = "Arc_Behavior_TacticsDash";
	inline constexpr const char* kBreachMarkKeyword = "Arc_Behavior_BreachMark";
	inline constexpr const char* kTracerNetKeyword = "Arc_Behavior_TracerNet";
	inline constexpr const char* kPilotSealKeyword = "Arc_Behavior_PilotSeal";
	inline constexpr const char* kGravTetherKeyword = "Arc_Behavior_GravTether";
	inline constexpr const char* kLatticeKeyword = "Arc_Behavior_Lattice";


	// Celestial angel family. Autonomous constructs with triple-resource lifecycle.
	inline constexpr const char* kAngelSeraphKeyword = "Arc_Behavior_AngelSeraph";
	inline constexpr const char* kAngelCherubKeyword = "Arc_Behavior_AngelCherub";
	inline constexpr const char* kAngelOphanimKeyword = "Arc_Behavior_AngelOphanim";

	[[nodiscard]] bool IsFieldSpell(RE::SpellItem* a_spell);

	// A well is a field that also drags bodies to its core. It is tested
	// separately because the pull is what makes it dangerous, but it is a field
	// for every other purpose -- so IsFieldSpell is true for a well too.
	[[nodiscard]] bool IsWellSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsFlailSpell(RE::SpellItem* a_spell);

	// True for any of the six Flight behaviours. The module reads the specific
	// keyword itself to pick a motion and contact rule, so the dispatch only
	// needs to know which module owns the spell.
	[[nodiscard]] bool IsFlightSpell(RE::SpellItem* a_spell);

	// True for a beam, a pulse, or a pull / push ray.
	[[nodiscard]] bool IsWaveSpell(RE::SpellItem* a_spell);

	// Tesla-style forked cascade. Keyword and/or claimed Editor ID.
	[[nodiscard]] bool IsConductorStreamSpell(RE::SpellItem* a_spell);

	// Discrete electric bolt. Keyword and/or claimed Editor ID.
	[[nodiscard]] bool IsVoltspikeSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsArcingBoltSpell(RE::SpellItem* a_spell);

	// Frostwall Impact. Keyword and/or claimed Editor ID.
	[[nodiscard]] bool IsFrostwallSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsWardSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsCloakSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsSlowTimeSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsBoostSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsCellGSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsAirSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsFrenzySpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsCalmSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsSwaySpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsFloraSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsHorrorSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsPortalSpell(RE::SpellItem* a_spell);

	// True for any of the eight telekinesis behaviours.
	[[nodiscard]] bool IsTelekinesisSpell(RE::SpellItem* a_spell);

	// True for a mine, a turret, or a guided drone.
	[[nodiscard]] bool IsDeviceSpell(RE::SpellItem* a_spell);

	// Coat on the Conduit's melee/bash. Gun projectile hits are excluded.
	[[nodiscard]] bool IsImbueSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsSawSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsAngelSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsChaosBallSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsLightningOrbSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsMeteoriteSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsSpiralColdSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsDimRiftSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsRepairSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsLiquidSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsHydroSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsMortarSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsHostSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsAmalgamSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsVineOrbSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsDragonBreathSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsFlameLanceSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsElinSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsMagitechSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsMagmaOrbSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsElectricOrbSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsMiniTwisterSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsStormSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsCatchProjectileSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsReflectEnergySpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsBurgeoningGrowthSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsHostOfChainsSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsRatSwarmSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsShadowVortexSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsElectricChargeSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsNeedleShowerSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsMagneticTwisterSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsShrinkwarpSpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsHorologySpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsSteamConeSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsRatchetSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsCograilSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsGlyphSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsWatchRuneSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsLaneSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsStarSpikeSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsUmbraSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsStakeSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsPrismSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsCryoCrustSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsTacticsDashSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsBreachMarkSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsTracerNetSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsPilotSealSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsGravTetherSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsLatticeSpell(RE::SpellItem* a_spell);

	// Ship-weapon / mantle compile gate. Ship fire casts as the seated pilot;
	// caster-self and caster-cell verbs then hit the cockpit, not space.
	// Handheld Conduit is unaffected. scale-interior is reserved for spells
	// that resize the living hull group (not Shrinkwarp on the pilot).
	enum class ShipCastPolicy : std::uint8_t
	{
		kOk = 0,
		kForbid,
		kScaleInterior
	};

	[[nodiscard]] ShipCastPolicy ShipCastOf(RE::SpellItem* a_spell);
	[[nodiscard]] constexpr std::string_view ShipCastName(ShipCastPolicy a_policy) noexcept
	{
		using namespace std::string_view_literals;
		switch (a_policy) {
		case ShipCastPolicy::kForbid:
			return "forbid"sv;
		case ShipCastPolicy::kScaleInterior:
			return "scale-interior"sv;
		default:
			return "ok"sv;
		}
	}

	// Dual-cast hang policy. Two layers so community Arc_Spell_* runes pick up
	// mods and triggers without a C++ list, while named combos can still do
	// extra work:
	//
	//   Generic  - payload tags, trigger SPELs, Host of Chains / Shadow Vortex /
	//              Electric Charge / Needle Shower / Magnetic Twister / Shrinkwarp (base spells that also hang), and travel/contact forces hang on whatever is
	//              already flying (plugin delivery or discovered community rune).
	//              Seeking on a third-party bolt is the same path as Seeking on
	//              Magma.
	//   Special  - Magma-family Bloom/Well/Field/Pull rescales, Saw-on-Saw
	//              stacking, DimRift hanging Portal/Chain/Lightning/Horror.
	//              Gravity Matrix / Electric Orb / Burgeoning / Host of Chains
	//              already hang via the generic layer; DimRift reads them as
	//              mouth synergies. These extras must not be required for the
	//              generic hang to work.
	[[nodiscard]] bool IsPayloadTagSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsTriggerSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsTravelForceSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool HangsAsPayload(RE::SpellItem* a_live, RE::SpellItem* a_incoming);

	// Special Magma / Meteorite / Spiral Cold / Dim Rift rescales only:
	// Bloom, Well, Field, Pull. Travel forces are IsTravelForceSpell (generic).
	[[nodiscard]] bool IsMeteoriteFlavorSpell(RE::SpellItem* a_spell);

	// Whether a spell is a *delivery*: something the plugin flies, hooks or
	// detonates itself rather than handing straight to the engine.
	//
	// This is what a dual-cast mutation grafts. Fusing takes the delivery from
	// one loadout and the element from the other, so the question "does this
	// spell define a shape?" has to be answerable without knowing which shape.
	// kSelfKeyword is deliberately not a delivery -- it changes who the spell
	// lands on, not how it travels. kStunKeyword is the same kind of tag: it
	// changes the damage type of whatever delivery it rides, not the shape.
	// kIrradiateKeyword is the rad sibling: kinetics drain EnvDmg / soak
	// instead of Health so spell rad and world rad share one meter.
	// kChargedRunesKeyword is also a payload tag: charging rune-nodes on
	// live shots that Burst on impact — not a travel shape.
	// kWildmagicKeyword is the chaos sibling: Overheat instability and
	// Construct break mutations, not a travel shape.
	// kMagitechKeyword is Magi-Tech spellshape ShotPatch on the live shot.
	// Not a delivery. Dual-cast hangs it. Unique Magi-Tech SPELs keep a
	// real delivery plus this tag.
	// kMagitechMeleeKeyword / kMagitechLauncherKeyword are physical WEAP
	// tags. Imbue coats those weapons; they are not SPEL deliveries.
	// kHydraKeyword grows extra heads of the same delivery on impact,
	// break, kill, overcharge, or potential threshold. Not a delivery.
	// kClusterBombKeyword ruptures a delivery into subs that divide one
	// paid budget. Not a delivery. Not kClusterKeyword.
	// kPiercingKeyword keeps the parent travelling after a hit. Not a
	// delivery. Not kPierceKeyword.
	// kForkingKeyword splits a live shot into children of that spell
	// (timer / proximity / impact). Divides one budget. Not Hydra, not
	// Cluster Bomb, not a delivery.
	// kSplitterKeyword cleaves a live shot at distance into equal halves
	// (mirrored) or a four-way lattice (orthogonal). Not Forking (cone /
	// timer), not Cluster Bomb (impact), not Twining (pair from launch).
	// kDevouringChaosKeyword turns a live shot into a consumption field.
	// kSeekingKeyword locks a hostile and steers under an angular cap.
	// Not a delivery. Not kHomingKeyword.
	// kSpirallyKeyword is a Flight motion keyword: charged spin force on
	// the live shot. Dual-cast hangs it on any delivery (HangsAsPayload).
	// Distinct from kSpiralKeyword (same family, simpler spin) and from
	// Spiral Cold (ice delivery).
	// kTwiningKeyword is a payload tag: a linked pair around the delivery's
	// centerline. Dual-cast hangs it. Not a trigger, not a second SPEL.
	// kEnergyLeachKeyword harvests kinetic + residual arcane into PotentialEnergy
	// and opens a slow field. Not a delivery.
	// kStormKeyword is a hanging weather trigger (Mini Twister class). Root
	// tap no-ops. Dual-cast hangs it. IsDeliverySpell so FireBranch can
	// dispatch Storm::Fire(). Not Mini Twister, Magnetic Twister, Gravity
	// Matrix, Field Well, or Groundburst.
	// kGroundburstKeyword converts a terrain impact into an AOE dump. Not a
	// delivery. Not Cluster Bomb, Nova, Hollow Burst, Storm, or Bloom.
	// kShadowphaseKeyword flickers a live shot between ghost and solid.
	// Not a delivery. Not Piercing, Dim Rift, Cloak, or Shadow Vortex.
	// kElectricChargeKeyword is a delivery: a focused stored packet dumped as
	// one ArcPath strike. Dual-cast also hangs it (HangsAsPayload).
	// kLobbingGrenadeKeyword lobs the live shot on a ballistic fuse
	// (impact / timer / proximity / airburst). Not a delivery. Not Cluster Bomb.
	// A ward *is* a delivery: the plate is the
	// shape, and fusion grafts an element onto the return hit. A cloak is a
	// delivery: the shroud is the shape, and fusion grafts an element onto
	// whoever steps into the radius. A slow-time bubble is a
	// delivery: the dilation is the shape, and fusion grafts an element onto
	// whoever is inside. A boost dash is a delivery: the lunge is the
	// shape, and fusion grafts an element onto the wake and the hover beam. A
	// flora field or extractor is a delivery: the zone or the beam is the
	// shape, fusion grafts an element onto hostiles inside it, and the native
	// verb lands on FLOR. A cell-g flip is a delivery: the cell scale is the
	// shape. Fusion still grafts an element, but the module ignores payloads
	// -- this is a room verb, not a hit. An air-density flip is the same
	// kind of room verb: Havok NP drag for the cell, payloads ignored. An imbue is
	// a delivery: the coat is the shape, and fusion grafts an element onto
	// the bash. A saw is a delivery: the disc is the shape. Embed is a
	// contact rule on that disc, not a shape of its own.
	[[nodiscard]] bool IsDeliverySpell(RE::SpellItem* a_spell);

	[[nodiscard]] bool IsSelfSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsChainSpell(RE::SpellItem* a_spell);
	[[nodiscard]] bool IsBloomSpell(RE::SpellItem* a_spell);

	// Living combat target, or nullptr.
	[[nodiscard]] RE::Actor* CombatTarget(RE::Actor* a_caster);

	[[nodiscard]] std::vector<RE::Actor*> HostilesNearPoint(
		RE::Actor* caster, const RE::NiPoint3& center, float range);

	// Hostiles within a_range of a_caster, nearest first. a_exclude is skipped.
	[[nodiscard]] std::vector<RE::Actor*> HostilesInRange(
		RE::Actor*                     a_caster,
		float                          a_range,
		const std::vector<RE::Actor*>* a_exclude = nullptr);

	[[nodiscard]] RE::Actor* NearestHostile(
		RE::Actor*                     a_caster,
		float                          a_range,
		const std::vector<RE::Actor*>* a_exclude = nullptr);

	// Snapshot ProcessLists once per SFSE tick so Collect does not walk
	// high/middle handles on every splash / hop / field query.
	void BeginFrame();

// Living actors within a_range of a_origin, nearest first, excluding the
// origin itself. Hostility is deliberately not considered: a body thrown by
// the chain hits whatever happens to be in the way.
[[nodiscard]] std::vector<RE::Actor*> ActorsInRange(RE::Actor* a_origin, float a_range);

// The same search around an arbitrary point rather than a reference, for
// things that have a position but are not in the world -- a bolt in flight, a
// detonation. a_anchor only supplies the cell to walk, so it can be the
// caster. Hostility is not considered here either: a fireball burns whoever
// is standing in it.
[[nodiscard]] std::vector<RE::Actor*> ActorsNearPoint(
	RE::TESObjectREFR*  a_anchor,
	const RE::NiPoint3& a_point,
	float               a_range,
	RE::Actor*          a_exclude = nullptr);

	// Dead actors near a_point, nearest first. NonLethal-downed bodies are
	// not corpses. The player is never a donor.
	[[nodiscard]] std::vector<RE::Actor*> CorpsesNearPoint(
		RE::TESObjectREFR*  a_anchor,
		const RE::NiPoint3& a_point,
		float               a_range);

	// Self-tagged spells return the caster. Everything else prefers the combat
	// target, then the nearest hostile. While a frenzy hold is live AND the
	// call is a trigger-branch Fire, living actors count as hostiles so a
	// chained shot can pick anyone. Offensive spells with nobody to hit
	// return nullptr -- they must not land on the caster.
	[[nodiscard]] RE::Actor* PickSpellTarget(RE::Actor* a_caster, RE::SpellItem* a_spell);
}
