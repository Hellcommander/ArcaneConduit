#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace RE
{
	class SpellItem;
}

namespace ARC
{
	// The Conduit's spell model, borrowed from Mages of Mystralia: a few base
	// forms combined with orthogonal component axes, so a small number of parts
	// yields a large number of distinct spells.
	//
	//   Form     - how the spell is delivered (bolt, beam, area, self, ward...)
	//   Element  - the payload applied to whatever it hits (fire, frost, shock...)
	//   Modifier - reshapes the cast (cheaper, stronger, layered extra effects)
	//   Trigger  - chains a whole second form+element when a condition fires
	//
	// Form and Element are deliberately separate axes composed at runtime rather
	// than pre-authored combinations. That is what makes the system scale: F
	// forms and E elements need F+E records but produce F*E spells, and adding
	// triggers multiplies the space again. Pre-authoring every combination as
	// its own SPEL would need F*E records and collapse under its own weight.

	// One entry from [Spells]: a base rune.
	//
	// A base rune is a *complete* spell, not a delivery method. Modifiers
	// reshape it, and a trigger branch carries its own different spell, so
	// "Emberlance" is one rune rather than a Bolt form plus a Fire element.
	//
	// Base runes occupy no capacity. Capacity is the budget for *variants* --
	// triggers that turn one cast into several, and the drawback mods that buy
	// those variants room. What a heavy form occupies instead is the essence
	// reservoir: Ball and Chain is free to install and expensive to throw,
	// which is the point of a graviton core.
	struct FormDef
	{
		std::string displayName;
		std::string spellEditorID;
		float       essenceCost{ 10.0f };

		// HAZD placed when this spell puts a zone down, for field, well, and
		// portal behaviours. Empty for everything else, and for a field or
		// portal spell that has not been given one -- which renders as an
		// invisible zone, so it is worth a warning rather than a silent pass.
		//
		// Per spell rather than per behaviour because a cryo storm and a nanite
		// cloud are the same behaviour and must not look the same.
		std::string hazardEditorID;
		// GPU-liquid / mesh-split profile. Catalog name or ARCANE_FLUID_01.
		// Empty falls back to gel at splash time.
		std::string material;
		// Physics school tag (Pyrolysis, Cryonics, …). Overlay on split table.
		std::string school;
		// Body / projectile lifetime in seconds. Required for life-scale mods
		// (Swelling Charge) and other over-life ramps. 0 at load is filled from
		// DefaultFormLife() so every form has a usable clock.
		float lifeSeconds{ 0.0f };
	};

	// One entry from [Elements]: the payload applied on impact.
	//
	// Kept separate from the form so "firebolt" and "frostbolt" are one form
	// plus two elements, not two hand-authored spells.
	struct ElementDef
	{
		std::string displayName;
		std::string payloadSpellEditorID;
		float       costMultiplier{ 1.0f };
		float       capacity{ 20.0f };
	};

	// One entry from [Modifiers]: the Conduit's remaining slots.
	//
	// Horizontal balance for modifiers and triggers. Capacity (and essence)
	// is still the vertical cost of fitting a rune; rank is how many copies
	// of *that* rune one spell may carry. Common is unlimited. Rare 3, Epic 2,
	// Unique 1, Mythic 1 plus a spell-wide cap of one Mythic rune at all.
	enum class RuneRank : std::uint8_t
	{
		kCommon = 0,
		kRare,
		kEpic,
		kUnique,
		kMythic
	};

	[[nodiscard]] constexpr std::uint32_t RankCopyLimit(RuneRank a_rank) noexcept
	{
		switch (a_rank) {
		case RuneRank::kRare:
			return 3;
		case RuneRank::kEpic:
			return 2;
		case RuneRank::kUnique:
		case RuneRank::kMythic:
			return 1;
		default:
			return 0;
		}
	}

	[[nodiscard]] std::string_view RankDisplayName(RuneRank a_rank);
	[[nodiscard]] RuneRank         ParseRuneRank(std::string_view a_text);

	// A modifier cannot rewrite a SPEL's magnitude -- that is baked into its
	// MagicEffects with no supported runtime edit. So a modifier reshapes a cast
	// the two ways that *are* expressible at runtime: it scales the essence
	// cost, and it layers additional SPELs onto the cast. "Stronger bolt" is
	// therefore authored as an extra damage spell, not a magnitude multiplier.
	struct ModifierDef
	{
		std::string displayName;
		// Applied multiplicatively with every other equipped modifier.
		float costMultiplier{ 1.0f };
		// Cast in addition to the rest of the spell. Optional.
		std::string addSpellEditorID;
		// Replaces the form's spell entirely. Optional; last slot wins.
		std::string overrideSpellEditorID;
		// Extra projectiles the modifier adds. For a physical behaviour like the
		// chain, each extra projectile is another tether: they superpose, so
		// their impulses add and the energy delivered grows with the square of
		// the count. Modifiers stack, so two +1 modifiers give three chains.
		std::uint32_t extraProjectiles{ 0 };
		// Negative for a drawback modifier, which is how capacity is bought
		// back so an expensive trigger still fits.
		float capacity{ 28.0f };
		// Extra heat and essence a drawback rune inflicts, as multipliers on
		// what the cast would otherwise cost. These are what make a negative
		// capacity honest: giving budget back has to hurt somewhere, and the
		// two places it can hurt are the heat curve and the reservoir.
		float heatMultiplier{ 1.0f };
		float essenceMultiplier{ 1.0f };
		// Added chance per cast that the spell misfires, on top of whatever the
		// capacity load already contributes. An unstable channel is a drawback
		// worth real capacity precisely because it can waste the cast.
		float instability{ 0.0f };
		// Copy-limit rank. Independent of capacity: a Unique rune can be cheap
		// to fit and still refuse a second copy.
		RuneRank rank{ RuneRank::kCommon };

		[[nodiscard]] std::uint32_t CopyLimit() const noexcept
		{
			return RankCopyLimit(rank);
		}
	};

	// When a trigger's chained spell fires.
	//
	// Two families:
	//   Event kinds (impact, kill, damaged, broken) are raised by the SFSE plugin from
	//   the frame tick and from delivery modules that actually landed a hit.
	//   Papyrus NotifyTrigger is only a fallback when that tick is missing.
	//   Clock kinds are evaluated in Update (delay, periodic, essence, travel,
	//   tension, speed).
	enum class TriggerKind : std::uint8_t
	{
		kNone = 0,

		// --- event (raised natively by the plugin) ---
		// The spell hit something.
		kImpact,
		// The caster killed something.
		kOnKill,
		// The caster took damage.
		kOnDamaged,

		// --- self-evaluated (handled in Update) ---
		// Fires once, a fixed delay after the cast.
		kDelay,
		// Fires repeatedly on an interval, uiRepeats times.
		kPeriodic,
		// Fires when the reservoir drops below fThreshold (as a 0-1 fraction).
		kOnLowEssence,

		// --- Echoes of Mystralia spawn / travel (plugin-side, no Papyrus) ---
		// Parent branch just fired. Rolling Stone, Spiraling Rage.
		kOnCast,
		// Parent delivery has flown threshold units. Tutorial boomerang:
		// farther travel = more procs, up to uiRepeats.
		kOnDistance,

		// --- physics quantities the plugin already measures (no Havok wrap) ---
		// A tether/well/flail yank this frame exceeded threshold (u/s).
		kOnTension,
		// A tracked body is flying faster than threshold (u/s).
		kOnSpeed,
		// A DEST construct snapped. Raised from OnDestroyed, same as impact.
		kOnBroken,

		// Held mass this frame exceeded threshold (actor-mass units).
		kOnMass,
		// A live TK field's stored potential exceeded threshold.
		kOnPotential,
		// Weakest live DEST construct dropped below threshold (0-1 fraction).
		kOnDurability,

		kTotal
	};

	// One entry from [Triggers]. This is the combinatorial multiplier: a trigger
	// chains an entire second form+element off the first.
	struct TriggerDef
	{
		std::string displayName;
		TriggerKind kind{ TriggerKind::kNone };
		float       costMultiplier{ 1.25f };
		// Delay before firing, and the interval between repeats for kPeriodic.
		float delaySeconds{ 1.0f };
		// How many times a kPeriodic or kOnDistance branch fires.
		std::uint32_t repeats{ 3 };
		// Reservoir fraction that arms kOnLowEssence, or flight distance in
		// engine units for kOnDistance (Rolling Stone's cousin: the farther
		// the parent flies, the more times this fires, up to uiRepeats).
		float threshold{ 0.25f };
		// Triggers are the expensive half of a loadout: a trigger rune is what
		// turns one cast into several, so it is charged accordingly. Negative
		// for a limiting trigger -- a slow one, a short-ranged one -- which
		// buys capacity back the same way a drawback modifier does.
		float capacity{ 140.0f };
		// Fraction of the live potential reservoir this trigger spends when
		// its condition fires (0-1). Power of the hanging branch is that
		// slice, not a second full-cost cast. 0 keeps the old Mystralia chain
		// (no drain, full branch) for spawn/clock kinds that fire before
		// physics has stored anything.
		float consumePercent{ 0.0f };
		// True when this rune detonates leftover energy as a radial shell
		// (Blast Nova). Kind is still the condition (impact, kill, broken…).
		bool nova{ false };
		RuneRank rank{ RuneRank::kCommon };

		[[nodiscard]] std::uint32_t CopyLimit() const noexcept
		{
			return RankCopyLimit(rank);
		}
	};

	// One entry from [ProjectileTuning] or [HazardTuning]: named fields to write
	// onto a record after the load order has settled.
	//
	// Fields are carried as name/value pairs rather than a fixed struct because
	// the point is to write *only* what was asked for. A record has no "unset"
	// value to compare against, so anything not named here has to be left
	// exactly as the ESM authored it.
	struct RecordTweak
	{
		std::string                                editorID;
		std::vector<std::pair<std::string, float>> fields;
	};

	// One entry from [ShotPatch]: per-instance overrides for a live Projectile.
	//
	// Keyed by a modifier or trigger display name. Empty strings and negative
	// floats mean "leave this field alone", so a patch can retag material
	// without touching damage. Applied to the instance only -- never to the
	// PROJ record, which every other shot of that type would share.
	struct ShotPatchDef
	{
		std::string displayName;
		std::string material;        // BGSMaterialType (MATT)
		std::string collisionLayer;  // BGSCollisionLayer (COLL)
		std::string damageAV;        // ActorValueInfo applied to the collidee
		std::string effect;          // EffectSetting written to instance avEffect
		float       damage{ -1.0f };
		float       speedMult{ -1.0f };
		float       range{ -1.0f };
		float       scale{ -1.0f };   // projectile visual / thrash size
		float       pierceMult{ -1.0f }; // Flight pierce contacts multiplier
		float       healthMult{ -1.0f }; // reserved; stamped when instance exposes HP
		// Relative damage on the instance / kinetic hit (1.5 = +50%). Distinct
		// from absolute `damage`. Used by tradeoff runes (Dense Impact).
		float       damageMult{ -1.0f };
		// End-of-life size multiplier (1.5 = +50% over lifetime). Starts at
		// authored scale; ramps toward this as the shot ages. Orthogonal to
		// Chamber bore-unpack. Used by Swelling Charge.
		float       lifeScale{ -1.0f };
		// Extra / granted bounce count (Hard Rebound). When set, also arms
		// ricochet. Negative means leave alone.
		float       bounceAdd{ -1.0f };
		// Shove multiplier on bounce contacts (1.75 = strong knockback).
		// Negative means leave alone; 0 disables bounce knock.
		float       knockBounce{ -1.0f };
		// Mild Seeking blend (0.30 = 30% of Seeking turn). Does not hang
		// Arc_Behavior_Seeking. 0 or negative means leave alone.
		float       homingBlend{ -1.0f };
		// Extra bounce hops granted only when the collidee carries a Static
		// mark (shock / Voltaics / EM). Does not arm world ricochet. Negative
		// means leave alone.
		float       condBounce{ -1.0f };
		// Inclusive damage-mult roll band (Fickle Yield). When both are set,
		// FireBranch rolls damageMult uniformly in [lo, hi] each cast.
		// Negative means leave alone.
		float       damageMultLo{ -1.0f };
		float       damageMultHi{ -1.0f };
		// Hollow Burst: fraction of the parent hit that becomes a void micro
		// AoE on first impact (0.4 = 40%). Negative means leave alone.
		float       hollowBurstFrac{ -1.0f };
		// Engine-projectile bounce (grenade ProcessImpacts path). False means
		// "leave alone", so a patch can retag material without arming ricochet.
		bool        ricochet{ false };

		[[nodiscard]] bool Empty() const noexcept
		{
			return material.empty() &&
			       collisionLayer.empty() &&
			       damageAV.empty() &&
			       effect.empty() &&
			       damage < 0.0f &&
			       speedMult < 0.0f &&
			       range < 0.0f &&
			       scale < 0.0f &&
			       pierceMult < 0.0f &&
			       healthMult < 0.0f &&
			       damageMult < 0.0f &&
			       lifeScale < 0.0f &&
			       bounceAdd < 0.0f &&
			       knockBounce < 0.0f &&
			       homingBlend < 0.0f &&
			       condBounce < 0.0f &&
			       damageMultLo < 0.0f &&
			       damageMultHi < 0.0f &&
			       hollowBurstFrac < 0.0f &&
			       !ricochet;
		}

		// Last non-empty field wins, so a trigger can override a modifier on
		// the branch it creates, and fusion can stack two loadouts' patches.
		void Merge(const ShotPatchDef& a_src)
		{
			if (!a_src.material.empty()) {
				material = a_src.material;
			}
			if (!a_src.collisionLayer.empty()) {
				collisionLayer = a_src.collisionLayer;
			}
			if (!a_src.damageAV.empty()) {
				damageAV = a_src.damageAV;
			}
			if (!a_src.effect.empty()) {
				effect = a_src.effect;
			}
			if (a_src.damage >= 0.0f) {
				damage = a_src.damage;
			}
			if (a_src.speedMult >= 0.0f) {
				speedMult = a_src.speedMult;
			}
			if (a_src.range >= 0.0f) {
				range = a_src.range;
			}
			if (a_src.scale >= 0.0f) {
				scale = a_src.scale;
			}
			if (a_src.pierceMult >= 0.0f) {
				pierceMult = a_src.pierceMult;
			}
			if (a_src.healthMult >= 0.0f) {
				healthMult = a_src.healthMult;
			}
			if (a_src.damageMult >= 0.0f) {
				damageMult = a_src.damageMult;
			}
			if (a_src.lifeScale >= 0.0f) {
				lifeScale = a_src.lifeScale;
			}
			if (a_src.bounceAdd >= 0.0f) {
				bounceAdd = a_src.bounceAdd;
				ricochet = true;
			}
			if (a_src.knockBounce >= 0.0f) {
				knockBounce = a_src.knockBounce;
			}
			if (a_src.homingBlend >= 0.0f) {
				homingBlend = a_src.homingBlend;
			}
			if (a_src.condBounce >= 0.0f) {
				condBounce = a_src.condBounce;
			}
			if (a_src.damageMultLo >= 0.0f) {
				damageMultLo = a_src.damageMultLo;
			}
			if (a_src.damageMultHi >= 0.0f) {
				damageMultHi = a_src.damageMultHi;
			}
			if (a_src.hollowBurstFrac >= 0.0f) {
				hollowBurstFrac = a_src.hollowBurstFrac;
			}
			if (a_src.ricochet) {
				ricochet = true;
			}
		}
	};

	// One row from [PartMods]: a named OMOD mapped onto Conduit subsystems.
	// Empty numeric fields (0) mean "no extra from this row". Cosmetic rows
	// never change combat numbers. blacklist is a comma list of SPEL EditorIDs.
	struct PartModDef
	{
		std::string editorID;
		std::string slot;
		bool        cosmetic{ false };
		float       spreadDeg{ 0.0f };
		float       throughput{ 0.0f };
		float       compile{ 0.0f };
		float       complexity{ 0.0f };
		float       transfer{ 0.0f };
		float       oxygen{ 0.0f };
		float       recoil{ 0.0f };
		float       pellets{ 0.0f };
		float       vent{ 0.0f };
		float       overcharge{ 0.0f };
		float       instability{ 0.0f };
		std::string school;
		std::string blacklist;
		// Optional trailing fields (0 = unused). Multipliers ADD gun-side
		// extras on whatever the spell grid fires — they do not convert the weave.
		float damage{ 0.0f };
		float range{ 0.0f };
		float pierce{ 0.0f };
		float size{ 0.0f };
		float health{ 0.0f };
		float heat{ 0.0f };
		float heatTicks{ 0.0f };
	};

	// How f(O2) is computed from the player's oxygen bar.
	enum class OxygenFactorMode : std::uint8_t
	{
		kGate = 0,
		kLinear,
		kSoft
	};

	// Inventory item or nearby ref that adds to ArcaneRechargeRate while present.
	struct RechargeSourceDef
	{
		std::string editorID;
		float       recharge{ 0.0f };
	};

	// True when a kind is a game event rather than a clock. The plugin raises
	// these itself; Papyrus NotifyTrigger is a fallback, not the hot path.
	[[nodiscard]] constexpr bool IsEventTrigger(TriggerKind a_kind) noexcept
	{
		return a_kind == TriggerKind::kImpact ||
		       a_kind == TriggerKind::kOnKill ||
		       a_kind == TriggerKind::kOnDamaged ||
		       a_kind == TriggerKind::kOnBroken;
	}

	// World scale. On Starfield 1.16.244 reference positions, NiNode transforms
	// and Havok bodies are all metres (WorldRay self-test 2026-12-07: an actor
	// at z 0 has ragdoll bodies 0.41 m and 0.79 m up). Velocities are m/s.
	// Older keys were authored in Bethesda's legacy scale of 70 units per
	// metre; Config converts those once at load (ConvertLegacyUnits) so every
	// getter returns metres while an installed INI keeps its tuned values.
	inline constexpr float kLegacyUnitsPerMetre = 70.0f;
	[[nodiscard]] constexpr float FromLegacyUnits(float a_units) noexcept { return a_units / kLegacyUnitsPerMetre; }

	// INI-backed configuration for ArcaneConduit.dll.
	//
	// Lives next to the DLL at Data/SFSE/Plugins/ArcaneConduit.ini. Editor IDs
	// rather than FormIDs are used throughout so the plugin keeps working
	// regardless of where ArcaneConduit.esm lands in the load order.
	class Config
	{
	public:
		static Config& Get();

		void Load();

		[[nodiscard]] bool Enabled() const noexcept { return _enabled; }

		[[nodiscard]] const std::string& EssenceAV() const noexcept { return _essenceAV; }
		[[nodiscard]] const std::string& ConduitWeapon() const noexcept { return _conduitWeapon; }

		// Engine charge per docked spell (ChargeMode.cpp, CONDUIT_WEAPON_TYPE.md stage 2).
		[[nodiscard]] bool  ChargeModeEnabled() const noexcept { return _chargeModeEnabled; }
		[[nodiscard]] float ChargeFullSeconds() const noexcept { return _chargeFullSeconds; }
		[[nodiscard]] float ChargeMinPower() const noexcept { return _chargeMinPower; }
		[[nodiscard]] float ChargeCritBonus() const noexcept { return _chargeCritBonus; }
		[[nodiscard]] float ChargeReleaseWindow() const noexcept { return _chargeReleaseWindow; }
		// Essence per second for channel spells that have no cost of their own (Flora beams).
		[[nodiscard]] float ChannelEssencePerSecond() const noexcept { return _channelEssencePerSecond; }
		// Play the vanilla gun CastSelf clip (event CastSelfStart) after a self cast.
		[[nodiscard]] bool  SelfCastAnimation() const noexcept { return _selfCastAnimation; }
		// Two-pull placement (PlaceAim.cpp): first pull shows a marker where you aim, second casts there.
		[[nodiscard]] bool  PlaceAimEnabled() const noexcept { return _placeAimEnabled; }
		[[nodiscard]] float PlaceAimRange() const noexcept { return _placeAimRange; }
		[[nodiscard]] float PlaceAimTimeout() const noexcept { return _placeAimTimeout; }
		[[nodiscard]] float PlaceAimMarkerInterval() const noexcept { return _placeAimMarkerInterval; }
		[[nodiscard]] float PlaceAimMarkerScale() const noexcept { return _placeAimMarkerScale; }

		// Living loom: MaterialID → EFSH tint while Conduit is equipped.
		[[nodiscard]] bool  ConduitVisualsEnabled() const noexcept { return _conduitVisualsEnabled; }
		[[nodiscard]] float ConduitVisualRefresh() const noexcept { return _conduitVisualRefresh; }
		[[nodiscard]] const std::string& ConduitVisualDefaultShader() const noexcept
		{
			return _conduitVisualDefaultShader;
		}
		// Resolves a Catalog material name to an EFSH FormID (0 if unresolved).
		[[nodiscard]] std::uint32_t ConduitVisualShader(std::string_view a_material) const;
		[[nodiscard]] const std::string& EssenceAmmo() const noexcept { return _essenceAmmo; }
		[[nodiscard]] std::uint32_t    CellShotsPerConsume() const noexcept { return _cellShotsPerConsume; }

		[[nodiscard]] float MaxEssence() const noexcept { return _maxEssence; }
		[[nodiscard]] float RegenPerSecond() const noexcept { return _regenPerSecond; }
		[[nodiscard]] float CastStrain() const noexcept { return _castStrain; }

		[[nodiscard]] float           GridRecharge() const noexcept { return _gridRecharge; }
		[[nodiscard]] float           GridRechargePerRank() const noexcept { return _gridRechargePerRank; }
		// Extra fraction on (A+B) when both the live and stored grids compile.
		[[nodiscard]] float           GridSynergy() const noexcept { return _gridSynergy; }
		// Floor on (1 - instability) so a leaking grid still trickles.
		[[nodiscard]] float           GridMinStability() const noexcept { return _gridMinStability; }
		// Exotic-load term: 1 / (1 + totalCost * this). Heavier forms refill slower.
		[[nodiscard]] float           GridCostLoad() const noexcept { return _gridCostLoad; }
		[[nodiscard]] float           MaxPerGrid() const noexcept { return _maxPerGrid; }
		[[nodiscard]] bool            RechargeNeedsConsumable() const noexcept { return _rechargeNeedsConsumable; }
		[[nodiscard]] OxygenFactorMode O2FactorMode() const noexcept { return _oxygenFactorMode; }
		[[nodiscard]] float           OxygenGate() const noexcept { return _oxygenGate; }
		[[nodiscard]] float           OxygenLow() const noexcept { return _oxygenLow; }
		[[nodiscard]] float           OxygenHigh() const noexcept { return _oxygenHigh; }
		[[nodiscard]] float           OxygenRateRef() const noexcept { return _oxygenRateRef; }
		[[nodiscard]] float           OxygenProdMax() const noexcept { return _oxygenProdMax; }
		[[nodiscard]] float           PassiveCap() const noexcept { return _passiveCap; }
		[[nodiscard]] float           ExhaustionSeconds() const noexcept { return _exhaustionSeconds; }
		[[nodiscard]] float           ExhaustionMult() const noexcept { return _exhaustionMult; }
		[[nodiscard]] float           RechargeDiminish() const noexcept { return _rechargeDiminish; }
		[[nodiscard]] float           EnvRange() const noexcept { return _envRange; }
		[[nodiscard]] float           ActiveSiphonShare() const noexcept { return _activeSiphonShare; }
		[[nodiscard]] float           CellCastAssist() const noexcept { return _cellCastAssist; }
		[[nodiscard]] float           OxygenDrainPerEssence() const noexcept { return _oxygenDrainPerEssence; }
		[[nodiscard]] float           OxygenMinRefill() const noexcept { return _oxygenMinRefill; }

		// Mana model (Skyrim-style). When on, refill is a percent of max per
		// second, paused after spending, slowed in combat, and does not touch
		// oxygen. Oxygen is only an overcast fallback on trigger-pull casts.
		[[nodiscard]] bool  ManaModel() const noexcept { return _manaModel; }
		[[nodiscard]] float RegenPctOfMax() const noexcept { return _regenPctOfMax; }
		[[nodiscard]] float RegenDelay() const noexcept { return _regenDelay; }
		[[nodiscard]] float CombatRegenMult() const noexcept { return _combatRegenMult; }
		[[nodiscard]] float GridRegenShare() const noexcept { return _gridRegenShare; }
		[[nodiscard]] float MaxPerRank() const noexcept { return _maxPerRank; }
		[[nodiscard]] bool  Overcast() const noexcept { return _overcast; }
		[[nodiscard]] float OvercastO2PerEssence() const noexcept { return _overcastO2PerEssence; }
		[[nodiscard]] float OvercastMinO2() const noexcept { return _overcastMinO2; }

		[[nodiscard]] const std::vector<RechargeSourceDef>& EssenceConsumables() const noexcept { return _essenceConsumables; }
		[[nodiscard]] const std::vector<RechargeSourceDef>& EssenceReactors() const noexcept { return _essenceReactors; }

		[[nodiscard]] bool Verbose() const noexcept { return _verbose; }

		// Custom WAV playback the plugin mixes itself. Vanilla HAZD/EXPL
		// clones keep their Wwise events; these sit on top for deliveries
		// that never had a bank. Off leaves the vanilla clones alone.
		[[nodiscard]] bool  AudioEnabled() const noexcept { return _audioEnabled; }
		[[nodiscard]] float AudioVolume() const noexcept { return _audioVolume; }
		[[nodiscard]] float AudioMaxDistance() const noexcept { return _audioMaxDistance; }
		// Payload tags keep the parent delivery's event; this runs an FX
		// chain on that clip (cents, biquad, LFO, drive, reverb send).
		[[nodiscard]] bool  AudioSpellModFilter() const noexcept { return _audioSpellModFilter; }
		[[nodiscard]] bool  AudioImpactEnabled() const noexcept { return _audioImpactEnabled; }
		[[nodiscard]] bool  AudioImpactDebug() const noexcept { return _audioImpactDebug; }
		[[nodiscard]] std::uint32_t AudioImpactMaxLayers() const noexcept { return _audioImpactMaxLayers; }
		[[nodiscard]] float AudioImpactEnergyToGain() const noexcept { return _audioImpactEnergyToGain; }
		[[nodiscard]] float AudioImpactEnergyToPitch() const noexcept { return _audioImpactEnergyToPitch; }
		[[nodiscard]] float AudioImpactWetLowpass() const noexcept { return _audioImpactWetLowpass; }
		[[nodiscard]] float AudioImpactHeightDelay() const noexcept { return _audioImpactHeightDelay; }
		[[nodiscard]] float AudioImpactOcclusion() const noexcept { return _audioImpactOcclusion; }
		[[nodiscard]] float AudioImpactDistanceLod() const noexcept { return _audioImpactDistanceLod; }
		[[nodiscard]] float AudioImpactDoppler() const noexcept { return _audioImpactDoppler; }
		// Payload tags keep the parent mesh / particles / MaterialID.
		// Warps, overlays, and EFSH grades that art. Hydra heads are extra
		// turrets of the same spell, not a reskin.
		[[nodiscard]] bool  VisualSpellModFilter() const noexcept { return _visualSpellModFilter; }

		[[nodiscard]] const std::vector<FormDef>&     Forms() const noexcept { return _forms; }
		[[nodiscard]] const std::vector<ElementDef>&  Elements() const noexcept { return _elements; }
		[[nodiscard]] const std::vector<ModifierDef>& Modifiers() const noexcept { return _modifiers; }
		[[nodiscard]] const std::vector<TriggerDef>&  Triggers() const noexcept { return _triggers; }

		// Fallback body lifetime when a form row omits lifeSeconds.
		[[nodiscard]] float DefaultFormLife() const noexcept { return _defaultFormLife; }
		// How long a shock/Voltaics hit keeps the Static mark Volt Latch reads.
		[[nodiscard]] float StaticMarkLife() const noexcept { return _staticMarkLife; }
		// Look up [Spells] life by EditorID. Always > 0 (falls back to default).
		[[nodiscard]] float FormLifeSeconds(std::string_view a_editorID) const;
		[[nodiscard]] float FormLifeSeconds(const RE::SpellItem* a_spell) const;
		[[nodiscard]] const FormDef* FindFormByEditorID(std::string_view a_editorID) const;

		// How many modifier slots the Conduit exposes alongside form/element.
		[[nodiscard]] std::uint32_t ModifierSlots() const noexcept { return _modifierSlots; }

		// --- capacity and rank ---------------------------------------------
		//
		// Capacity is the Conduit's hardware budget: how much spell the emitter
		// array can hold at once. It rises with the *device's* rank, not with
		// anything the player has practised, because the thing being upgraded
		// is a machine. A better stabiliser holds a bigger spell; a wizard
		// having read more books does not.
		//
		// The rank lives on an actor value so it can come from anywhere --
		// a crafting bench, a quest reward, a console command -- without this
		// module caring which.
		[[nodiscard]] const std::string& RankActorValue() const noexcept { return _rankAV; }
		[[nodiscard]] std::uint32_t PlayerRankOverride() const noexcept { return _playerRankOverride; }

		// Capacity for each rank, index 0 being rank 1. Ranks past the end of
		// the table clamp to the last entry, so adding a rank is an INI edit.
		[[nodiscard]] const std::vector<float>& RankCapacities() const noexcept { return _rankCapacities; }

		// Occupied-cell budget for each rank. The 5x5 is a branching canvas;
		// this is how many sockets the mark actually opens.
		[[nodiscard]] const std::vector<std::uint32_t>& RankMaxNodes() const noexcept { return _rankMaxNodes; }

		// Capacity available at a_rank, clamped at both ends.
		[[nodiscard]] float CapacityForRank(std::uint32_t a_rank) const;

		// Occupied-cell budget at a_rank. Same clamp as capacity: rank 0 is
		// treated as rank 1, and ranks past the table use the last entry.
		[[nodiscard]] std::uint32_t MaxNodesForRank(std::uint32_t a_rank) const;

		[[nodiscard]] std::uint32_t MaxRank() const noexcept
		{
			return static_cast<std::uint32_t>(_rankCapacities.size());
		}

		// Whether a loadout over budget is refused. Off makes capacity purely
		// advisory, which is useful while retuning the tables.
		[[nodiscard]] bool EnforceCapacity() const noexcept { return _enforceCapacity; }

		// Whether placing a rune past this mark's socket budget is refused.
		[[nodiscard]] bool EnforceNodeCap() const noexcept { return _enforceNodeCap; }

		// Hard ceiling so an INI typo cannot open the whole 5x5.
		[[nodiscard]] std::uint32_t NodeCeiling() const noexcept { return _nodeCeiling; }

		// --- dual casting ---------------------------------------------------
		//
		// Two loadouts, one weapon. The modifier key held while firing fuses
		// them; tapping the switch key while the modifier is held changes which
		// one is live.
		//
		// The switch key is chorded rather than bound outright because Z is the
		// hand scanner. Held modifier, and Z is ours and the scanner does not
		// open; no modifier, and it is the scanner exactly as the game intends.
		[[nodiscard]] bool          DualCastEnabled() const noexcept { return _dualEnabled; }
		[[nodiscard]] std::uint32_t ModifierKey() const noexcept { return _modifierKey; }
		[[nodiscard]] std::uint32_t SwitchKey() const noexcept { return _switchKey; }
		[[nodiscard]] bool          SuppressSwitchKey() const noexcept { return _suppressSwitchKey; }

		// How long the modifier must already have been down for a shot to count
		// as fused. A brush against the middle mouse button should not fuse; a
		// deliberate hold should.
		[[nodiscard]] float FusionHoldSeconds() const noexcept { return _fusionHold; }

		// Longest press on the switch key still read as a tap.
		[[nodiscard]] float TapSeconds() const noexcept { return _tapSeconds; }

		// Spell pages sit on top of DualCast banks. Hold the fusion modifier
		// and tap a direction to address a page. That does not dump in-flight
		// spells (Z-switch / Select still does). Not a cooldown.
		[[nodiscard]] bool          SpellPagesEnabled() const noexcept { return _spellPagesEnabled; }
		[[nodiscard]] bool          SuppressPageKeys() const noexcept { return _suppressPageKeys; }
		[[nodiscard]] std::uint32_t PageKeyUp() const noexcept { return _pageKeyUp; }
		[[nodiscard]] std::uint32_t PageKeyLeft() const noexcept { return _pageKeyLeft; }
		[[nodiscard]] std::uint32_t PageKeyDown() const noexcept { return _pageKeyDown; }
		[[nodiscard]] std::uint32_t PageKeyRight() const noexcept { return _pageKeyRight; }
		[[nodiscard]] std::size_t   PageBankOffense() const noexcept { return _pageBankOffense; }
		[[nodiscard]] std::size_t   PageBankUtility() const noexcept { return _pageBankUtility; }
		[[nodiscard]] std::size_t   PageBankChaos() const noexcept { return _pageBankChaos; }

		[[nodiscard]] bool  PageOxygenTax() const noexcept { return _pageOxygenTax; }
		[[nodiscard]] float PageSwapO2() const noexcept { return _pageSwapO2; }
		[[nodiscard]] float PageRapidSwapO2() const noexcept { return _pageRapidSwapO2; }
		[[nodiscard]] float PageMidCastSwapO2() const noexcept { return _pageMidCastSwapO2; }
		[[nodiscard]] float PageInstabilitySwapO2() const noexcept { return _pageInstabilitySwapO2; }
		[[nodiscard]] float PageChaosSwapO2() const noexcept { return _pageChaosSwapO2; }
		[[nodiscard]] float PageLoadSwapO2() const noexcept { return _pageLoadSwapO2; }
		[[nodiscard]] float PageHydraSwapO2() const noexcept { return _pageHydraSwapO2; }
		[[nodiscard]] float PageClusterSwapO2() const noexcept { return _pageClusterSwapO2; }
		[[nodiscard]] float PageSeekingSwapO2() const noexcept { return _pageSeekingSwapO2; }
		[[nodiscard]] float PageGrenadeSwapO2() const noexcept { return _pageGrenadeSwapO2; }
		[[nodiscard]] float PageSplitterSwapO2() const noexcept { return _pageSplitterSwapO2; }
		[[nodiscard]] float PageMagmaSwapO2() const noexcept { return _pageMagmaSwapO2; }
		[[nodiscard]] float PageGravityMatrixSwapO2() const noexcept { return _pageGravityMatrixSwapO2; }
		[[nodiscard]] float PageSpirallySwapO2() const noexcept { return _pageSpirallySwapO2; }
		[[nodiscard]] float PageTwiningSwapO2() const noexcept { return _pageTwiningSwapO2; }
		[[nodiscard]] float PageEnergyLeachSwapO2() const noexcept { return _pageEnergyLeachSwapO2; }
		[[nodiscard]] float PageShadowphaseSwapO2() const noexcept { return _pageShadowphaseSwapO2; }
		[[nodiscard]] float PageRapidWindow() const noexcept { return _pageRapidWindow; }
		[[nodiscard]] float PageStrainedO2() const noexcept { return _pageStrainedO2; }
		[[nodiscard]] float PageHypoxicO2() const noexcept { return _pageHypoxicO2; }
		[[nodiscard]] float PageCriticalO2() const noexcept { return _pageCriticalO2; }
		[[nodiscard]] float PageLockoutRelease() const noexcept { return _pageLockoutRelease; }
		[[nodiscard]] float PageStrainedDelay() const noexcept { return _pageStrainedDelay; }
		[[nodiscard]] float PageHypoxicDelay() const noexcept { return _pageHypoxicDelay; }
		[[nodiscard]] float PageStrainedInstability() const noexcept { return _pageStrainedInstability; }
		[[nodiscard]] float PageHypoxicInstability() const noexcept { return _pageHypoxicInstability; }
		[[nodiscard]] float PageCriticalInstability() const noexcept { return _pageCriticalInstability; }
		[[nodiscard]] float PageHypoxicEssenceMul() const noexcept { return _pageHypoxicEssenceMul; }
		[[nodiscard]] float PageCriticalEssenceMul() const noexcept { return _pageCriticalEssenceMul; }
		[[nodiscard]] float PageCriticalSpeed() const noexcept { return _pageCriticalSpeed; }
		[[nodiscard]] float PageCueSeconds() const noexcept { return _pageCueSeconds; }
		[[nodiscard]] float PageBlackoutSeconds() const noexcept { return _pageBlackoutSeconds; }

		// Budget multiplier while fused. Two loadouts do not get two full
		// budgets -- overclocking the array buys some headroom, not double.
		[[nodiscard]] float FusionCapacityBonus() const noexcept { return _fusionCapacityBonus; }

		// Rank at which fusion works at all. Below it the hardware simply
		// cannot resonate two patterns and the cast falls back to one loadout.
		[[nodiscard]] std::uint32_t MinFusionRank() const noexcept { return _minFusionRank; }

		// Essence charged per capacity point on a fused cast, on top of the
		// spells' own costs, and the extra ammo a fusion burns.
		[[nodiscard]] float         FusionEssencePerCapacity() const noexcept { return _fusionEssencePerCapacity; }
		[[nodiscard]] std::uint32_t FusionAmmoCost() const noexcept { return _fusionAmmoCost; }

		// --- overheat -------------------------------------------------------
		//
		// Heat is what makes fusion a decision rather than a free upgrade. It
		// is charged against capacity used, so the punishment scales with how
		// much spell was forced through the array rather than being a flat
		// per-cast tax.
		[[nodiscard]] bool  OverheatEnabled() const noexcept { return _overheatEnabled; }
		[[nodiscard]] float HeatPerCapacity() const noexcept { return _heatPerCapacity; }

		// Share of that heat a plain, unfused cast generates. Zero means only
		// fusion ever heats the weapon.
		[[nodiscard]] float NormalHeatFraction() const noexcept { return _normalHeatFraction; }

		[[nodiscard]] float MaxHeat() const noexcept { return _maxHeat; }
		[[nodiscard]] float HeatDecayPerSecond() const noexcept { return _heatDecay; }

		// Quiet period after a cast before heat starts falling, so rapid fusion
		// actually accumulates instead of bleeding off between shots.
		[[nodiscard]] float HeatDecayDelay() const noexcept { return _heatDecayDelay; }

		// Above this fraction of max heat the casing is hot enough to burn the
		// player, at fSearDamagePerSecond.
		[[nodiscard]] float SearFraction() const noexcept { return _searFraction; }
		[[nodiscard]] float SearDamagePerSecond() const noexcept { return _searDamage; }

		// One-off damage when the Conduit trips, and how far it must cool
		// before it comes back.
		[[nodiscard]] float OverheatDamage() const noexcept { return _overheatDamage; }
		[[nodiscard]] float RestartFraction() const noexcept { return _restartFraction; }

		// --- instability ----------------------------------------------------
		//
		// Misfire chance from running the array near its limit. Note this is
		// not quite "used / capacity" as a raw fraction: that reads as a
		// certain misfire at exactly full budget, which would make a legal,
		// fully-packed loadout unusable. Instead nothing happens below
		// fThreshold, and the chance ramps from there to fAtCapacity at full
		// budget -- so a tight loadout is risky and a maxed one is a gamble,
		// but never a guaranteed waste of a trigger pull.
		[[nodiscard]] float InstabilityThreshold() const noexcept { return _instabilityThreshold; }
		[[nodiscard]] float InstabilityAtCapacity() const noexcept { return _instabilityAtCapacity; }
		[[nodiscard]] float MisfireHeat() const noexcept { return _misfireHeat; }

		// Runtime discovery: community SPELs become runes without an INI edit.
		[[nodiscard]] bool               DiscoverEnabled() const noexcept { return _discoverEnabled; }
		[[nodiscard]] const std::string& DiscoverPrefix() const noexcept { return _discoverPrefix; }
		[[nodiscard]] const std::string& ElementPrefix() const noexcept { return _elementPrefix; }
		[[nodiscard]] const std::string& ModifierPrefix() const noexcept { return _modifierPrefix; }
		[[nodiscard]] const std::string& RuneKeyword() const noexcept { return _runeKeyword; }
		[[nodiscard]] const std::string& ElementKeyword() const noexcept { return _elementKeyword; }
		[[nodiscard]] const std::string& ModifierKeyword() const noexcept { return _modifierKeyword; }
		[[nodiscard]] float              DiscoverCost() const noexcept { return _discoverCost; }
		[[nodiscard]] float              DiscoverModCostMult() const noexcept { return _discoverModCostMult; }

		// Offensive spells look this far for a hostile if there is no combat target.
		[[nodiscard]] float HostileRange() const noexcept { return _hostileRange; }

		// Anti-spam only. Spells have no cooldown. 0 disables. Clamped so this
		// cannot be turned into a real recast timer.
		[[nodiscard]] float MinCastInterval() const noexcept { return _minCastInterval; }

		// Anchorchain / Arc_Behavior_Chain.
		[[nodiscard]] float         ChainHookRange() const noexcept { return _chainHookRange; }
		[[nodiscard]] float         ChainJumpRange() const noexcept { return _chainJumpRange; }
		[[nodiscard]] std::uint32_t ChainMaxLinks() const noexcept { return _chainMaxLinks; }

		// Tether physics. The chain is an elastic constraint: it accelerates a
		// body toward its anchor at fStiffness per unit of stretch, up to a
		// rated fMaxSpeed, and the energy that lands is priced by
		// fEnergyToDamage. Every damage number in the chain derives from these.
		[[nodiscard]] float ChainStiffness() const noexcept { return _chainStiffness; }
		[[nodiscard]] float ChainMaxSpeed() const noexcept { return _chainMaxSpeed; }
		[[nodiscard]] float ChainEnergyToDamage() const noexcept { return _chainEnergyToDamage; }
		[[nodiscard]] float ChainDefaultMass() const noexcept { return _chainDefaultMass; }
		[[nodiscard]] bool  ChainNewtonReaction() const noexcept { return _chainNewtonReaction; }

		// How much of each additional chain's impulse actually lands. Impulses
		// superpose exactly when the chains pull in the same direction, so 1.0
		// is the honest value; anything lower models the slack and misalignment
		// of chains anchored at slightly different points.
		[[nodiscard]] float ChainStackEfficiency() const noexcept { return _chainStackEfficiency; }

		// Share of the launch energy spent on the wrench itself. The remainder
		// is left for whatever the body eventually hits, so the same kinetic
		// energy is not billed twice.
		[[nodiscard]] float ChainLaunchShare() const noexcept { return _chainLaunchShare; }

		// Persistent tether: hooks survive the cast so they can be reeled in.
		[[nodiscard]] bool  TetherEnabled() const noexcept { return _tetherEnabled; }
		[[nodiscard]] float TetherDuration() const noexcept { return _tetherDuration; }
		[[nodiscard]] float TetherBreakRange() const noexcept { return _tetherBreakRange; }
		[[nodiscard]] bool  ReelOnIronSights() const noexcept { return _reelOnIronSights; }
		[[nodiscard]] float ReelInterval() const noexcept { return _reelInterval; }
		[[nodiscard]] float ReelStiffness() const noexcept { return _reelStiffness; }
		[[nodiscard]] float ReelMaxSpeed() const noexcept { return _reelMaxSpeed; }
		[[nodiscard]] float ReelStopRange() const noexcept { return _reelStopRange; }
		[[nodiscard]] float ReelEssencePerSecond() const noexcept { return _reelEssencePerSecond; }
		[[nodiscard]] bool  ReelRagdoll() const noexcept { return _reelRagdoll; }

		// Effect shaders that make the tether legible. Starfield ships no RFCT
		// records, so there is no VisualEffect form to hang a beam on -- a
		// shader on the hooked body is the whole visual vocabulary available
		// without authoring a mesh.
		[[nodiscard]] bool               TetherShaders() const noexcept { return _tetherShaders; }
		[[nodiscard]] const std::string& HookedShader() const noexcept { return _hookedShader; }
		[[nodiscard]] const std::string& ReelShader() const noexcept { return _reelShader; }

		// Emberbloom / Arc_Behavior_Bloom. A bolt of burning fuel that
		// radiates its energy away as it flies while expanding, so it
		// detonates as wide as it has grown and as hard as it has left:
		//
		//   energy E(t) = fEnergy * exp(-t / fDecayTime)
		//   radius R(t) = fRadius + fExpandRate * t      (capped)
		//   damage(d)   = E(t) * fEnergyToDamage * (1 - d/R(t))
		//
		// Range is therefore paid for in damage, and the blast gets wider and
		// thinner the longer the bolt is in the air.
		[[nodiscard]] bool  BloomEnabled() const noexcept { return _bloomEnabled; }
		[[nodiscard]] float BloomEnergy() const noexcept { return _bloomEnergy; }
		[[nodiscard]] float BloomRadius() const noexcept { return _bloomRadius; }
		[[nodiscard]] float BloomMaxRadius() const noexcept { return _bloomMaxRadius; }
		[[nodiscard]] float BloomExpandRate() const noexcept { return _bloomExpandRate; }
		[[nodiscard]] float BloomDecayTime() const noexcept { return _bloomDecayTime; }
		[[nodiscard]] float BloomSpeed() const noexcept { return _bloomSpeed; }
		[[nodiscard]] float BloomMaxRange() const noexcept { return _bloomMaxRange; }
		[[nodiscard]] float BloomLaunchHeight() const noexcept { return _bloomLaunchHeight; }
		[[nodiscard]] float BloomEnergyToDamage() const noexcept { return _bloomEnergyToDamage; }
		[[nodiscard]] float BloomEnergyToShove() const noexcept { return _bloomEnergyToShove; }
		[[nodiscard]] float BloomMaxDamage() const noexcept { return _bloomMaxDamage; }
		[[nodiscard]] bool  BloomHurtsCaster() const noexcept { return _bloomHurtsCaster; }

		// Fraction of its starting energy at which the bolt goes out. This is
		// the "tapers off" made literal: below it, nothing happens at all.
		[[nodiscard]] float BloomFizzleFraction() const noexcept { return _bloomFizzleFraction; }

		// GPU-liquid delivery. Arc_Behavior_Liquid. Speed/gravity are scaled
		// by MaterialID density and viscosity; these are the Earth-like bases.
		[[nodiscard]] bool        LiquidEnabled() const noexcept { return _liquidEnabled; }
		[[nodiscard]] float       LiquidSpeed() const noexcept { return _liquidSpeed; }
		[[nodiscard]] float       LiquidGravity() const noexcept { return _liquidGravity; }
		[[nodiscard]] float       LiquidMaxRange() const noexcept { return _liquidMaxRange; }
		[[nodiscard]] float       LiquidHitRadius() const noexcept { return _liquidHitRadius; }
		[[nodiscard]] float       LiquidMergeRadius() const noexcept { return _liquidMergeRadius; }
		[[nodiscard]] float       LiquidEnergyToDamage() const noexcept { return _liquidEnergyToDamage; }
		[[nodiscard]] float       LiquidEnergyToShove() const noexcept { return _liquidEnergyToShove; }
		[[nodiscard]] float       LiquidMaxDamage() const noexcept { return _liquidMaxDamage; }
		[[nodiscard]] bool        LiquidHurtsCaster() const noexcept { return _liquidHurtsCaster; }
		[[nodiscard]] float       LiquidStreamDuration() const noexcept { return _liquidStreamDuration; }
		[[nodiscard]] float       LiquidStreamInterval() const noexcept { return _liquidStreamInterval; }
		[[nodiscard]] float       LiquidStreamRange() const noexcept { return _liquidStreamRange; }
		[[nodiscard]] std::size_t LiquidMaxGlobs() const noexcept { return _liquidMaxGlobs; }
		[[nodiscard]] std::size_t LiquidMaxStreams() const noexcept { return _liquidMaxStreams; }

		// Hydromancy on GPU SPH. Arc_Behavior_Hydro. Soulash tiles become
		// volumes: jets, geysers, undertow, vortices, waves, freeze, boil, fog.
		[[nodiscard]] bool        HydroEnabled() const noexcept { return _hydroEnabled; }
		[[nodiscard]] float       HydroJetSpeed() const noexcept { return _hydroJetSpeed; }
		[[nodiscard]] std::uint32_t HydroJetCount() const noexcept { return _hydroJetCount; }
		[[nodiscard]] std::uint32_t HydroWaveCount() const noexcept { return _hydroWaveCount; }
		[[nodiscard]] float       HydroVortexTime() const noexcept { return _hydroVortexTime; }
		[[nodiscard]] float       HydroHitRadius() const noexcept { return _hydroHitRadius; }
		[[nodiscard]] float       HydroSoak() const noexcept { return _hydroSoak; }
		[[nodiscard]] float       HydroMaxDamage() const noexcept { return _hydroMaxDamage; }
		[[nodiscard]] bool        HydroHurtsCaster() const noexcept { return _hydroHurtsCaster; }
		// Collimated-jet cut. SPH fJetSpeed is visual; damage is 1/2 m v^2
		// with m = density * count * fMassPerParticle and v = fCutSpeed.
		[[nodiscard]] float       HydroMassPerParticle() const noexcept { return _hydroMassPerParticle; }
		[[nodiscard]] float       HydroCutSpeed() const noexcept { return _hydroCutSpeed; }
		[[nodiscard]] float       HydroCutEnergyToDamage() const noexcept { return _hydroCutEnergyToDamage; }
		[[nodiscard]] float       HydroBleedPerDamage() const noexcept { return _hydroBleedPerDamage; }
		[[nodiscard]] float       HydroBleedDuration() const noexcept { return _hydroBleedDuration; }
		[[nodiscard]] float       HydroLeftoverLife() const noexcept { return _hydroLeftoverLife; }
		[[nodiscard]] float       HydroLeftoverRadius() const noexcept { return _hydroLeftoverRadius; }
		[[nodiscard]] float       HydroLeftoverIngest() const noexcept { return _hydroLeftoverIngest; }
		[[nodiscard]] std::uint32_t HydroMaxPuddles() const noexcept { return _hydroMaxPuddles; }

		// Grenade-arc overhead delivery. Arc_Behavior_Mortar. Distances in
		// engine units (70 u/m). Apex rises with range and occupancy samples.
		[[nodiscard]] bool        MortarEnabled() const noexcept { return _mortarEnabled; }
		[[nodiscard]] bool        MortarPreview() const noexcept { return _mortarPreview; }
		[[nodiscard]] float       MortarMinRange() const noexcept { return _mortarMinRange; }
		[[nodiscard]] float       MortarMaxRange() const noexcept { return _mortarMaxRange; }
		[[nodiscard]] float       MortarBaseApex() const noexcept { return _mortarBaseApex; }
		[[nodiscard]] float       MortarDistanceFactor() const noexcept { return _mortarDistanceFactor; }
		[[nodiscard]] float       MortarMaxApex() const noexcept { return _mortarMaxApex; }
		[[nodiscard]] float       MortarObstacleStep() const noexcept { return _mortarObstacleStep; }
		[[nodiscard]] float       MortarColumnHeight() const noexcept { return _mortarColumnHeight; }
		[[nodiscard]] float       MortarSplashRadius() const noexcept { return _mortarSplashRadius; }
		[[nodiscard]] float       MortarClearRadius() const noexcept { return _mortarClearRadius; }
		[[nodiscard]] float       MortarFallbackShare() const noexcept { return _mortarFallbackShare; }
		[[nodiscard]] std::size_t MortarMaxRounds() const noexcept { return _mortarMaxRounds; }

		// --- fields and wells ---
		//
		// A zone that stands somewhere and does something to whoever is in it.
		// Radius grows as the square root of the emitter count, so extra
		// projectiles make one bigger sink rather than several; the pull is
		// linear in the count, so stacking deepens a well faster than it widens
		// it.
		//
		// A well applies no damage of its own. It drags bodies together and
		// hands the collisions to Kinetics, which already prices them from mass
		// and closing speed -- so its lethality is the physics it causes.
		[[nodiscard]] float FieldRadius() const noexcept { return _fieldRadius; }
		[[nodiscard]] float FieldDuration() const noexcept { return _fieldDuration; }
		[[nodiscard]] float FieldPull() const noexcept { return _fieldPull; }
		[[nodiscard]] bool  FieldHurtsCaster() const noexcept { return _fieldHurtsCaster; }

		// How often the payload is applied. The pull runs every frame because it
		// is a rate; the payload cannot, because casting a damage spell sixty
		// times a second would be sixty times the intended effect.
		[[nodiscard]] float FieldTickInterval() const noexcept { return _fieldTickInterval; }

		// Zones allowed at once. Each one walks the cell's actor list per tick,
		// so a held trigger must not be able to fill the list.
		[[nodiscard]] std::size_t FieldMaxZones() const noexcept { return _fieldMaxZones; }

		// --- vortex (spawned gravity cylinder) -----------------------------
		//
		// Gyre chamber / Vortex::Spawn. Distinct from Field Well (payload
		// ticks) and from Telekinesis Arc_Behavior_Gyre (held orbit).
		[[nodiscard]] float       VortexInnerRadius() const noexcept { return _vortexInnerRadius; }
		[[nodiscard]] float       VortexOuterRadius() const noexcept { return _vortexOuterRadius; }
		[[nodiscard]] float       VortexStrength() const noexcept { return _vortexStrength; }
		[[nodiscard]] float       VortexAlpha() const noexcept { return _vortexAlpha; }
		[[nodiscard]] float       VortexOmegaMax() const noexcept { return _vortexOmegaMax; }
		[[nodiscard]] float       VortexLifetime() const noexcept { return _vortexLifetime; }
		[[nodiscard]] float       VortexRampUp() const noexcept { return _vortexRampUp; }
		[[nodiscard]] float       VortexDecay() const noexcept { return _vortexDecay; }
		[[nodiscard]] float       VortexMaxImpulse() const noexcept { return _vortexMaxImpulse; }
		[[nodiscard]] float       VortexTravelSpeed() const noexcept { return _vortexTravelSpeed; }
		[[nodiscard]] float       VortexCaptureSpeed() const noexcept { return _vortexCaptureSpeed; }
		[[nodiscard]] float       VortexMassRef() const noexcept { return _vortexMassRef; }
		[[nodiscard]] bool        VortexHurtsCaster() const noexcept { return _vortexHurtsCaster; }
		[[nodiscard]] std::size_t VortexMaxLive() const noexcept { return _vortexMaxLive; }
		[[nodiscard]] std::size_t VortexMaxObjects() const noexcept { return _vortexMaxObjects; }
		[[nodiscard]] std::size_t VortexMaxCaught() const noexcept { return _vortexMaxCaught; }

		// --- repair sphere (Vitalics) ------------------------------------
		//
		// High-cost support: spawn a DEST-backed orb, drain arcane into a
		// repair reserve, pulse HP / structure. Overflow is 2× corruption
		// DOT after a buildup threshold. Safe ally heals clamp to missing HP.
		[[nodiscard]] bool          RepairEnabled() const noexcept { return _repairEnabled; }
		[[nodiscard]] std::size_t   RepairMaxOrbs() const noexcept { return _repairMaxOrbs; }
		[[nodiscard]] float         RepairRadius() const noexcept { return _repairRadius; }
		[[nodiscard]] float         RepairDuration() const noexcept { return _repairDuration; }
		[[nodiscard]] float         RepairSustain() const noexcept { return _repairSustain; }
		[[nodiscard]] float         RepairConvertEta() const noexcept { return _repairEta; }
		[[nodiscard]] float         RepairReserveMax() const noexcept { return _repairReserveMax; }
		[[nodiscard]] float         RepairPulseRate() const noexcept { return _repairPulseRate; }
		[[nodiscard]] float         RepairPulseInterval() const noexcept { return _repairPulseInterval; }
		[[nodiscard]] float         RepairHealEfficiency() const noexcept { return _repairHealEff; }
		[[nodiscard]] float         RepairStructureEfficiency() const noexcept { return _repairStructEff; }
		[[nodiscard]] float         RepairConversion() const noexcept { return _repairConversion; }
		[[nodiscard]] float         RepairActivationThreshold() const noexcept { return _repairActivate; }
		[[nodiscard]] float         RepairMaxPool() const noexcept { return _repairMaxPool; }
		[[nodiscard]] float         RepairDecayRate() const noexcept { return _repairDecay; }
		[[nodiscard]] float         RepairDotDuration() const noexcept { return _repairDotDuration; }
		[[nodiscard]] std::uint32_t RepairDotMode() const noexcept { return _repairDotMode; }
		[[nodiscard]] std::uint32_t RepairPulseCount() const noexcept { return _repairPulseCount; }
		[[nodiscard]] float         RepairRampPower() const noexcept { return _repairRampPower; }
		[[nodiscard]] float         RepairRepeatDecay() const noexcept { return _repairRepeatDecay; }
		[[nodiscard]] float         RepairOverflowEssence() const noexcept { return _repairOverflowEssence; }
		[[nodiscard]] float         RepairOverflowHeat() const noexcept { return _repairOverflowHeat; }
		[[nodiscard]] float         RepairDroneSpeed() const noexcept { return _repairDroneSpeed; }
		[[nodiscard]] float         RepairSeekRange() const noexcept { return _repairSeekRange; }
		[[nodiscard]] bool          RepairSafeHeal() const noexcept { return _repairSafeHeal; }
		[[nodiscard]] bool          RepairRiskyAllies() const noexcept { return _repairRiskyAllies; }
		[[nodiscard]] bool          RepairWeaponizeHostiles() const noexcept { return _repairWeaponize; }
		[[nodiscard]] bool          RepairImmuneEssential() const noexcept { return _repairImmuneEssential; }

		// --- chaotic portals ---
		//
		// A temporary spatial rupture: pull toward the hole, eject matter,
		// fire flavor triggers, collapse leftover energy through Construct.
		// Not a teleport. Not a Havok portal actor. One keyword; flavor is
		// the SPEL Editor ID (ChaoticRift, VoidMaw, TemporalFracture,
		// PlasmaBreach, NaniteGate). Extra emitters chain small ruptures
		// along aim rather than widening one hole.
		[[nodiscard]] bool        PortalEnabled() const noexcept { return _portalEnabled; }
		[[nodiscard]] std::size_t PortalMaxLive() const noexcept { return _portalMaxLive; }
		[[nodiscard]] float       PortalDuration() const noexcept { return _portalDuration; }
		[[nodiscard]] float       PortalTickInterval() const noexcept { return _portalTickInterval; }
		[[nodiscard]] float       PortalRadius() const noexcept { return _portalRadius; }
		[[nodiscard]] float       PortalPull() const noexcept { return _portalPull; }
		[[nodiscard]] float       PortalEssencePerSecond() const noexcept { return _portalEssence; }
		[[nodiscard]] float       PortalEnergyToDamage() const noexcept { return _portalEnergyToDamage; }
		[[nodiscard]] float       PortalMaxDamage() const noexcept { return _portalMaxDamage; }
		[[nodiscard]] float       PortalInstabilityRate() const noexcept { return _portalInstability; }
		[[nodiscard]] float       PortalFluxThreshold() const noexcept { return _portalFluxThreshold; }
		[[nodiscard]] float       PortalEjectMass() const noexcept { return _portalEjectMass; }
		[[nodiscard]] float       PortalEjectInterval() const noexcept { return _portalEjectInterval; }
		[[nodiscard]] float       PortalEjectSpeed() const noexcept { return _portalEjectSpeed; }
		[[nodiscard]] float       PortalLaunchHeight() const noexcept { return _portalLaunchHeight; }
		[[nodiscard]] bool        PortalHurtsCaster() const noexcept { return _portalHurtsCaster; }
		[[nodiscard]] float       PortalSnapEnergy() const noexcept { return _portalSnapEnergy; }
		[[nodiscard]] float       PortalEchoDelay() const noexcept { return _portalEchoDelay; }
		[[nodiscard]] float       PortalDurability() const noexcept { return _portalDurability; }
		[[nodiscard]] float       PortalTriggerDrain() const noexcept { return _portalTriggerDrain; }

		// --- dimensional rift ---------------------------------------------
		//
		// Its own base spell. A bounded aperture: gravity/time remap, entropy
		// bank, optional linked transfer. Not Portal (not a teleport hole)
		// and not Horror's Arc_Behavior_Rift. Pulse / Linked / Well /
		// Fracture are grid flavors, not extra SPELs. Gravity Matrix / Host
		// of Chains / Electric Orb / Burgeoning Growth ride as payload
		// synergies on the mouth.
		[[nodiscard]] bool          DimRiftEnabled() const noexcept { return _dimRiftEnabled; }
		[[nodiscard]] std::size_t   DimRiftMaxLive() const noexcept { return _dimRiftMaxLive; }
		[[nodiscard]] float         DimRiftRadius() const noexcept { return _dimRiftRadius; }
		[[nodiscard]] float         DimRiftDepth() const noexcept { return _dimRiftDepth; }
		[[nodiscard]] float         DimRiftDuration() const noexcept { return _dimRiftDuration; }
		[[nodiscard]] float         DimRiftPulseDuration() const noexcept { return _dimRiftPulseDuration; }
		[[nodiscard]] float         DimRiftLaunchHeight() const noexcept { return _dimRiftLaunchHeight; }
		[[nodiscard]] float         DimRiftGravityScale() const noexcept { return _dimRiftGravity; }
		[[nodiscard]] float         DimRiftTimeScale() const noexcept { return _dimRiftTime; }
		[[nodiscard]] float         DimRiftDrag() const noexcept { return _dimRiftDrag; }
		[[nodiscard]] float         DimRiftPull() const noexcept { return _dimRiftPull; }
		[[nodiscard]] float         DimRiftBandwidth() const noexcept { return _dimRiftBandwidth; }
		[[nodiscard]] float         DimRiftTickInterval() const noexcept { return _dimRiftTick; }
		[[nodiscard]] float         DimRiftLeachRate() const noexcept { return _dimRiftLeach; }
		[[nodiscard]] float         DimRiftLeachDiminish() const noexcept { return _dimRiftLeachDim; }
		[[nodiscard]] float         DimRiftEntropyCap() const noexcept { return _dimRiftEntropyCap; }
		[[nodiscard]] float         DimRiftWarnThreshold() const noexcept { return _dimRiftWarn; }
		[[nodiscard]] float         DimRiftWellGravityMult() const noexcept { return _dimRiftWellGrav; }
		[[nodiscard]] float         DimRiftEjectSpeed() const noexcept { return _dimRiftEject; }
		[[nodiscard]] float         DimRiftEssencePerSecond() const noexcept { return _dimRiftEssence; }
		[[nodiscard]] float         DimRiftEnergyToDamage() const noexcept { return _dimRiftEnergyToDamage; }
		[[nodiscard]] float         DimRiftMaxDamage() const noexcept { return _dimRiftMaxDamage; }
		[[nodiscard]] float         DimRiftHitCooldown() const noexcept { return _dimRiftHitCooldown; }
		[[nodiscard]] std::uint32_t DimRiftShards() const noexcept { return _dimRiftShards; }
		[[nodiscard]] float         DimRiftShardSpeed() const noexcept { return _dimRiftShardSpeed; }
		[[nodiscard]] float         DimRiftShardLife() const noexcept { return _dimRiftShardLife; }
		[[nodiscard]] float         DimRiftCraterDuration() const noexcept { return _dimRiftCrater; }
		[[nodiscard]] bool          DimRiftHurtsCaster() const noexcept { return _dimRiftHurtsCaster; }
		[[nodiscard]] bool          DimRiftTransfersCaster() const noexcept { return _dimRiftTransfersCaster; }
		[[nodiscard]] bool          DimRiftTriggersOnFriendly() const noexcept { return _dimRiftTriggersOnFriendly; }
		[[nodiscard]] float         DimRiftFriendlyDamage() const noexcept { return _dimRiftFriendlyDamage; }
		[[nodiscard]] float         DimRiftCasterDamage() const noexcept { return _dimRiftCasterDamage; }
		[[nodiscard]] float         DimRiftNeutralDamage() const noexcept { return _dimRiftNeutralDamage; }

		// --- devices (mine, turret, drone) ---
		//
		// Placeable matter with a stored warhead. The DEST body is the
		// durability; leftover essence plus unused warhead convert on break,
		// fuse, or loadout swap. Drones are point-mass seekers, not Havok NP.
		[[nodiscard]] bool  DeviceEnabled() const noexcept { return _deviceEnabled; }
		[[nodiscard]] bool  DeviceHurtsCaster() const noexcept { return _deviceHurtsCaster; }
		[[nodiscard]] float DevicePlaceRange() const noexcept { return _devicePlaceRange; }
		[[nodiscard]] float DeviceSpawnOffset() const noexcept { return _deviceSpawnOffset; }
		[[nodiscard]] float DeviceLaunchHeight() const noexcept { return _deviceLaunchHeight; }
		[[nodiscard]] float DeviceSpread() const noexcept { return _deviceSpread; }
		[[nodiscard]] float DeviceBlastFloor() const noexcept { return _deviceBlastFloor; }
		[[nodiscard]] float DeviceMineRadius() const noexcept { return _deviceMineRadius; }
		[[nodiscard]] float DeviceMineArm() const noexcept { return _deviceMineArm; }
		[[nodiscard]] float DeviceMineDuration() const noexcept { return _deviceMineDuration; }
		[[nodiscard]] float DeviceMineEnergy() const noexcept { return _deviceMineEnergy; }
		[[nodiscard]] float DeviceMineThrowSpeed() const noexcept { return _deviceMineThrowSpeed; }
		[[nodiscard]] float DeviceMineRestitution() const noexcept { return _deviceMineRestitution; }
		[[nodiscard]] float DeviceMineSettleSpeed() const noexcept { return _deviceMineSettleSpeed; }
		[[nodiscard]] float DeviceMineTriggerMul() const noexcept { return _deviceMineTriggerMul; }
		[[nodiscard]] float DeviceMineImpulse() const noexcept { return _deviceMineImpulse; }
		[[nodiscard]] std::uint32_t DeviceMineShrapnel() const noexcept { return _deviceMineShrapnel; }
		[[nodiscard]] std::size_t DeviceMaxMines() const noexcept { return _deviceMaxMines; }
		[[nodiscard]] float DeviceTurretRange() const noexcept { return _deviceTurretRange; }
		[[nodiscard]] float DeviceTurretArm() const noexcept { return _deviceTurretArm; }
		[[nodiscard]] float DeviceTurretDuration() const noexcept { return _deviceTurretDuration; }
		[[nodiscard]] float DeviceTurretTickInterval() const noexcept { return _deviceTurretTick; }
		[[nodiscard]] float DeviceTurretEnergy() const noexcept { return _deviceTurretEnergy; }
		[[nodiscard]] float DeviceTurretDegen() const noexcept { return _deviceTurretDegen; }
		[[nodiscard]] float DeviceTurretHull() const noexcept { return _deviceTurretHull; }
		[[nodiscard]] float DeviceTurretIntra() const noexcept { return _deviceTurretIntra; }
		[[nodiscard]] float DeviceTurretFollow() const noexcept { return _deviceTurretFollow; }
		[[nodiscard]] float DeviceTurretCrawl() const noexcept { return _deviceTurretCrawl; }
		[[nodiscard]] std::uint32_t DeviceTurretVolley() const noexcept { return _deviceTurretVolley; }
		[[nodiscard]] std::uint32_t DeviceTurretHits() const noexcept { return _deviceTurretHits; }
		[[nodiscard]] std::size_t DeviceMaxTurrets() const noexcept { return _deviceMaxTurrets; }
		[[nodiscard]] float DeviceDroneMass() const noexcept { return _deviceDroneMass; }
		[[nodiscard]] float DeviceDroneSpeed() const noexcept { return _deviceDroneSpeed; }
		[[nodiscard]] float DeviceDroneRadius() const noexcept { return _deviceDroneRadius; }
		[[nodiscard]] float DeviceDroneTurnRate() const noexcept { return _deviceDroneTurn; }
		[[nodiscard]] float DeviceDroneSeekRange() const noexcept { return _deviceDroneSeek; }
		[[nodiscard]] float DeviceDroneLifetime() const noexcept { return _deviceDroneLife; }
		[[nodiscard]] float DeviceDroneEnergy() const noexcept { return _deviceDroneEnergy; }
		[[nodiscard]] std::size_t DeviceMaxDrones() const noexcept { return _deviceMaxDrones; }
		// Recall Automate (virtual Rare on a Device branch): intercept drone.
		[[nodiscard]] float         DeviceRecallLife() const noexcept { return _deviceRecallLife; }
		[[nodiscard]] float         DeviceRecallSpeed() const noexcept { return _deviceRecallSpeed; }
		[[nodiscard]] float         DeviceRecallRadius() const noexcept { return _deviceRecallRadius; }
		[[nodiscard]] std::uint32_t DeviceRecallHits() const noexcept { return _deviceRecallHits; }
		[[nodiscard]] float         DeviceRecallWarhead() const noexcept { return _deviceRecallWarhead; }
		[[nodiscard]] float         DeviceRecallHold() const noexcept { return _deviceRecallHold; }
		[[nodiscard]] float DeviceAllyArm() const noexcept { return _deviceAllyArm; }
		[[nodiscard]] float DeviceAllyDuration() const noexcept { return _deviceAllyDuration; }
		[[nodiscard]] float DeviceAllySpeed() const noexcept { return _deviceAllySpeed; }
		[[nodiscard]] float DeviceAllyRadius() const noexcept { return _deviceAllyRadius; }
		[[nodiscard]] float DeviceAllyTick() const noexcept { return _deviceAllyTick; }
		[[nodiscard]] float DeviceAllyEnergy() const noexcept { return _deviceAllyEnergy; }
		[[nodiscard]] float DeviceAllyHold() const noexcept { return _deviceAllyHold; }
		[[nodiscard]] std::size_t DeviceMaxAllies() const noexcept { return _deviceMaxAllies; }
		[[nodiscard]] float DeviceBoltSpeed() const noexcept { return _deviceBoltSpeed; }
		[[nodiscard]] float DeviceBoltLife() const noexcept { return _deviceBoltLife; }
		[[nodiscard]] float DeviceBoltHitR() const noexcept { return _deviceBoltHitR; }
		[[nodiscard]] float DeviceBroodArm() const noexcept { return _deviceBroodArm; }
		[[nodiscard]] float DeviceBroodDuration() const noexcept { return _deviceBroodDuration; }
		[[nodiscard]] float DeviceBroodSpeed() const noexcept { return _deviceBroodSpeed; }
		[[nodiscard]] float DeviceBroodRadius() const noexcept { return _deviceBroodRadius; }
		[[nodiscard]] float DeviceBroodTick() const noexcept { return _deviceBroodTick; }
		[[nodiscard]] float DeviceBroodEnergy() const noexcept { return _deviceBroodEnergy; }
		[[nodiscard]] float DeviceBroodOrbit() const noexcept { return _deviceBroodOrbit; }
		[[nodiscard]] std::uint32_t DeviceBroodHits() const noexcept { return _deviceBroodHits; }
		[[nodiscard]] float DeviceSphereArm() const noexcept { return _deviceSphereArm; }
		[[nodiscard]] float DeviceSphereRadius() const noexcept { return _deviceSphereRadius; }
		[[nodiscard]] float DeviceSphereEnergy() const noexcept { return _deviceSphereEnergy; }
		[[nodiscard]] float DeviceSphereTrigger() const noexcept { return _deviceSphereTrigger; }
		[[nodiscard]] float DeviceSphereCrashMul() const noexcept { return _deviceSphereCrashMul; }
		[[nodiscard]] float DeviceSphereSpeedScale() const noexcept { return _deviceSphereSpeedScale; }
		[[nodiscard]] float DeviceSphereSpeedMul() const noexcept { return _deviceSphereSpeedMul; }
		[[nodiscard]] float DeviceSphereCrashSpeed() const noexcept { return _deviceSphereCrashSpeed; }
		[[nodiscard]] float DeviceSphereCrashPad() const noexcept { return _deviceSphereCrashPad; }
		[[nodiscard]] std::uint32_t DeviceSphereHits() const noexcept { return _deviceSphereHits; }
		[[nodiscard]] std::uint32_t DeviceSphereMaxCharges() const noexcept { return _deviceSphereMaxCharges; }

		// PHASE WRAP (Warp Strike). One hop per TES / Flight shot. Drain
		// numbers live on the living-weapon pack; these are spatial only.
		[[nodiscard]] bool  WarpStrikeEnabled() const noexcept { return _warpStrikeEnabled; }
		[[nodiscard]] float WarpStrikeTrigger() const noexcept { return _warpStrikeTrigger; }
		[[nodiscard]] float WarpStrikeMaxTravel() const noexcept { return _warpStrikeMaxTravel; }
		[[nodiscard]] float WarpStrikeClearance() const noexcept { return _warpStrikeClearance; }
		[[nodiscard]] float WarpStrikeForward() const noexcept { return _warpStrikeForward; }

		// PHASE CRASH (Phantom Strike). Spatial + timing only. Identity
		// lives on the living-weapon pack; crash dealt/resist are here so
		// Kinetics can read them without a SWP include.
		[[nodiscard]] bool  PhantomStrikeEnabled() const noexcept { return _phantomStrikeEnabled; }
		[[nodiscard]] float PhantomStrikeClearance() const noexcept { return _phantomStrikeClearance; }
		[[nodiscard]] float PhantomStrikeCooldown() const noexcept { return _phantomStrikeCooldown; }
		[[nodiscard]] float PhantomStrikeEmpowered() const noexcept { return _phantomStrikeEmpowered; }
		[[nodiscard]] float PhantomStrikeAimLock() const noexcept { return _phantomStrikeAimLock; }
		[[nodiscard]] float PhantomStrikeDash() const noexcept { return _phantomStrikeDash; }
		[[nodiscard]] float PhantomStrikeDealtMul() const noexcept { return _phantomStrikeDealtMul; }
		[[nodiscard]] float PhantomStrikeResist() const noexcept { return _phantomStrikeResist; }
		[[nodiscard]] float PhantomStrikeMinSpeed() const noexcept { return _phantomStrikeMinSpeed; }
		[[nodiscard]] float PhantomStrikeCrashMul() const noexcept { return _phantomStrikeCrashMul; }
		[[nodiscard]] float PhantomStrikeCrashMax() const noexcept { return _phantomStrikeCrashMax; }
		[[nodiscard]] float PhantomStrikeCrashPad() const noexcept { return _phantomStrikeCrashPad; }

		// MANTLE PEAK (Apotheosis). Aether toggle + collision stand-in.
		// Identity / equip penalty live here so Kinetics can skip crash without
		// a SWP include. uKey is SFSE InputMap (G = 0x22). DualCast unused.
		[[nodiscard]] bool          ApotheosisEnabled() const noexcept { return _apotheosisEnabled; }
		[[nodiscard]] std::uint32_t ApotheosisKey() const noexcept { return _apotheosisKey; }
		[[nodiscard]] std::uint32_t ApotheosisGamepad() const noexcept { return _apotheosisGamepad; }
		[[nodiscard]] float         ApotheosisActivation() const noexcept { return _apotheosisActivation; }
		[[nodiscard]] float         ApotheosisSustain() const noexcept { return _apotheosisSustain; }
		[[nodiscard]] float         ApotheosisDuration() const noexcept { return _apotheosisDuration; }
		[[nodiscard]] float         ApotheosisFree() const noexcept { return _apotheosisFree; }
		[[nodiscard]] float         ApotheosisCooldown() const noexcept { return _apotheosisCooldown; }
		[[nodiscard]] float         ApotheosisDefense() const noexcept { return _apotheosisDefense; }
		[[nodiscard]] float         ApotheosisOverlap() const noexcept { return _apotheosisOverlap; }
		[[nodiscard]] float         ApotheosisHazardMax() const noexcept { return _apotheosisHazardMax; }
		[[nodiscard]] float         ApotheosisShimmer() const noexcept { return _apotheosisShimmer; }

		// VOID SLICE (Displacement). Spatial + charge pool. Identity is the
		// Displacement super; Blink/Strafe hexes stay shot/signature only.
		[[nodiscard]] bool          VoidSliceEnabled() const noexcept { return _voidSliceEnabled; }
		[[nodiscard]] float         VoidSliceBase() const noexcept { return _voidSliceBase; }
		[[nodiscard]] float         VoidSlicePercent() const noexcept { return _voidSlicePercent; }
		[[nodiscard]] std::uint32_t VoidSliceCharges() const noexcept { return _voidSliceCharges; }
		[[nodiscard]] float         VoidSliceCooldown() const noexcept { return _voidSliceCooldown; }
		[[nodiscard]] float         VoidSliceForward() const noexcept { return _voidSliceForward; }
		[[nodiscard]] float         VoidSliceLateral() const noexcept { return _voidSliceLateral; }
		[[nodiscard]] float         VoidSliceBackward() const noexcept { return _voidSliceBackward; }
		[[nodiscard]] float         VoidSliceSweep() const noexcept { return _voidSliceSweep; }
		[[nodiscard]] float         VoidSliceDash() const noexcept { return _voidSliceDash; }
		[[nodiscard]] std::uint32_t VoidSliceHitCap() const noexcept { return _voidSliceHitCap; }

		// STRAFING STRIKES. Auto-volley while A/D held; no manual mantle.
		[[nodiscard]] bool          StrafingStrikesEnabled() const noexcept { return _strafingStrikesEnabled; }
		[[nodiscard]] float         StrafingStrikesRofAuto() const noexcept { return _strafingStrikesRofAuto; }
		[[nodiscard]] float         StrafingStrikesRofCharged() const noexcept { return _strafingStrikesRofCharged; }
		[[nodiscard]] float         StrafingStrikesAutoPeriod() const noexcept { return _strafingStrikesAutoPeriod; }
		[[nodiscard]] float         StrafingStrikesChargedPeriod() const noexcept { return _strafingStrikesChargedPeriod; }
		[[nodiscard]] std::uint32_t StrafingStrikesAdded() const noexcept { return _strafingStrikesAdded; }
		[[nodiscard]] float         StrafingStrikesBroadside() const noexcept { return _strafingStrikesBroadside; }
		[[nodiscard]] float         StrafingStrikesSpread() const noexcept { return _strafingStrikesSpread; }
		[[nodiscard]] std::uint32_t StrafingStrikesMaxProjectiles() const noexcept { return _strafingStrikesMaxProjectiles; }
		[[nodiscard]] float         StrafingStrikesRange() const noexcept { return _strafingStrikesRange; }

		[[nodiscard]] bool  ImbueEnabled() const noexcept { return _imbueEnabled; }
		[[nodiscard]] float ImbueDuration() const noexcept { return _imbueDuration; }
		[[nodiscard]] float ImbueMeleeRange() const noexcept { return _imbueMeleeRange; }
		[[nodiscard]] float ImbueMinDrop() const noexcept { return _imbueMinDrop; }
		[[nodiscard]] float ImbueHitCooldown() const noexcept { return _imbueHitCooldown; }

		[[nodiscard]] bool          SawEnabled() const noexcept { return _sawEnabled; }
		[[nodiscard]] bool          SawHurtsCaster() const noexcept { return _sawHurtsCaster; }
		[[nodiscard]] std::size_t   SawMaxLive() const noexcept { return _sawMaxLive; }
		[[nodiscard]] float         SawMass() const noexcept { return _sawMass; }
		[[nodiscard]] float         SawSpeed() const noexcept { return _sawSpeed; }
		[[nodiscard]] float         SawOmega() const noexcept { return _sawOmega; }
		[[nodiscard]] float         SawRadius() const noexcept { return _sawRadius; }
		[[nodiscard]] float         SawInertiaScale() const noexcept { return _sawInertia; }
		[[nodiscard]] float         SawLifetime() const noexcept { return _sawLife; }
		[[nodiscard]] float         SawLaunchHeight() const noexcept { return _sawLaunchHeight; }
		[[nodiscard]] float         SawSpread() const noexcept { return _sawSpread; }
		[[nodiscard]] float         SawDrag() const noexcept { return _sawDrag; }
		[[nodiscard]] float         SawSpinDrag() const noexcept { return _sawSpinDrag; }
		[[nodiscard]] float         SawEnergyToDamage() const noexcept { return _sawEnergyToDamage; }
		[[nodiscard]] float         SawEnergyToShove() const noexcept { return _sawEnergyToShove; }
		[[nodiscard]] float         SawMaxDamage() const noexcept { return _sawMaxDamage; }
		[[nodiscard]] float         SawHitCooldown() const noexcept { return _sawHitCooldown; }
		[[nodiscard]] float         SawImpactStress() const noexcept { return _sawImpactStress; }
		[[nodiscard]] float         SawGrindRate() const noexcept { return _sawGrindRate; }
		[[nodiscard]] float         SawGrindStress() const noexcept { return _sawGrindStress; }
		[[nodiscard]] float         SawRestitution() const noexcept { return _sawRestitution; }
		[[nodiscard]] float         SawPierceLoss() const noexcept { return _sawPierceLoss; }
		[[nodiscard]] std::uint32_t SawBounces() const noexcept { return _sawBounces; }
		[[nodiscard]] std::uint32_t SawPierces() const noexcept { return _sawPierces; }
		[[nodiscard]] std::uint32_t SawClusterCount() const noexcept { return _sawClusterCount; }
		[[nodiscard]] float         SawClusterSpread() const noexcept { return _sawClusterSpread; }
		[[nodiscard]] float         SawClusterLifetime() const noexcept { return _sawClusterLife; }
		[[nodiscard]] float         SawBounceRange() const noexcept { return _sawBounceRange; }
		[[nodiscard]] float         SawHomingRange() const noexcept { return _sawHomingRange; }
		[[nodiscard]] float         SawHomingTurnRate() const noexcept { return _sawHomingTurn; }
		[[nodiscard]] float         SawOrbitRadius() const noexcept { return _sawOrbitRadius; }
		[[nodiscard]] float         SawOrbitRate() const noexcept { return _sawOrbitRate; }
		[[nodiscard]] float         SawSpiralRadius() const noexcept { return _sawSpiralRadius; }
		[[nodiscard]] float         SawSpiralRate() const noexcept { return _sawSpiralRate; }
		[[nodiscard]] float         SawPullRange() const noexcept { return _sawPullRange; }
		[[nodiscard]] float         SawPullForce() const noexcept { return _sawPullForce; }
		[[nodiscard]] float         SawPullPotentialDrain() const noexcept { return _sawPullDrain; }
		[[nodiscard]] float         SawOverspinOmega() const noexcept { return _sawOverspinOmega; }
		[[nodiscard]] float         SawOverspinFraction() const noexcept { return _sawOverspinFraction; }
		[[nodiscard]] float         SawOverspinRadius() const noexcept { return _sawOverspinRadius; }
		[[nodiscard]] float         SawPhaseDamageScale() const noexcept { return _sawPhaseDamage; }
		[[nodiscard]] float         SawPhaseArcaneCost() const noexcept { return _sawPhaseArcane; }
		[[nodiscard]] float         SawEntropyDurability() const noexcept { return _sawEntropyDurability; }
		[[nodiscard]] float         SawEntropyPotentialDrain() const noexcept { return _sawEntropyDrain; }
		[[nodiscard]] float         SawEntropyFieldLife() const noexcept { return _sawEntropyFieldLife; }
		[[nodiscard]] float         SawRendPotentialFraction() const noexcept { return _sawRendPotential; }
		[[nodiscard]] float         SawRendDamageScale() const noexcept { return _sawRendDamage; }
		[[nodiscard]] float         SawBounceDamageStep() const noexcept { return _sawBounceDamageStep; }
		[[nodiscard]] float         SawEchoDelay() const noexcept { return _sawEchoDelay; }
		[[nodiscard]] float         SawEchoEnergyFraction() const noexcept { return _sawEchoEnergy; }
		[[nodiscard]] float         SawSpinSoundThreshold() const noexcept { return _sawSpinSoundOmega; }

		// --- flail (ball and chain) ---
		//
		// A point mass on an inelastic tether. Damage is 1/2 m v^2 converted
		// with [Chain] fEnergyToDamage, so a heavier core and a faster swing
		// are the same lever. Extra projectiles raise the mass linearly and the
		// radius as the cube root -- one denser graviton, not several balls.
		[[nodiscard]] float FlailMass() const noexcept { return _flailMass; }
		[[nodiscard]] float FlailLength() const noexcept { return _flailLength; }
		[[nodiscard]] float FlailRadius() const noexcept { return _flailRadius; }
		[[nodiscard]] float FlailPull() const noexcept { return _flailPull; }
		[[nodiscard]] float FlailDuration() const noexcept { return _flailDuration; }
		[[nodiscard]] float FlailLaunchSpeed() const noexcept { return _flailLaunchSpeed; }
		[[nodiscard]] float FlailMaxSpeed() const noexcept { return _flailMaxSpeed; }
		[[nodiscard]] float FlailSpawnOffset() const noexcept { return _flailSpawnOffset; }
		[[nodiscard]] float FlailLaunchHeight() const noexcept { return _flailLaunchHeight; }
		[[nodiscard]] float FlailGravity() const noexcept { return _flailGravity; }
		[[nodiscard]] float FlailDamping() const noexcept { return _flailDamping; }
		[[nodiscard]] float FlailSpinAccel() const noexcept { return _flailSpinAccel; }
		[[nodiscard]] bool  FlailSpinOnIronSights() const noexcept { return _flailSpinOnSights; }
		[[nodiscard]] float FlailRestitution() const noexcept { return _flailRestitution; }
		[[nodiscard]] float FlailHitCooldown() const noexcept { return _flailHitCooldown; }
		[[nodiscard]] float FlailMaxDamage() const noexcept { return _flailMaxDamage; }
		[[nodiscard]] float FlailJumpRange() const noexcept { return _flailJumpRange; }
		[[nodiscard]] float FlailTrailRadius() const noexcept { return _flailTrailRadius; }
		[[nodiscard]] float FlailTrailInterval() const noexcept { return _flailTrailInterval; }
		[[nodiscard]] float FlailWrapPull() const noexcept { return _flailWrapPull; }
		[[nodiscard]] float FlailSingularityBonus() const noexcept { return _flailSingularityBonus; }
		[[nodiscard]] bool  FlailHurtsCaster() const noexcept { return _flailHurtsCaster; }
		[[nodiscard]] const std::string& FlailImpactExplosion() const noexcept { return _flailImpactExpl; }

		// --- flight (spiral, homing, orbit, pierce, bounce, cluster) ---
		//
		// Point-mass rounds. Every one of them prices its hit as 1/2 m v^2
		// converted by fEnergyToDamage, so speed is the dominant term: energy
		// goes as the square of velocity, and drag bleeding v is what makes a
		// long flight genuinely weaker rather than nominally so.
		[[nodiscard]] bool  FlightEnabled() const noexcept { return _flightEnabled; }
		[[nodiscard]] float FlightMass() const noexcept { return _flightMass; }
		[[nodiscard]] float FlightSpeed() const noexcept { return _flightSpeed; }
		[[nodiscard]] float FlightRadius() const noexcept { return _flightRadius; }
		[[nodiscard]] float FlightDrag() const noexcept { return _flightDrag; }
		[[nodiscard]] float FlightMinSpeed() const noexcept { return _flightMinSpeed; }
		[[nodiscard]] float FlightMaxRange() const noexcept { return _flightMaxRange; }
		[[nodiscard]] float FlightLifetime() const noexcept { return _flightLifetime; }
		[[nodiscard]] float FlightLaunchHeight() const noexcept { return _flightLaunchHeight; }
		[[nodiscard]] float FlightEnergyToDamage() const noexcept { return _flightEnergyToDamage; }
		[[nodiscard]] float FlightEnergyToShove() const noexcept { return _flightEnergyToShove; }
		[[nodiscard]] float FlightMaxDamage() const noexcept { return _flightMaxDamage; }
		[[nodiscard]] float FlightHitCooldown() const noexcept { return _flightHitCooldown; }
		[[nodiscard]] bool  FlightHurtsCaster() const noexcept { return _flightHurtsCaster; }
		[[nodiscard]] float FlightBurstSpread() const noexcept { return _flightBurstSpread; }
		[[nodiscard]] std::size_t FlightMaxInFlight() const noexcept { return _flightMaxInFlight; }

		// Motion rules.
		[[nodiscard]] float FlightSpiralRadius() const noexcept { return _flightSpiralRadius; }
		[[nodiscard]] float FlightSpiralRate() const noexcept { return _flightSpiralRate; }
		[[nodiscard]] float FlightHomingTurnRate() const noexcept { return _flightHomingTurnRate; }
		[[nodiscard]] float FlightHomingRange() const noexcept { return _flightHomingRange; }
		[[nodiscard]] float FlightOrbitRadius() const noexcept { return _flightOrbitRadius; }
		[[nodiscard]] float FlightOrbitRate() const noexcept { return _flightOrbitRate; }

		// Contact rules. Restitution and pierce loss are both energy taxes:
		// since damage is v-squared, a bounce at 0.8 speed lands at 64%.
		[[nodiscard]] std::uint32_t FlightPierces() const noexcept { return _flightPierces; }
		[[nodiscard]] float        FlightPierceLoss() const noexcept { return _flightPierceLoss; }
		[[nodiscard]] std::uint32_t FlightBounces() const noexcept { return _flightBounces; }
		[[nodiscard]] float        FlightRestitution() const noexcept { return _flightRestitution; }
		[[nodiscard]] float        FlightBounceRange() const noexcept { return _flightBounceRange; }
		[[nodiscard]] std::uint32_t FlightClusterCount() const noexcept { return _flightClusterCount; }
		[[nodiscard]] float        FlightClusterSpread() const noexcept { return _flightClusterSpread; }
		[[nodiscard]] float        FlightClusterLifetime() const noexcept { return _flightClusterLifetime; }
		// Shatter (bounce+cluster on one SPEL). Fragments still divide energy.
		// Stress scales 1/2mv^2 into Construct durability. Pen is C_pen * N
		// on the impact body only, capped at a quarter of fMaxDamage.
		[[nodiscard]] std::uint32_t FlightShatterFragments() const noexcept { return _flightShatterFragments; }
		[[nodiscard]] float        FlightShatterStress() const noexcept { return _flightShatterStress; }
		[[nodiscard]] float        FlightShatterSnap() const noexcept { return _flightShatterSnap; }
		[[nodiscard]] float        FlightShatterPen() const noexcept { return _flightShatterPen; }

		// --- vine orb (hold-charge caustic splash) ---
		[[nodiscard]] bool          VineOrbEnabled() const noexcept { return _vineOrbEnabled; }
		[[nodiscard]] bool          VineOrbHoldToCharge() const noexcept { return _vineOrbHoldToCharge; }
		[[nodiscard]] float         VineOrbChargeGrace() const noexcept { return _vineOrbChargeGrace; }
		[[nodiscard]] float         VineOrbMaxCharge() const noexcept { return _vineOrbMaxCharge; }
		[[nodiscard]] float         VineOrbEssencePerSecond() const noexcept { return _vineOrbEssencePerSecond; }
		[[nodiscard]] float         VineOrbPotentialPerSecond() const noexcept { return _vineOrbPotentialPerSecond; }
		[[nodiscard]] float         VineOrbFragileDurability() const noexcept { return _vineOrbFragileDurability; }
		[[nodiscard]] float         VineOrbPressureStress() const noexcept { return _vineOrbPressureStress; }
		[[nodiscard]] std::uint32_t VineOrbVineCount() const noexcept { return _vineOrbVineCount; }
		[[nodiscard]] std::uint32_t VineOrbShellCount() const noexcept { return _vineOrbShellCount; }
		[[nodiscard]] float         VineOrbVineSeek() const noexcept { return _vineOrbVineSeek; }
		[[nodiscard]] float         VineOrbVineLatch() const noexcept { return _vineOrbVineLatch; }
		[[nodiscard]] float         VineOrbVineBind() const noexcept { return _vineOrbVineBind; }
		[[nodiscard]] float         VineOrbReleaseSpeed() const noexcept { return _vineOrbReleaseSpeed; }
		[[nodiscard]] float         VineOrbHitRadius() const noexcept { return _vineOrbHitRadius; }
		[[nodiscard]] float         VineOrbSprayMass() const noexcept { return _vineOrbSprayMass; }
		[[nodiscard]] float         VineOrbSpraySpeedMul() const noexcept { return _vineOrbSpraySpeedMul; }
		[[nodiscard]] float         VineOrbForwardBias() const noexcept { return _vineOrbForwardBias; }
		[[nodiscard]] float         VineOrbPuddleMass() const noexcept { return _vineOrbPuddleMass; }
		[[nodiscard]] float         VineOrbConstrictImpulse() const noexcept { return _vineOrbConstrictImpulse; }
		[[nodiscard]] float         VineOrbConstrictDuration() const noexcept { return _vineOrbConstrictDuration; }
		[[nodiscard]] float         VineOrbMaxDamage() const noexcept { return _vineOrbMaxDamage; }
		[[nodiscard]] float         VineOrbFriendlySprayMul() const noexcept { return _vineOrbFriendlySprayMul; }
		[[nodiscard]] const std::string& VineOrbPayloadMaterial() const noexcept { return _vineOrbPayloadMaterial; }
		[[nodiscard]] const std::string& VineOrbGasMaterial() const noexcept { return _vineOrbGasMaterial; }
		[[nodiscard]] float         VineOrbGasMass() const noexcept { return _vineOrbGasMass; }
		[[nodiscard]] bool          VineOrbHurtsCaster() const noexcept { return _vineOrbHurtsCaster; }
		[[nodiscard]] std::size_t   VineOrbMaxLive() const noexcept { return _vineOrbMaxLive; }

		// --- dragon breath (charged elemental cone) ---
		[[nodiscard]] bool          DragonBreathEnabled() const noexcept { return _dragonBreathEnabled; }
		[[nodiscard]] bool          DragonBreathHoldToCharge() const noexcept { return _dragonBreathHoldToCharge; }
		[[nodiscard]] float         DragonBreathChargeGrace() const noexcept { return _dragonBreathChargeGrace; }
		[[nodiscard]] float         DragonBreathMaxCharge() const noexcept { return _dragonBreathMaxCharge; }
		[[nodiscard]] float         DragonBreathEssencePerSecond() const noexcept { return _dragonBreathEssencePerSecond; }
		[[nodiscard]] float         DragonBreathSustainEssence() const noexcept { return _dragonBreathSustainEssence; }
		[[nodiscard]] float         DragonBreathPotentialPerSecond() const noexcept { return _dragonBreathPotentialPerSecond; }
		[[nodiscard]] float         DragonBreathDurability() const noexcept { return _dragonBreathDurability; }
		[[nodiscard]] float         DragonBreathPressureStress() const noexcept { return _dragonBreathPressureStress; }
		[[nodiscard]] float         DragonBreathEmitStress() const noexcept { return _dragonBreathEmitStress; }
		[[nodiscard]] float         DragonBreathImpactStress() const noexcept { return _dragonBreathImpactStress; }
		[[nodiscard]] float         DragonBreathLaunchHeight() const noexcept { return _dragonBreathLaunchHeight; }
		[[nodiscard]] float         DragonBreathConeSpread() const noexcept { return _dragonBreathConeSpread; }
		[[nodiscard]] float         DragonBreathRange() const noexcept { return _dragonBreathRange; }
		[[nodiscard]] float         DragonBreathMass() const noexcept { return _dragonBreathMass; }
		[[nodiscard]] float         DragonBreathSpeed() const noexcept { return _dragonBreathSpeed; }
		[[nodiscard]] float         DragonBreathRadius() const noexcept { return _dragonBreathRadius; }
		[[nodiscard]] float         DragonBreathDrag() const noexcept { return _dragonBreathDrag; }
		[[nodiscard]] float         DragonBreathEmitInterval() const noexcept { return _dragonBreathEmitInterval; }
		[[nodiscard]] std::uint32_t DragonBreathParticlesPerTick() const noexcept { return _dragonBreathParticlesPerTick; }
		[[nodiscard]] std::size_t   DragonBreathMaxParticles() const noexcept { return _dragonBreathMaxParticles; }
		[[nodiscard]] float         DragonBreathBurstDuration() const noexcept { return _dragonBreathBurstDuration; }
		[[nodiscard]] float         DragonBreathBurstRateMul() const noexcept { return _dragonBreathBurstRateMul; }
		[[nodiscard]] float         DragonBreathBurstSpeedMul() const noexcept { return _dragonBreathBurstSpeedMul; }
		[[nodiscard]] float         DragonBreathEnergyToDamage() const noexcept { return _dragonBreathEnergyToDamage; }
		[[nodiscard]] float         DragonBreathEnergyToShove() const noexcept { return _dragonBreathEnergyToShove; }
		[[nodiscard]] float         DragonBreathMaxDamage() const noexcept { return _dragonBreathMaxDamage; }
		[[nodiscard]] float         DragonBreathKnockdownImpulse() const noexcept { return _dragonBreathKnockdownImpulse; }
		[[nodiscard]] float         DragonBreathHitCooldown() const noexcept { return _dragonBreathHitCooldown; }
		[[nodiscard]] float         DragonBreathSafeEnergyCap() const noexcept { return _dragonBreathSafeEnergyCap; }
		[[nodiscard]] float         DragonBreathLingerRadius() const noexcept { return _dragonBreathLingerRadius; }
		[[nodiscard]] float         DragonBreathPuddleMass() const noexcept { return _dragonBreathPuddleMass; }
		[[nodiscard]] const std::string& DragonBreathPayloadMaterial() const noexcept { return _dragonBreathPayloadMaterial; }
		[[nodiscard]] bool          DragonBreathHurtsCaster() const noexcept { return _dragonBreathHurtsCaster; }
		[[nodiscard]] bool          DragonBreathSafeMode() const noexcept { return _dragonBreathSafeMode; }
		[[nodiscard]] bool          DragonBreathTriggersOnFriendly() const noexcept { return _dragonBreathTriggersOnFriendly; }
		[[nodiscard]] float         DragonBreathFriendlyDamage() const noexcept { return _dragonBreathFriendlyDamage; }
		[[nodiscard]] float         DragonBreathCasterDamage() const noexcept { return _dragonBreathCasterDamage; }
		[[nodiscard]] float         DragonBreathNeutralDamage() const noexcept { return _dragonBreathNeutralDamage; }
		[[nodiscard]] float         DragonBreathFriendlyShove() const noexcept { return _dragonBreathFriendlyShove; }
		[[nodiscard]] float         DragonBreathCasterShove() const noexcept { return _dragonBreathCasterShove; }
		[[nodiscard]] float         DragonBreathNeutralShove() const noexcept { return _dragonBreathNeutralShove; }
		[[nodiscard]] std::size_t   DragonBreathMaxLive() const noexcept { return _dragonBreathMaxLive; }
		[[nodiscard]] float         DragonBreathCoreDps() const noexcept { return _dragonBreathCoreDps; }
		[[nodiscard]] float         DragonBreathShearDps() const noexcept { return _dragonBreathShearDps; }
		[[nodiscard]] float         DragonBreathIgniteChance() const noexcept { return _dragonBreathIgniteChance; }
		[[nodiscard]] float         DragonBreathHeatPerSecond() const noexcept { return _dragonBreathHeatPerSecond; }
		[[nodiscard]] float         DragonBreathChargeHeatMul() const noexcept { return _dragonBreathChargeHeatMul; }
		[[nodiscard]] float         DragonBreathStreamHeatCap() const noexcept { return _dragonBreathStreamHeatCap; }
		[[nodiscard]] float         DragonBreathCoreSpreadMul() const noexcept { return _dragonBreathCoreSpreadMul; }
		[[nodiscard]] float         DragonBreathSweepImpulse() const noexcept { return _dragonBreathSweepImpulse; }
		[[nodiscard]] bool          DragonBreathPlantHazard() const noexcept { return _dragonBreathPlantHazard; }
		[[nodiscard]] float         DragonBreathVacuumPressure() const noexcept { return _dragonBreathVacuumPressure; }
		[[nodiscard]] float         DragonBreathVacuumRangeMul() const noexcept { return _dragonBreathVacuumRangeMul; }
		[[nodiscard]] float         DragonBreathVacuumPersistMul() const noexcept { return _dragonBreathVacuumPersistMul; }

		// --- flame lance (focused fire volume along spline) ---
		[[nodiscard]] bool          FlameLanceEnabled() const noexcept { return _flameLanceEnabled; }
		[[nodiscard]] bool          FlameLanceHoldToCharge() const noexcept { return _flameLanceHoldToCharge; }
		[[nodiscard]] float         FlameLanceLaunchHeight() const noexcept { return _flameLanceLaunchHeight; }
		[[nodiscard]] float         FlameLanceMaxCharge() const noexcept { return _flameLanceMaxCharge; }
		[[nodiscard]] float         FlameLanceMinCharge() const noexcept { return _flameLanceMinCharge; }
		[[nodiscard]] float         FlameLanceChargeGrace() const noexcept { return _flameLanceChargeGrace; }
		[[nodiscard]] float         FlameLancePotentialPerSecond() const noexcept { return _flameLancePotentialPerSecond; }
		[[nodiscard]] float         FlameLanceEssencePerSecond() const noexcept { return _flameLanceEssencePerSecond; }
		[[nodiscard]] float         FlameLanceThrowSpeed() const noexcept { return _flameLanceThrowSpeed; }
		[[nodiscard]] float         FlameLanceMinSpeed() const noexcept { return _flameLanceMinSpeed; }
		[[nodiscard]] float         FlameLanceMass() const noexcept { return _flameLanceMass; }
		[[nodiscard]] float         FlameLanceHitRadius() const noexcept { return _flameLanceHitRadius; }
		[[nodiscard]] float         FlameLanceRange() const noexcept { return _flameLanceRange; }
		[[nodiscard]] float         FlameLanceGroundDrop() const noexcept { return _flameLanceGroundDrop; }
		[[nodiscard]] float         FlameLanceGravity() const noexcept { return _flameLanceGravity; }
		[[nodiscard]] float         FlameLanceEnergyToDamage() const noexcept { return _flameLanceEnergyToDamage; }
		[[nodiscard]] float         FlameLanceEnergyToShove() const noexcept { return _flameLanceEnergyToShove; }
		[[nodiscard]] float         FlameLanceMaxDamage() const noexcept { return _flameLanceMaxDamage; }
		[[nodiscard]] float         FlameLanceImpactRadius() const noexcept { return _flameLanceImpactRadius; }
		[[nodiscard]] float         FlameLanceTrailInterval() const noexcept { return _flameLanceTrailInterval; }
		[[nodiscard]] std::uint32_t FlameLanceTrailCount() const noexcept { return _flameLanceTrailCount; }
		[[nodiscard]] float         FlameLanceConvectionLift() const noexcept { return _flameLanceConvectionLift; }
		[[nodiscard]] float         FlameLanceTurbulence() const noexcept { return _flameLanceTurbulence; }
		[[nodiscard]] float         FlameLanceSmokeChance() const noexcept { return _flameLanceSmokeChance; }
		[[nodiscard]] float         FlameLanceResidueMass() const noexcept { return _flameLanceResidueMass; }
		[[nodiscard]] float         FlameLanceCoreSpeed() const noexcept { return _flameLanceCoreSpeed; }
		[[nodiscard]] float         FlameLanceBodySpeed() const noexcept { return _flameLanceBodySpeed; }
		[[nodiscard]] float         FlameLanceInstabilityGain() const noexcept { return _flameLanceInstabilityGain; }
		[[nodiscard]] float         FlameLanceWorldEnergyScale() const noexcept { return _flameLanceWorldEnergyScale; }
		[[nodiscard]] float         FlameLanceDurability() const noexcept { return _flameLanceDurability; }
		[[nodiscard]] const std::string& FlameLancePayloadMaterial() const noexcept { return _flameLancePayloadMaterial; }
		[[nodiscard]] bool          FlameLanceHurtsCaster() const noexcept { return _flameLanceHurtsCaster; }
		[[nodiscard]] bool          FlameLanceSafeMode() const noexcept { return _flameLanceSafeMode; }
		[[nodiscard]] bool          FlameLanceTriggersOnFriendly() const noexcept { return _flameLanceTriggersOnFriendly; }
		[[nodiscard]] float         FlameLanceFriendlyDamage() const noexcept { return _flameLanceFriendlyDamage; }
		[[nodiscard]] float         FlameLanceCasterDamage() const noexcept { return _flameLanceCasterDamage; }
		[[nodiscard]] float         FlameLanceNeutralDamage() const noexcept { return _flameLanceNeutralDamage; }
		[[nodiscard]] float         FlameLanceFriendlyShove() const noexcept { return _flameLanceFriendlyShove; }
		[[nodiscard]] float         FlameLanceCasterShove() const noexcept { return _flameLanceCasterShove; }
		[[nodiscard]] float         FlameLanceNeutralShove() const noexcept { return _flameLanceNeutralShove; }
		[[nodiscard]] std::size_t   FlameLanceMaxLive() const noexcept { return _flameLanceMaxLive; }

		// FluxRuntime: MagicPlus / CustomRaceClassCreator ports. SFSE C++ gun
		// deliveries (bolt / field / beam / breath / bloom), not Papyrus.
		[[nodiscard]] bool                 FluxEnabled() const noexcept { return _fluxEnabled; }
		[[nodiscard]] float                FluxEnergyToDamage() const noexcept { return _fluxEnergyToDamage; }
		[[nodiscard]] float                FluxEnergyToShove() const noexcept { return _fluxEnergyToShove; }
		[[nodiscard]] float                FluxMaxDamage() const noexcept { return _fluxMaxDamage; }
		[[nodiscard]] std::size_t          FluxMaxLive() const noexcept { return _fluxMaxLive; }
		[[nodiscard]] const std::string&   FluxProfilesFile() const noexcept { return _fluxProfilesFile; }

		// MagiTechRuntime: OpenStarbound Magi-Tech spellshape mutations for
		// Starfield. Payload tag (not a delivery). ShotPatch from
		// MagiTechModifiers.json onto the live projectile instance.
		[[nodiscard]] const std::string&   MagitechModifiersFile() const noexcept { return _magitechModifiersFile; }
		// Magi-Tech lua: 15 mana × reagents, refuse below 20, 10 heat × reagents.
		// Same Essence / Overheat bars as the Conduit — not a second pool.
		[[nodiscard]] float                MagitechManaPerShot() const noexcept { return _magitechManaPerShot; }
		[[nodiscard]] float                MagitechMinEssence() const noexcept { return _magitechMinEssence; }
		[[nodiscard]] float                MagitechHeatPerShot() const noexcept { return _magitechHeatPerShot; }
		[[nodiscard]] float                MagitechMk2HeatMul() const noexcept { return _magitechMk2HeatMul; }
		[[nodiscard]] float                MagitechMk3HeatMul() const noexcept { return _magitechMk3HeatMul; }
		[[nodiscard]] float                MagitechFlamelordHeatMul() const noexcept { return _magitechFlamelordHeatMul; }

		// --- wave (beam, pulse, pull, push) ---
		//
		// A beam delivers power, so its damage is integrated over the tick
		// interval and comes out frame-rate independent. A pulse spreads one
		// budget over a growing shell, so its damage falls as 1/r^2 with no
		// falloff curve authored anywhere.
		[[nodiscard]] bool  WaveEnabled() const noexcept { return _waveEnabled; }
		[[nodiscard]] float WaveLaunchHeight() const noexcept { return _waveLaunchHeight; }
		[[nodiscard]] float WaveEnergyToDamage() const noexcept { return _waveEnergyToDamage; }
		[[nodiscard]] float WaveEnergyToShove() const noexcept { return _waveEnergyToShove; }
		[[nodiscard]] float WaveMaxDamage() const noexcept { return _waveMaxDamage; }
		[[nodiscard]] bool  WaveHurtsCaster() const noexcept { return _waveHurtsCaster; }
		[[nodiscard]] std::size_t WaveMaxLive() const noexcept { return _waveMaxLive; }

		[[nodiscard]] float WaveBeamPower() const noexcept { return _waveBeamPower; }
		[[nodiscard]] float WaveBeamLength() const noexcept { return _waveBeamLength; }
		[[nodiscard]] float WaveBeamRadius() const noexcept { return _waveBeamRadius; }
		[[nodiscard]] float WaveBeamDuration() const noexcept { return _waveBeamDuration; }
		[[nodiscard]] bool  WaveHoldToChannel() const noexcept { return _waveHoldToChannel; }
		[[nodiscard]] float WaveBeamMinDuration() const noexcept { return _waveBeamMinDuration; }
		[[nodiscard]] float WaveBeamReleaseGrace() const noexcept { return _waveBeamReleaseGrace; }
		[[nodiscard]] float WaveBeamTickInterval() const noexcept { return _waveBeamTickInterval; }
		// Essence burned per second while a beam is live. Zero means the
		// duration is the only limit. An empty reservoir snaps the beam.
		[[nodiscard]] float WaveBeamEssencePerSecond() const noexcept { return _waveBeamEssence; }
		// Impulse per second along a pull/push ray. Same units as a well's
		// fPull. Extra emitters stack linearly. Stop range is how close a
		// pull will reel before it lets go, so the caster is not a blender.
		[[nodiscard]] float WaveBeamPull() const noexcept { return _waveBeamPull; }
		[[nodiscard]] float WaveBeamPush() const noexcept { return _waveBeamPush; }
		[[nodiscard]] float WaveBeamStopRange() const noexcept { return _waveBeamStop; }

		[[nodiscard]] float WavePulseEnergy() const noexcept { return _wavePulseEnergy; }
		[[nodiscard]] float WavePulseSpeed() const noexcept { return _wavePulseSpeed; }
		[[nodiscard]] float WavePulseStartRadius() const noexcept { return _wavePulseStartRadius; }
		[[nodiscard]] float WavePulseMaxRadius() const noexcept { return _wavePulseMaxRadius; }

		// --- conductor stream (Tesla cascade) -----------------------------
		//
		// Hold-to-channel forked bolt + chain hops. Claim by keyword or the
		// Editor ID below (CK: Arc_Spell_ConductorStream).
		[[nodiscard]] bool          ConductorEnabled() const noexcept { return _conductorEnabled; }
		[[nodiscard]] bool          IsConductorStreamEditorID(std::string_view a_id) const noexcept;
		[[nodiscard]] const std::string& ConductorEditorID() const noexcept { return _conductorEditorID; }
		[[nodiscard]] float         ConductorLaunchHeight() const noexcept { return _conductorLaunchHeight; }
		[[nodiscard]] float         ConductorPower() const noexcept { return _conductorPower; }
		[[nodiscard]] float         ConductorLength() const noexcept { return _conductorLength; }
		[[nodiscard]] float         ConductorRadius() const noexcept { return _conductorRadius; }
		[[nodiscard]] float         ConductorEnergyToDamage() const noexcept { return _conductorEnergyToDamage; }
		[[nodiscard]] float         ConductorMaxDamage() const noexcept { return _conductorMaxDamage; }
		[[nodiscard]] bool          ConductorHurtsCaster() const noexcept { return _conductorHurtsCaster; }
		[[nodiscard]] std::size_t   ConductorMaxLive() const noexcept { return _conductorMaxLive; }
		[[nodiscard]] bool          ConductorHoldToChannel() const noexcept { return _conductorHoldToChannel; }
		[[nodiscard]] float         ConductorDuration() const noexcept { return _conductorDuration; }
		[[nodiscard]] float         ConductorMinDuration() const noexcept { return _conductorMinDuration; }
		[[nodiscard]] float         ConductorReleaseGrace() const noexcept { return _conductorReleaseGrace; }
		[[nodiscard]] float         ConductorTickInterval() const noexcept { return _conductorTickInterval; }
		[[nodiscard]] float         ConductorEssencePerSecond() const noexcept { return _conductorEssence; }
		[[nodiscard]] std::uint32_t ConductorMaxHops() const noexcept { return _conductorMaxHops; }
		[[nodiscard]] float         ConductorHopReach() const noexcept { return _conductorHopReach; }
		[[nodiscard]] float         ConductorHopDamage() const noexcept { return _conductorHopDamage; }
		[[nodiscard]] float         ConductorHopFalloff() const noexcept { return _conductorHopFalloff; }
		[[nodiscard]] std::uint32_t ConductorForkSegments() const noexcept { return _conductorForkSegments; }
		[[nodiscard]] float         ConductorEnergyToShove() const noexcept { return _conductorEnergyToShove; }
		[[nodiscard]] float         ConductorNovaThreshold() const noexcept { return _conductorNovaThreshold; }
		[[nodiscard]] float         ConductorNovaRadius() const noexcept { return _conductorNovaRadius; }
		[[nodiscard]] float         ConductorNovaDamage() const noexcept { return _conductorNovaDamage; }

		// --- arc path (shared Tesla solver) -------------------------------
		[[nodiscard]] std::uint32_t ArcPathSegments() const noexcept { return _arcPathSegments; }
		[[nodiscard]] float         ArcPathNoiseAmp() const noexcept { return _arcPathNoiseAmp; }
		[[nodiscard]] std::uint32_t ArcPathMaxBranches() const noexcept { return _arcPathMaxBranches; }
		[[nodiscard]] std::uint32_t ArcPathMaxArcsPerFrame() const noexcept { return _arcPathMaxArcsPerFrame; }
		[[nodiscard]] float         ArcPathAfterglow() const noexcept { return _arcPathAfterglow; }
		[[nodiscard]] float         ArcPathConductivityGate() const noexcept { return _arcPathConductivityGate; }
		[[nodiscard]] float         ArcPathLiquidReach() const noexcept { return _arcPathLiquidReach; }
		[[nodiscard]] float         ArcPathPoolShare() const noexcept { return _arcPathPoolShare; }
		[[nodiscard]] float         ArcPathPoolRadius() const noexcept { return _arcPathPoolRadius; }
		[[nodiscard]] float         ArcPathInstabilityNoise() const noexcept { return _arcPathInstabilityNoise; }
		[[nodiscard]] float         ArcPathInstabilityBranch() const noexcept { return _arcPathInstabilityBranch; }

		// --- voltspike (discrete electric bolt) ---------------------------
		//
		// Fast pierce bolt + chain hops on impact. Claim by keyword or Editor
		// ID (default Arc_Spell_Voltspike).
		[[nodiscard]] bool          VoltspikeEnabled() const noexcept { return _voltspikeEnabled; }
		[[nodiscard]] bool          IsVoltspikeEditorID(std::string_view a_id) const noexcept;
		[[nodiscard]] const std::string& VoltspikeEditorID() const noexcept { return _voltspikeEditorID; }
		[[nodiscard]] float         VoltspikeLaunchHeight() const noexcept { return _voltspikeLaunchHeight; }
		[[nodiscard]] float         VoltspikeMass() const noexcept { return _voltspikeMass; }
		[[nodiscard]] float         VoltspikeSpeed() const noexcept { return _voltspikeSpeed; }
		[[nodiscard]] float         VoltspikeRadius() const noexcept { return _voltspikeRadius; }
		[[nodiscard]] float         VoltspikeDrag() const noexcept { return _voltspikeDrag; }
		[[nodiscard]] float         VoltspikeEnergyToDamage() const noexcept { return _voltspikeEnergyToDamage; }
		[[nodiscard]] float         VoltspikeEnergyToShove() const noexcept { return _voltspikeEnergyToShove; }
		[[nodiscard]] float         VoltspikeMaxDamage() const noexcept { return _voltspikeMaxDamage; }
		[[nodiscard]] bool          VoltspikeHurtsCaster() const noexcept { return _voltspikeHurtsCaster; }
		[[nodiscard]] std::size_t   VoltspikeMaxLive() const noexcept { return _voltspikeMaxLive; }
		[[nodiscard]] std::uint32_t VoltspikePierces() const noexcept { return _voltspikePierces; }
		[[nodiscard]] float         VoltspikePierceSpeedMul() const noexcept { return _voltspikePierceSpeedMul; }
		[[nodiscard]] float         VoltspikeHitCooldown() const noexcept { return _voltspikeHitCooldown; }
		[[nodiscard]] std::uint32_t VoltspikeMaxHops() const noexcept { return _voltspikeMaxHops; }
		[[nodiscard]] float         VoltspikeHopReach() const noexcept { return _voltspikeHopReach; }
		[[nodiscard]] float         VoltspikeHopDamage() const noexcept { return _voltspikeHopDamage; }
		[[nodiscard]] float         VoltspikeHopFalloff() const noexcept { return _voltspikeHopFalloff; }

		// --- arcing bolt (forward arc cone, conserved charge) ---------------
		//
		// Distances in game units (70 / m); fArcBeta is per metre. Claim by
		// Arc_Behavior_ArcingBolt or Editor ID (default Arc_Spell_ArcingBolt).
		[[nodiscard]] bool          IsArcingBoltEditorID(std::string_view a_id) const noexcept;
		[[nodiscard]] const std::string& ArcingBoltEditorID() const noexcept { return _arcingBoltEditorID; }
		[[nodiscard]] const std::vector<std::string>& ArcingBoltInsulatedKeywords() const noexcept { return _arcingBoltInsulated; }
		[[nodiscard]] bool          ArcingBoltEnabled() const noexcept { return _arcingBoltEnabled; }
		[[nodiscard]] float         ArcingBoltLaunchHeight() const noexcept { return _arcingBoltLaunchHeight; }
		[[nodiscard]] float         ArcingBoltSpeed() const noexcept { return _arcingBoltSpeed; }
		[[nodiscard]] float         ArcingBoltRadius() const noexcept { return _arcingBoltRadius; }
		[[nodiscard]] float         ArcingBoltConeAngle() const noexcept { return _arcingBoltConeAngle; }
		[[nodiscard]] float         ArcingBoltConeRange() const noexcept { return _arcingBoltConeRange; }
		[[nodiscard]] float         ArcingBoltInitialQ() const noexcept { return _arcingBoltInitialQ; }
		[[nodiscard]] float         ArcingBoltCapacitance() const noexcept { return _arcingBoltCapacitance; }
		[[nodiscard]] float         ArcingBoltQcap() const noexcept { return _arcingBoltQcap; }
		[[nodiscard]] float         ArcingBoltTransferFraction() const noexcept { return _arcingBoltTransferFraction; }
		[[nodiscard]] float         ArcingBoltPostArcDrain() const noexcept { return _arcingBoltPostArcDrain; }
		[[nodiscard]] float         ArcingBoltBaseDamage() const noexcept { return _arcingBoltBaseDamage; }
		[[nodiscard]] float         ArcingBoltDamageAlpha() const noexcept { return _arcingBoltDamageAlpha; }
		[[nodiscard]] float         ArcingBoltDamageMul() const noexcept { return _arcingBoltDamageMul; }
		[[nodiscard]] float         ArcingBoltP0() const noexcept { return _arcingBoltP0; }
		[[nodiscard]] float         ArcingBoltBeta() const noexcept { return _arcingBoltBeta; }
		[[nodiscard]] float         ArcingBoltGamma() const noexcept { return _arcingBoltGamma; }
		[[nodiscard]] float         ArcingBoltVth() const noexcept { return _arcingBoltVth; }
		[[nodiscard]] float         ArcingBoltLeakRate() const noexcept { return _arcingBoltLeakRate; }
		[[nodiscard]] float         ArcingBoltMaxLifetime() const noexcept { return _arcingBoltMaxLifetime; }
		[[nodiscard]] float         ArcingBoltMinQ() const noexcept { return _arcingBoltMinQ; }
		[[nodiscard]] float         ArcingBoltHitCooldown() const noexcept { return _arcingBoltHitCooldown; }
		[[nodiscard]] float         ArcingBoltActorAcceptQ() const noexcept { return _arcingBoltActorAcceptQ; }
		[[nodiscard]] std::uint32_t ArcingBoltMaxArcsPerTick() const noexcept { return _arcingBoltMaxArcsPerTick; }
		[[nodiscard]] std::uint32_t ArcingBoltMaxArcsPerFrame() const noexcept { return _arcingBoltMaxArcsPerFrame; }
		[[nodiscard]] std::size_t   ArcingBoltMaxLive() const noexcept { return _arcingBoltMaxLive; }
		[[nodiscard]] bool          ArcingBoltHurtsCaster() const noexcept { return _arcingBoltHurtsCaster; }
		[[nodiscard]] float         ArcingBoltResidueShare() const noexcept { return _arcingBoltResidueShare; }
		[[nodiscard]] float         ArcingBoltResidueDecay() const noexcept { return _arcingBoltResidueDecay; }
		[[nodiscard]] float         ArcingBoltResidueLife() const noexcept { return _arcingBoltResidueLife; }
		[[nodiscard]] std::size_t   ArcingBoltMaxResidues() const noexcept { return _arcingBoltMaxResidues; }
		[[nodiscard]] float         ArcingBoltHarvestRadius() const noexcept { return _arcingBoltHarvestRadius; }
		[[nodiscard]] float         ArcingBoltHarvestRate() const noexcept { return _arcingBoltHarvestRate; }
		[[nodiscard]] float         ArcingBoltOverloadRadius() const noexcept { return _arcingBoltOverloadRadius; }
		[[nodiscard]] float         ArcingBoltOverloadMul() const noexcept { return _arcingBoltOverloadMul; }
		[[nodiscard]] float         ArcingBoltDeviceBurstQ() const noexcept { return _arcingBoltDeviceBurstQ; }
		[[nodiscard]] float         ArcingBoltDeviceEmMul() const noexcept { return _arcingBoltDeviceEmMul; }
		[[nodiscard]] float         ArcingBoltDeviceCooldown() const noexcept { return _arcingBoltDeviceCooldown; }
		[[nodiscard]] float         ArcingBoltLodDistance() const noexcept { return _arcingBoltLodDistance; }

		// --- abyssal horror deliveries ------------------------------------
		//
		// Eleven emitter modes that share one module: tentacles, maws, eyes,
		// crawling masses, blood webs, wraiths, mutation seeds, flesh-chains,
		// rifts, parasite swarms, and a vine-trail flytrap maw. Simulated the
		// same way as flail and field -- point masses, yanks, DEST bodies --
		// not Havok NP ropes.
		[[nodiscard]] bool        HorrorEnabled() const noexcept { return _horrorEnabled; }
		[[nodiscard]] std::size_t HorrorMaxLive() const noexcept { return _horrorMaxLive; }
		[[nodiscard]] float       HorrorDuration() const noexcept { return _horrorDuration; }
		[[nodiscard]] float       HorrorTickInterval() const noexcept { return _horrorTickInterval; }
		[[nodiscard]] float       HorrorLaunchHeight() const noexcept { return _horrorLaunchHeight; }
		[[nodiscard]] float       HorrorEnergyToDamage() const noexcept { return _horrorEnergyToDamage; }
		[[nodiscard]] float       HorrorEnergyToShove() const noexcept { return _horrorEnergyToShove; }
		[[nodiscard]] float       HorrorMaxDamage() const noexcept { return _horrorMaxDamage; }
		[[nodiscard]] bool        HorrorHurtsCaster() const noexcept { return _horrorHurtsCaster; }
		[[nodiscard]] float       HorrorEssencePerSecond() const noexcept { return _horrorEssence; }
		[[nodiscard]] float       HorrorDrainPerSecond() const noexcept { return _horrorDrain; }
		[[nodiscard]] float       HorrorTransferShare() const noexcept { return _horrorTransfer; }

		[[nodiscard]] std::uint32_t HorrorTendrilCount() const noexcept { return _horrorTendrilCount; }
		[[nodiscard]] float         HorrorTendrilLength() const noexcept { return _horrorTendrilLength; }
		[[nodiscard]] float         HorrorTendrilWrithe() const noexcept { return _horrorTendrilWrithe; }
		[[nodiscard]] float         HorrorTendrilSeek() const noexcept { return _horrorTendrilSeek; }
		[[nodiscard]] float         HorrorTendrilLatch() const noexcept { return _horrorTendrilLatch; }

		[[nodiscard]] float HorrorMawRadius() const noexcept { return _horrorMawRadius; }
		[[nodiscard]] float HorrorMawPull() const noexcept { return _horrorMawPull; }

		[[nodiscard]] float HorrorEyeSpeed() const noexcept { return _horrorEyeSpeed; }
		[[nodiscard]] float HorrorEyeBeamLength() const noexcept { return _horrorEyeBeamLength; }
		[[nodiscard]] float HorrorEyeBeamRadius() const noexcept { return _horrorEyeBeamRadius; }

		[[nodiscard]] float HorrorMassSpeed() const noexcept { return _horrorMassSpeed; }
		[[nodiscard]] float HorrorMassRadius() const noexcept { return _horrorMassRadius; }

		[[nodiscard]] float         HorrorWeaveRange() const noexcept { return _horrorWeaveRange; }
		[[nodiscard]] std::uint32_t HorrorWeaveThreads() const noexcept { return _horrorWeaveThreads; }

		[[nodiscard]] float HorrorWraithRadius() const noexcept { return _horrorWraithRadius; }
		[[nodiscard]] float HorrorWraithFlicker() const noexcept { return _horrorWraithFlicker; }
		[[nodiscard]] float HorrorWraithHop() const noexcept { return _horrorWraithHop; }

		[[nodiscard]] float         HorrorSeedSpeed() const noexcept { return _horrorSeedSpeed; }
		[[nodiscard]] float         HorrorSeedRange() const noexcept { return _horrorSeedRange; }
		[[nodiscard]] std::uint32_t HorrorSeedArms() const noexcept { return _horrorSeedArms; }

		[[nodiscard]] float HorrorFleshLength() const noexcept { return _horrorFleshLength; }
		[[nodiscard]] float HorrorFleshBite() const noexcept { return _horrorFleshBite; }

		[[nodiscard]] float HorrorRiftRadius() const noexcept { return _horrorRiftRadius; }
		[[nodiscard]] float HorrorRiftSpawnInterval() const noexcept { return _horrorRiftSpawn; }
		[[nodiscard]] float HorrorRiftSpawnLife() const noexcept { return _horrorRiftLife; }

		[[nodiscard]] std::uint32_t HorrorParasiteCount() const noexcept { return _horrorParasiteCount; }
		[[nodiscard]] float         HorrorParasiteSpeed() const noexcept { return _horrorParasiteSpeed; }

		// Vine-trail flytrap. Nodes along a ground spline snare and gas;
		// the far node is the maw. Charge, open, snap, then digest.
		[[nodiscard]] std::uint32_t HorrorFlytrapVines() const noexcept { return _horrorFlytrapVines; }
		[[nodiscard]] float         HorrorFlytrapTrail() const noexcept { return _horrorFlytrapTrail; }
		[[nodiscard]] float         HorrorFlytrapVineRadius() const noexcept { return _horrorFlytrapVineRadius; }
		[[nodiscard]] float         HorrorFlytrapCharge() const noexcept { return _horrorFlytrapCharge; }
		[[nodiscard]] float         HorrorFlytrapOpen() const noexcept { return _horrorFlytrapOpen; }
		[[nodiscard]] float         HorrorFlytrapSnap() const noexcept { return _horrorFlytrapSnap; }
		[[nodiscard]] float         HorrorFlytrapGasRadius() const noexcept { return _horrorFlytrapGasRadius; }
		[[nodiscard]] float         HorrorFlytrapBind() const noexcept { return _horrorFlytrapBind; }
		[[nodiscard]] float         HorrorFlytrapDigest() const noexcept { return _horrorFlytrapDigest; }

		// --- celestial angel constructs ------------------------------------
		[[nodiscard]] bool        AngelEnabled() const noexcept { return _angelEnabled; }
		[[nodiscard]] std::size_t AngelMaxLive() const noexcept { return _angelMaxLive; }
		[[nodiscard]] float       AngelDuration() const noexcept { return _angelDuration; }
		[[nodiscard]] float       AngelTickInterval() const noexcept { return _angelTickInterval; }
		[[nodiscard]] float       AngelLaunchHeight() const noexcept { return _angelLaunchHeight; }
		[[nodiscard]] float       AngelMass() const noexcept { return _angelMass; }
		[[nodiscard]] float       AngelEssencePerSecond() const noexcept { return _angelEssence; }
		[[nodiscard]] float       AngelSeekRange() const noexcept { return _angelSeekRange; }
		[[nodiscard]] float       AngelTurnRate() const noexcept { return _angelTurnRate; }
		[[nodiscard]] float       AngelSeraphSpeed() const noexcept { return _angelSeraphSpeed; }
		[[nodiscard]] float       AngelEnergyToDamage() const noexcept { return _angelEnergyToDamage; }
		[[nodiscard]] float       AngelEnergyToShove() const noexcept { return _angelEnergyToShove; }
		[[nodiscard]] float       AngelMaxDamage() const noexcept { return _angelMaxDamage; }
		[[nodiscard]] float       AngelBlastRadius() const noexcept { return _angelBlastRadius; }
		[[nodiscard]] bool        AngelHurtsCaster() const noexcept { return _angelHurtsCaster; }
		[[nodiscard]] float       AngelBeamLength() const noexcept { return _angelBeamLength; }
		[[nodiscard]] float       AngelBeamRadius() const noexcept { return _angelBeamRadius; }
		[[nodiscard]] float       AngelBeamBaseDamage() const noexcept { return _angelBeamBaseDamage; }
		[[nodiscard]] float       AngelBeamPotentialShare() const noexcept { return _angelBeamPotentialShare; }
		[[nodiscard]] float       AngelDiveCooldown() const noexcept { return _angelDiveCooldown; }
		[[nodiscard]] float       AngelDiveRange() const noexcept { return _angelDiveRange; }
		[[nodiscard]] float       AngelDiveSpeed() const noexcept { return _angelDiveSpeed; }
		[[nodiscard]] float       AngelDiveRadius() const noexcept { return _angelDiveRadius; }
		[[nodiscard]] float       AngelDiveShove() const noexcept { return _angelDiveShove; }
		[[nodiscard]] float       AngelDivePotentialShare() const noexcept { return _angelDivePotentialShare; }
		[[nodiscard]] float       AngelDiveDurabilityDrain() const noexcept { return _angelDiveDurabilityDrain; }
		[[nodiscard]] float       AngelShardRange() const noexcept { return _angelShardRange; }
		[[nodiscard]] float       AngelShardPotentialShare() const noexcept { return _angelShardPotentialShare; }
		[[nodiscard]] std::uint32_t AngelShardCount() const noexcept { return _angelShardCount; }
		[[nodiscard]] float       AngelChainRange() const noexcept { return _angelChainRange; }
		[[nodiscard]] std::uint32_t AngelChainCount() const noexcept { return _angelChainCount; }
		[[nodiscard]] float       AngelChainTension() const noexcept { return _angelChainTension; }
		[[nodiscard]] float       AngelChainPotentialGain() const noexcept { return _angelChainPotentialGain; }
		[[nodiscard]] float       AngelChainDamage() const noexcept { return _angelChainDamage; }
		[[nodiscard]] float       AngelSanctifyDuration() const noexcept { return _angelSanctifyDuration; }
		[[nodiscard]] float       AngelSanctifyRadius() const noexcept { return _angelSanctifyRadius; }
		[[nodiscard]] float       AngelSanctifyTick() const noexcept { return _angelSanctifyTick; }
		[[nodiscard]] float       AngelSanctifyDamage() const noexcept { return _angelSanctifyDamage; }
		[[nodiscard]] float       AngelSanctifyHeal() const noexcept { return _angelSanctifyHeal; }
		[[nodiscard]] float       AngelSanctifyDurabilityDrain() const noexcept { return _angelSanctifyDurabilityDrain; }
		[[nodiscard]] float       AngelCherubOrbit() const noexcept { return _angelCherubOrbit; }
		[[nodiscard]] float       AngelCherubOrbitRate() const noexcept { return _angelCherubOrbitRate; }
		[[nodiscard]] float       AngelCherubDurabilityMult() const noexcept { return _angelCherubDurabilityMult; }
		[[nodiscard]] std::uint32_t AngelWheelCount() const noexcept { return _angelWheelCount; }
		[[nodiscard]] float       AngelWheelOrbit() const noexcept { return _angelWheelOrbit; }
		[[nodiscard]] float       AngelWheelOrbitRate() const noexcept { return _angelWheelOrbitRate; }
		[[nodiscard]] float       AngelWheelSeek() const noexcept { return _angelWheelSeek; }
		[[nodiscard]] float       AngelWheelSeekSpeed() const noexcept { return _angelWheelSeekSpeed; }
		[[nodiscard]] float       AngelWheelCrushRadius() const noexcept { return _angelWheelCrushRadius; }
		[[nodiscard]] float       AngelWheelDamage() const noexcept { return _angelWheelDamage; }
		[[nodiscard]] float       AngelWheelPotentialGain() const noexcept { return _angelWheelPotentialGain; }
		[[nodiscard]] float       AngelWheelShieldRadius() const noexcept { return _angelWheelShieldRadius; }
		[[nodiscard]] float       AngelWheelShieldPush() const noexcept { return _angelWheelShieldPush; }
		[[nodiscard]] float       AngelOphanimDurabilityMult() const noexcept { return _angelOphanimDurabilityMult; }
		[[nodiscard]] float       AngelWrathThreshold() const noexcept { return _angelWrathThreshold; }
		[[nodiscard]] float       AngelWrathEssenceShare() const noexcept { return _angelWrathEssenceShare; }

		// --- chaos ball swarm ---------------------------------------------
		[[nodiscard]] bool          ChaosBallEnabled() const noexcept { return _chaosBallEnabled; }
		[[nodiscard]] std::uint32_t ChaosBallPerEmitter() const noexcept { return _chaosBallPerEmitter; }
		[[nodiscard]] std::size_t   ChaosBallMaxLive() const noexcept { return _chaosBallMaxLive; }
		[[nodiscard]] float         ChaosBallMass() const noexcept { return _chaosBallMass; }
		[[nodiscard]] float         ChaosBallSpeed() const noexcept { return _chaosBallSpeed; }
		[[nodiscard]] float         ChaosBallRadius() const noexcept { return _chaosBallRadius; }
		[[nodiscard]] float         ChaosBallLifetime() const noexcept { return _chaosBallLifetime; }
		[[nodiscard]] float         ChaosBallLaunchHeight() const noexcept { return _chaosBallLaunchHeight; }
		[[nodiscard]] float         ChaosBallConeSpread() const noexcept { return _chaosBallConeSpread; }
		[[nodiscard]] float         ChaosBallDrag() const noexcept { return _chaosBallDrag; }
		[[nodiscard]] float         ChaosBallRestitution() const noexcept { return _chaosBallRestitution; }
		[[nodiscard]] std::uint32_t ChaosBallRicochets() const noexcept { return _chaosBallRicochets; }
		[[nodiscard]] float         ChaosBallEnergyToDamage() const noexcept { return _chaosBallEnergyToDamage; }
		[[nodiscard]] float         ChaosBallEnergyToShove() const noexcept { return _chaosBallEnergyToShove; }
		[[nodiscard]] float         ChaosBallMaxDamage() const noexcept { return _chaosBallMaxDamage; }
		[[nodiscard]] float         ChaosBallKnockdownImpulse() const noexcept { return _chaosBallKnockdownImpulse; }
		[[nodiscard]] float         ChaosBallHitCooldown() const noexcept { return _chaosBallHitCooldown; }
		[[nodiscard]] float         ChaosBallImpactStress() const noexcept { return _chaosBallImpactStress; }
		[[nodiscard]] float         ChaosBallBreakArcaneShare() const noexcept { return _chaosBallBreakArcaneShare; }
		[[nodiscard]] float         ChaosBallBounceRange() const noexcept { return _chaosBallBounceRange; }
		[[nodiscard]] float         ChaosBallHomingTurn() const noexcept { return _chaosBallHomingTurn; }
		[[nodiscard]] float         ChaosBallHomingRange() const noexcept { return _chaosBallHomingRange; }
		[[nodiscard]] bool          ChaosBallHurtsCaster() const noexcept { return _chaosBallHurtsCaster; }
		[[nodiscard]] bool          ChaosBallShatterOnFriendly() const noexcept { return _chaosBallShatterOnFriendly; }
		[[nodiscard]] bool          ChaosBallTriggersOnFriendly() const noexcept { return _chaosBallTriggersOnFriendly; }
		[[nodiscard]] float         ChaosBallFriendlyDamage() const noexcept { return _chaosBallFriendlyDamage; }
		[[nodiscard]] float         ChaosBallCasterDamage() const noexcept { return _chaosBallCasterDamage; }
		[[nodiscard]] float         ChaosBallNeutralDamage() const noexcept { return _chaosBallNeutralDamage; }
		[[nodiscard]] float         ChaosBallFriendlyShove() const noexcept { return _chaosBallFriendlyShove; }
		[[nodiscard]] float         ChaosBallCasterShove() const noexcept { return _chaosBallCasterShove; }
		[[nodiscard]] float         ChaosBallNeutralShove() const noexcept { return _chaosBallNeutralShove; }

		// --- ball lightning ------------------------------------------------
		//
		// One drifting plasma sphere per cast. Extra emitters fatten mass,
		// charge, and arc reach; they do not spawn a swarm.
		[[nodiscard]] bool          LightningEnabled() const noexcept { return _lightningEnabled; }
		[[nodiscard]] std::size_t   LightningMaxLive() const noexcept { return _lightningMaxLive; }
		[[nodiscard]] float         LightningMass() const noexcept { return _lightningMass; }
		[[nodiscard]] float         LightningDriftSpeed() const noexcept { return _lightningDriftSpeed; }
		[[nodiscard]] float         LightningStaticSpeed() const noexcept { return _lightningStaticSpeed; }
		[[nodiscard]] float         LightningKineticSpeed() const noexcept { return _lightningKineticSpeed; }
		[[nodiscard]] float         LightningRadius() const noexcept { return _lightningRadius; }
		[[nodiscard]] float         LightningLifetime() const noexcept { return _lightningLifetime; }
		[[nodiscard]] float         LightningLaunchHeight() const noexcept { return _lightningLaunchHeight; }
		[[nodiscard]] float         LightningDrag() const noexcept { return _lightningDrag; }
		[[nodiscard]] float         LightningStaticDrag() const noexcept { return _lightningStaticDrag; }
		[[nodiscard]] float         LightningRestitution() const noexcept { return _lightningRestitution; }
		[[nodiscard]] std::uint32_t LightningRicochets() const noexcept { return _lightningRicochets; }
		[[nodiscard]] float         LightningWanderRate() const noexcept { return _lightningWanderRate; }
		[[nodiscard]] float         LightningWanderAmp() const noexcept { return _lightningWanderAmp; }
		[[nodiscard]] float         LightningDriftTurn() const noexcept { return _lightningDriftTurn; }
		[[nodiscard]] float         LightningBobRate() const noexcept { return _lightningBobRate; }
		[[nodiscard]] float         LightningBobAmp() const noexcept { return _lightningBobAmp; }
		[[nodiscard]] float         LightningBaseCharge() const noexcept { return _lightningBaseCharge; }
		[[nodiscard]] float         LightningChargeCap() const noexcept { return _lightningChargeCap; }
		[[nodiscard]] float         LightningStability() const noexcept { return _lightningStability; }
		[[nodiscard]] float         LightningMotionCharge() const noexcept { return _lightningMotionCharge; }
		[[nodiscard]] float         LightningConductorCharge() const noexcept { return _lightningConductorCharge; }
		[[nodiscard]] float         LightningArcRange() const noexcept { return _lightningArcRange; }
		[[nodiscard]] float         LightningArcCooldown() const noexcept { return _lightningArcCooldown; }
		[[nodiscard]] float         LightningArcDamage() const noexcept { return _lightningArcDamage; }
		[[nodiscard]] float         LightningArcTransfer() const noexcept { return _lightningArcTransfer; }
		[[nodiscard]] float         LightningArcStress() const noexcept { return _lightningArcStress; }
		[[nodiscard]] float         LightningEnergyToDamage() const noexcept { return _lightningEnergyToDamage; }
		[[nodiscard]] float         LightningChargeToDamage() const noexcept { return _lightningChargeToDamage; }
		[[nodiscard]] float         LightningEnergyToShove() const noexcept { return _lightningEnergyToShove; }
		[[nodiscard]] float         LightningMaxDamage() const noexcept { return _lightningMaxDamage; }
		[[nodiscard]] float         LightningKnockdownImpulse() const noexcept { return _lightningKnockdownImpulse; }
		[[nodiscard]] float         LightningHitCooldown() const noexcept { return _lightningHitCooldown; }
		[[nodiscard]] float         LightningImpactStress() const noexcept { return _lightningImpactStress; }
		[[nodiscard]] float         LightningImpactChargeShare() const noexcept { return _lightningImpactChargeShare; }
		[[nodiscard]] float         LightningBreakArcaneShare() const noexcept { return _lightningBreakArcaneShare; }
		[[nodiscard]] float         LightningSustainEssence() const noexcept { return _lightningSustainEssence; }
		[[nodiscard]] float         LightningSustainCharge() const noexcept { return _lightningSustainCharge; }
		[[nodiscard]] float         LightningPullRange() const noexcept { return _lightningPullRange; }
		[[nodiscard]] float         LightningPullForce() const noexcept { return _lightningPullForce; }
		[[nodiscard]] float         LightningPullPotential() const noexcept { return _lightningPullPotential; }
		[[nodiscard]] float         LightningOrbitRadius() const noexcept { return _lightningOrbitRadius; }
		[[nodiscard]] float         LightningOrbitRate() const noexcept { return _lightningOrbitRate; }
		[[nodiscard]] float         LightningEmpTime() const noexcept { return _lightningEmpTime; }
		[[nodiscard]] float         LightningEmpRadius() const noexcept { return _lightningEmpRadius; }
		[[nodiscard]] float         LightningEmpDurability() const noexcept { return _lightningEmpDurability; }
		[[nodiscard]] float         LightningOverloadRadius() const noexcept { return _lightningOverloadRadius; }
		[[nodiscard]] float         LightningShatterRadius() const noexcept { return _lightningShatterRadius; }
		[[nodiscard]] float         LightningShatterShare() const noexcept { return _lightningShatterShare; }
		[[nodiscard]] float         LightningLingeringField() const noexcept { return _lightningLingeringField; }
		[[nodiscard]] float         LightningChainShare() const noexcept { return _lightningChainShare; }
		[[nodiscard]] bool          LightningHurtsCaster() const noexcept { return _lightningHurtsCaster; }
		[[nodiscard]] bool          LightningArcsOnFriendly() const noexcept { return _lightningArcsOnFriendly; }
		[[nodiscard]] bool          LightningTriggersOnFriendly() const noexcept { return _lightningTriggersOnFriendly; }
		[[nodiscard]] float         LightningFriendlyDamage() const noexcept { return _lightningFriendlyDamage; }
		[[nodiscard]] float         LightningCasterDamage() const noexcept { return _lightningCasterDamage; }
		[[nodiscard]] float         LightningNeutralDamage() const noexcept { return _lightningNeutralDamage; }
		[[nodiscard]] float         LightningFriendlyShove() const noexcept { return _lightningFriendlyShove; }
		[[nodiscard]] float         LightningCasterShove() const noexcept { return _lightningCasterShove; }
		[[nodiscard]] float         LightningNeutralShove() const noexcept { return _lightningNeutralShove; }

		// --- mini meteorite ------------------------------------------------
		//
		// Its own base spell. A volley of molten point masses with gravity.
		// Extra emitters multiply count. Hailstorm / Iron Shot / Molten Rain /
		// Seeker Cores / Cluster Seed are grid rescales, not extra SPELs.
		[[nodiscard]] bool          MeteorEnabled() const noexcept { return _meteorEnabled; }
		[[nodiscard]] std::uint32_t MeteorPerEmitter() const noexcept { return _meteorPerEmitter; }
		[[nodiscard]] std::size_t   MeteorMaxLive() const noexcept { return _meteorMaxLive; }
		[[nodiscard]] float         MeteorMass() const noexcept { return _meteorMass; }
		[[nodiscard]] float         MeteorSpeed() const noexcept { return _meteorSpeed; }
		[[nodiscard]] float         MeteorRadius() const noexcept { return _meteorRadius; }
		[[nodiscard]] float         MeteorLifetime() const noexcept { return _meteorLifetime; }
		[[nodiscard]] float         MeteorLaunchHeight() const noexcept { return _meteorLaunchHeight; }
		[[nodiscard]] float         MeteorConeSpread() const noexcept { return _meteorConeSpread; }
		[[nodiscard]] float         MeteorDrag() const noexcept { return _meteorDrag; }
		[[nodiscard]] float         MeteorGravity() const noexcept { return _meteorGravity; }
		[[nodiscard]] float         MeteorGroundDrop() const noexcept { return _meteorGroundDrop; }
		[[nodiscard]] float         MeteorRestitution() const noexcept { return _meteorRestitution; }
		[[nodiscard]] std::uint32_t MeteorRicochets() const noexcept { return _meteorRicochets; }
		[[nodiscard]] float         MeteorEnergyToDamage() const noexcept { return _meteorEnergyToDamage; }
		[[nodiscard]] float         MeteorThermalDamage() const noexcept { return _meteorThermal; }
		[[nodiscard]] float         MeteorEnergyToShove() const noexcept { return _meteorEnergyToShove; }
		[[nodiscard]] float         MeteorMaxDamage() const noexcept { return _meteorMaxDamage; }
		[[nodiscard]] float         MeteorKnockdownImpulse() const noexcept { return _meteorKnockdownImpulse; }
		[[nodiscard]] float         MeteorHitCooldown() const noexcept { return _meteorHitCooldown; }
		[[nodiscard]] float         MeteorImpactStress() const noexcept { return _meteorImpactStress; }
		[[nodiscard]] float         MeteorBreakArcaneShare() const noexcept { return _meteorBreakArcaneShare; }
		[[nodiscard]] std::uint32_t MeteorShards() const noexcept { return _meteorShards; }
		[[nodiscard]] float         MeteorShardShare() const noexcept { return _meteorShardShare; }
		[[nodiscard]] float         MeteorShardSpeed() const noexcept { return _meteorShardSpeed; }
		[[nodiscard]] float         MeteorCraterDuration() const noexcept { return _meteorCraterDuration; }
		[[nodiscard]] float         MeteorEntropyThreshold() const noexcept { return _meteorEntropyThreshold; }
		[[nodiscard]] float         MeteorRicochetBonus() const noexcept { return _meteorRicochetBonus; }
		[[nodiscard]] float         MeteorPullRange() const noexcept { return _meteorPullRange; }
		[[nodiscard]] float         MeteorPullForce() const noexcept { return _meteorPullForce; }
		[[nodiscard]] float         MeteorPullMassGain() const noexcept { return _meteorPullMassGain; }
		[[nodiscard]] std::uint32_t MeteorPullDensity() const noexcept { return _meteorPullDensity; }
		[[nodiscard]] float         MeteorSustainEssence() const noexcept { return _meteorSustainEssence; }
		[[nodiscard]] float         MeteorOverheatMult() const noexcept { return _meteorOverheatMult; }
		[[nodiscard]] float         MeteorHomingTurn() const noexcept { return _meteorHomingTurn; }
		[[nodiscard]] float         MeteorSeekerTurn() const noexcept { return _meteorSeekerTurn; }
		[[nodiscard]] float         MeteorHomingRange() const noexcept { return _meteorHomingRange; }
		[[nodiscard]] float         MeteorRainHeight() const noexcept { return _meteorRainHeight; }
		[[nodiscard]] float         MeteorHailCountMult() const noexcept { return _meteorHailCountMult; }
		[[nodiscard]] float         MeteorHailMassMult() const noexcept { return _meteorHailMassMult; }
		[[nodiscard]] float         MeteorHailSpeedMult() const noexcept { return _meteorHailSpeedMult; }
		[[nodiscard]] float         MeteorHailKnockdownMult() const noexcept { return _meteorHailKnockdownMult; }
		[[nodiscard]] float         MeteorHailDurabilityMult() const noexcept { return _meteorHailDurabilityMult; }
		[[nodiscard]] float         MeteorIronCountMult() const noexcept { return _meteorIronCountMult; }
		[[nodiscard]] float         MeteorIronMassMult() const noexcept { return _meteorIronMassMult; }
		[[nodiscard]] float         MeteorIronSpeedMult() const noexcept { return _meteorIronSpeedMult; }
		[[nodiscard]] float         MeteorIronShardMult() const noexcept { return _meteorIronShardMult; }
		[[nodiscard]] float         MeteorIronShoveMult() const noexcept { return _meteorIronShoveMult; }
		[[nodiscard]] float         MeteorRainSpreadMult() const noexcept { return _meteorRainSpreadMult; }
		[[nodiscard]] float         MeteorRainCraterMult() const noexcept { return _meteorRainCraterMult; }
		[[nodiscard]] float         MeteorSeekerSpreadMult() const noexcept { return _meteorSeekerSpreadMult; }
		[[nodiscard]] bool          MeteorHurtsCaster() const noexcept { return _meteorHurtsCaster; }
		[[nodiscard]] bool          MeteorShatterOnFriendly() const noexcept { return _meteorShatterOnFriendly; }
		[[nodiscard]] bool          MeteorTriggersOnFriendly() const noexcept { return _meteorTriggersOnFriendly; }
		[[nodiscard]] float         MeteorFriendlyDamage() const noexcept { return _meteorFriendlyDamage; }
		[[nodiscard]] float         MeteorCasterDamage() const noexcept { return _meteorCasterDamage; }
		[[nodiscard]] float         MeteorNeutralDamage() const noexcept { return _meteorNeutralDamage; }
		[[nodiscard]] float         MeteorFriendlyShove() const noexcept { return _meteorFriendlyShove; }
		[[nodiscard]] float         MeteorCasterShove() const noexcept { return _meteorCasterShove; }
		[[nodiscard]] float         MeteorNeutralShove() const noexcept { return _meteorNeutralShove; }

		// --- magma orb -----------------------------------------------------
		//
		// Its own base spell. One pressurized volcanic-glass sphere. Extra
		// emitters fatten mass / heat / lava pool (sqrt). DEST intact /
		// cracked / rupture. Bounce / Cluster / Field are flavors, not SPELs.
		[[nodiscard]] bool          MagmaEnabled() const noexcept { return _magmaEnabled; }
		[[nodiscard]] std::size_t   MagmaMaxLive() const noexcept { return _magmaMaxLive; }
		[[nodiscard]] float         MagmaMass() const noexcept { return _magmaMass; }
		[[nodiscard]] float         MagmaSpeed() const noexcept { return _magmaSpeed; }
		[[nodiscard]] float         MagmaRadius() const noexcept { return _magmaRadius; }
		[[nodiscard]] float         MagmaLifetime() const noexcept { return _magmaLifetime; }
		[[nodiscard]] float         MagmaLaunchHeight() const noexcept { return _magmaLaunchHeight; }
		[[nodiscard]] float         MagmaDrag() const noexcept { return _magmaDrag; }
		[[nodiscard]] float         MagmaGravity() const noexcept { return _magmaGravity; }
		[[nodiscard]] float         MagmaGroundDrop() const noexcept { return _magmaGroundDrop; }
		[[nodiscard]] float         MagmaHeatFieldRadius() const noexcept { return _magmaHeatFieldRadius; }
		[[nodiscard]] float         MagmaHeatDOT() const noexcept { return _magmaHeatDOT; }
		[[nodiscard]] float         MagmaHeatCrackedMul() const noexcept { return _magmaHeatCrackedMul; }
		[[nodiscard]] float         MagmaCrackSpeedMul() const noexcept { return _magmaCrackSpeedMul; }
		[[nodiscard]] float         MagmaPressureRate() const noexcept { return _magmaPressureRate; }
		[[nodiscard]] float         MagmaDurability() const noexcept { return _magmaDurability; }
		[[nodiscard]] float         MagmaCrackFraction() const noexcept { return _magmaCrackFraction; }
		[[nodiscard]] float         MagmaRuptureFraction() const noexcept { return _magmaRuptureFraction; }
		[[nodiscard]] float         MagmaImpactStress() const noexcept { return _magmaImpactStress; }
		[[nodiscard]] float         MagmaEnergyToDamage() const noexcept { return _magmaEnergyToDamage; }
		[[nodiscard]] float         MagmaEnergyToShove() const noexcept { return _magmaEnergyToShove; }
		[[nodiscard]] float         MagmaMaxDamage() const noexcept { return _magmaMaxDamage; }
		[[nodiscard]] float         MagmaKnockdownImpulse() const noexcept { return _magmaKnockdownImpulse; }
		[[nodiscard]] float         MagmaHitCooldown() const noexcept { return _magmaHitCooldown; }
		[[nodiscard]] float         MagmaBreakArcaneShare() const noexcept { return _magmaBreakArcaneShare; }
		[[nodiscard]] std::uint32_t MagmaSlag() const noexcept { return _magmaSlag; }
		[[nodiscard]] float         MagmaSlagShare() const noexcept { return _magmaSlagShare; }
		[[nodiscard]] float         MagmaSlagSpeed() const noexcept { return _magmaSlagSpeed; }
		[[nodiscard]] float         MagmaLavaDuration() const noexcept { return _magmaLavaDuration; }
		[[nodiscard]] float         MagmaNovaRadius() const noexcept { return _magmaNovaRadius; }
		[[nodiscard]] float         MagmaNovaDamageScale() const noexcept { return _magmaNovaDamageScale; }
		[[nodiscard]] float         MagmaInstability() const noexcept { return _magmaInstability; }
		[[nodiscard]] float         MagmaBasaltMassMul() const noexcept { return _magmaBasaltMassMul; }
		[[nodiscard]] float         MagmaBasaltDOTMul() const noexcept { return _magmaBasaltDOTMul; }
		[[nodiscard]] float         MagmaPyroSlagMul() const noexcept { return _magmaPyroSlagMul; }
		[[nodiscard]] float         MagmaPyroNovaMul() const noexcept { return _magmaPyroNovaMul; }
		[[nodiscard]] float         MagmaSulfurDOTMul() const noexcept { return _magmaSulfurDOTMul; }
		[[nodiscard]] float         MagmaVolcanicHeatMul() const noexcept { return _magmaVolcanicHeatMul; }
		[[nodiscard]] float         MagmaVolcanicPoolMul() const noexcept { return _magmaVolcanicPoolMul; }
		[[nodiscard]] bool          MagmaHurtsCaster() const noexcept { return _magmaHurtsCaster; }
		[[nodiscard]] bool          MagmaTriggersOnFriendly() const noexcept { return _magmaTriggersOnFriendly; }
		[[nodiscard]] bool          MagmaSlagHitsFriendly() const noexcept { return _magmaSlagHitsFriendly; }
		[[nodiscard]] float         MagmaFriendlyDamage() const noexcept { return _magmaFriendlyDamage; }
		[[nodiscard]] float         MagmaFriendlyLava() const noexcept { return _magmaFriendlyLava; }
		[[nodiscard]] float         MagmaCasterDamage() const noexcept { return _magmaCasterDamage; }
		[[nodiscard]] float         MagmaNeutralDamage() const noexcept { return _magmaNeutralDamage; }
		[[nodiscard]] float         MagmaFriendlyShove() const noexcept { return _magmaFriendlyShove; }
		[[nodiscard]] float         MagmaCasterShove() const noexcept { return _magmaCasterShove; }
		[[nodiscard]] float         MagmaNeutralShove() const noexcept { return _magmaNeutralShove; }
		[[nodiscard]] float         MagmaIntactScale() const noexcept { return _magmaIntactScale; }
		[[nodiscard]] float         MagmaCrackedScale() const noexcept { return _magmaCrackedScale; }
		[[nodiscard]] float         MagmaRuptureScale() const noexcept { return _magmaRuptureScale; }
		[[nodiscard]] float         MagmaShellHeat() const noexcept { return _magmaShellHeat; }
		[[nodiscard]] float         MagmaCoreFill() const noexcept { return _magmaCoreFill; }

		// --- electric orb (spell trigger) ----------------------------------
		//
		// Hanging capacitor, not Lightning Orb. Root tap no-ops. Unique mesh
		// fx_electricorb / proj_electricorb and electricorb_*.wav.
		// ChargeCapacity is ChargeUnits (10–200). ArcRange is engine units
		// (~70u = 1m; 840 ~ 12m). Extra emitters fatten capacity / reach.
		[[nodiscard]] bool          ElectricEnabled() const noexcept { return _electricEnabled; }
		[[nodiscard]] std::size_t   ElectricMaxLive() const noexcept { return _electricMaxLive; }
		[[nodiscard]] float         ElectricMass() const noexcept { return _electricMass; }
		[[nodiscard]] float         ElectricSpeed() const noexcept { return _electricSpeed; }
		[[nodiscard]] float         ElectricRadius() const noexcept { return _electricRadius; }
		[[nodiscard]] float         ElectricLifetime() const noexcept { return _electricLifetime; }
		[[nodiscard]] float         ElectricLaunchHeight() const noexcept { return _electricLaunchHeight; }
		[[nodiscard]] float         ElectricChargeCapacity() const noexcept { return _electricChargeCapacity; }
		[[nodiscard]] float         ElectricLeakRate() const noexcept { return _electricLeakRate; }
		[[nodiscard]] float         ElectricArcRange() const noexcept { return _electricArcRange; }
		[[nodiscard]] float         ElectricArcDamage() const noexcept { return _electricArcDamage; }
		[[nodiscard]] float         ElectricArcTransfer() const noexcept { return _electricArcTransfer; }
		[[nodiscard]] float         ElectricArcCooldown() const noexcept { return _electricArcCooldown; }
		[[nodiscard]] std::uint32_t ElectricChainCount() const noexcept { return _electricChainCount; }
		[[nodiscard]] float         ElectricChainShare() const noexcept { return _electricChainShare; }
		[[nodiscard]] float         ElectricPulsePeriod() const noexcept { return _electricPulsePeriod; }
		[[nodiscard]] float         ElectricNovaRadius() const noexcept { return _electricNovaRadius; }
		[[nodiscard]] float         ElectricEmpRadius() const noexcept { return _electricEmpRadius; }
		[[nodiscard]] float         ElectricEmpTime() const noexcept { return _electricEmpTime; }
		[[nodiscard]] float         ElectricInstabilityGain() const noexcept { return _electricInstabilityGain; }
		[[nodiscard]] float         ElectricMaxDamage() const noexcept { return _electricMaxDamage; }
		[[nodiscard]] float         ElectricHitCooldown() const noexcept { return _electricHitCooldown; }
		// Body / fragment contact: ½mv² * this + charged-shell electric.
		// Does not spend ChargeUnits — Arc / Nova / Pulse / Chain / EMP are separate.
		[[nodiscard]] float         ElectricEnergyToDamage() const noexcept { return _electricEnergyToDamage; }
		[[nodiscard]] float         ElectricEnergyToShove() const noexcept { return _electricEnergyToShove; }
		[[nodiscard]] float         ElectricContactElectric() const noexcept { return _electricContactElectric; }
		[[nodiscard]] float         ElectricImpactStress() const noexcept { return _electricImpactStress; }
		// MULTI_MESH plate peel on tracked Arc_Hazd_ElectricOrb (Shell_*/ArcPoint_*).
		[[nodiscard]] bool          ElectricTrackMesh() const noexcept { return _electricTrackMesh; }
		[[nodiscard]] std::uint32_t ElectricShellCount() const noexcept { return _electricShellCount; }
		[[nodiscard]] std::uint32_t ElectricArcCount() const noexcept { return _electricArcCount; }
		[[nodiscard]] std::uint32_t ElectricFragments() const noexcept { return _electricFragments; }
		[[nodiscard]] float         ElectricFragmentShare() const noexcept { return _electricFragmentShare; }
		[[nodiscard]] float         ElectricFragmentSpeed() const noexcept { return _electricFragmentSpeed; }
		[[nodiscard]] float         ElectricFragmentLife() const noexcept { return _electricFragmentLife; }
		[[nodiscard]] bool          ElectricFragmentHitsFriendly() const noexcept { return _electricFragmentHitsFriendly; }
		[[nodiscard]] float         ElectricBreakArcaneShare() const noexcept { return _electricBreakArcaneShare; }
		[[nodiscard]] float         ElectricLingeringField() const noexcept { return _electricLingeringField; }
		[[nodiscard]] bool          ElectricHurtsCaster() const noexcept { return _electricHurtsCaster; }
		[[nodiscard]] bool          ElectricArcsOnFriendly() const noexcept { return _electricArcsOnFriendly; }
		[[nodiscard]] float         ElectricFriendlyDamage() const noexcept { return _electricFriendlyDamage; }
		[[nodiscard]] float         ElectricCasterDamage() const noexcept { return _electricCasterDamage; }
		[[nodiscard]] float         ElectricNeutralDamage() const noexcept { return _electricNeutralDamage; }

		// --- mini twister (spell trigger) ----------------------------------
		//
		// Micro-vortex. Root tap no-ops. fRadius / fLift / fPull are metres.
		// fSpinRate is revolutions/sec.
		// fTurbulence is a 0–0.15 fraction of the main force (chaotic kick).
		// Extra emitters fatten radius and shear (sqrt). VerticalCyclone is
		// live; other patterns apply multipliers on the same physics.
		[[nodiscard]] bool          MiniTwisterEnabled() const noexcept { return _miniTwisterEnabled; }
		[[nodiscard]] std::size_t   MiniTwisterMaxLive() const noexcept { return _miniTwisterMaxLive; }
		[[nodiscard]] float         MiniTwisterRadius() const noexcept { return _miniTwisterRadius; }
		[[nodiscard]] float         MiniTwisterSpinRate() const noexcept { return _miniTwisterSpinRate; }
		[[nodiscard]] float         MiniTwisterLift() const noexcept { return _miniTwisterLift; }
		[[nodiscard]] float         MiniTwisterPull() const noexcept { return _miniTwisterPull; }
		[[nodiscard]] float         MiniTwisterShearDps() const noexcept { return _miniTwisterShearDps; }
		[[nodiscard]] float         MiniTwisterTime() const noexcept { return _miniTwisterTime; }
		[[nodiscard]] float         MiniTwisterScatterImpulse() const noexcept { return _miniTwisterScatterImpulse; }
		[[nodiscard]] float         MiniTwisterChargeRef() const noexcept { return _miniTwisterChargeRef; }
		[[nodiscard]] float         MiniTwisterMaxDamage() const noexcept { return _miniTwisterMaxDamage; }
		[[nodiscard]] float         MiniTwisterHitCooldown() const noexcept { return _miniTwisterHitCooldown; }
		[[nodiscard]] bool          MiniTwisterHurtsCaster() const noexcept { return _miniTwisterHurtsCaster; }
		[[nodiscard]] bool          MiniTwisterHurtsFriendly() const noexcept { return _miniTwisterHurtsFriendly; }
		[[nodiscard]] bool          MiniTwisterIngestFluids() const noexcept { return _miniTwisterIngestFluids; }
		[[nodiscard]] float         MiniTwisterIngestDpsMul() const noexcept { return _miniTwisterIngestDpsMul; }
		[[nodiscard]] float         MiniTwisterTurbulence() const noexcept { return _miniTwisterTurbulence; }
		[[nodiscard]] std::size_t   MiniTwisterTrailMax() const noexcept { return _miniTwisterTrailMax; }
		[[nodiscard]] float         MiniTwisterTrailSpacing() const noexcept { return _miniTwisterTrailSpacing; }
		[[nodiscard]] float         MiniTwisterTrailRadiusMul() const noexcept { return _miniTwisterTrailRadiusMul; }
		[[nodiscard]] float         MiniTwisterTrailLifeMul() const noexcept { return _miniTwisterTrailLifeMul; }

		// --- burgeoning growth (spell trigger) -----------------------------
		//
		// Biogenesis patch. Root tap no-ops. fRadius / fRate are meters
		// Extra emitters fatten radius and
		// bloom (sqrt). Bind is Motion yank, not TES Paralysis. Patterns
		// are flavors on one SPEL. Not Flora, Vine Orb, Flytrap, Seed, Host.
		[[nodiscard]] bool          BurgeoningGrowthEnabled() const noexcept { return _burgeoningEnabled; }
		[[nodiscard]] std::size_t   BurgeoningGrowthMaxLive() const noexcept { return _burgeoningMaxLive; }
		[[nodiscard]] float         BurgeoningGrowthRadius() const noexcept { return _burgeoningRadius; }
		[[nodiscard]] float         BurgeoningGrowthRate() const noexcept { return _burgeoningRate; }
		[[nodiscard]] float         BurgeoningGrowthBind() const noexcept { return _burgeoningBind; }
		[[nodiscard]] float         BurgeoningGrowthBloomDamage() const noexcept { return _burgeoningBloomDamage; }
		[[nodiscard]] float         BurgeoningGrowthTime() const noexcept { return _burgeoningTime; }
		[[nodiscard]] float         BurgeoningGrowthNutrient() const noexcept { return _burgeoningNutrient; }
		[[nodiscard]] float         BurgeoningGrowthChargeRef() const noexcept { return _burgeoningChargeRef; }
		[[nodiscard]] float         BurgeoningGrowthMaxDamage() const noexcept { return _burgeoningMaxDamage; }
		[[nodiscard]] float         BurgeoningGrowthHitCooldown() const noexcept { return _burgeoningHitCooldown; }
		[[nodiscard]] bool          BurgeoningGrowthHurtsCaster() const noexcept { return _burgeoningHurtsCaster; }
		[[nodiscard]] bool          BurgeoningGrowthHurtsFriendly() const noexcept { return _burgeoningHurtsFriendly; }

		// --- host of chains (spell trigger) --------------------------------
		//
		// Self-propagating tether delivery. Ensnare-style: coil a primary host,
		// then lash chains from that body (one branch hop). Root tap fires.
		// fRadius is meters. Extra emitters fatten radius and
		// link cap (sqrt). ChainCharge is a PE slice, not Electric Orb
		// ChargeUnits. Weave / Rend / Conduit / Nova are flavors on one SPEL.
		// Not Host, not Anchorchain, not Flail.
		[[nodiscard]] bool          HostOfChainsEnabled() const noexcept { return _hostOfChainsEnabled; }
		[[nodiscard]] std::size_t   HostOfChainsMaxLive() const noexcept { return _hostOfChainsMaxLive; }
		[[nodiscard]] std::uint32_t HostOfChainsMaxLinks() const noexcept { return _hostOfChainsMaxLinks; }
		[[nodiscard]] float         HostOfChainsRadius() const noexcept { return _hostOfChainsRadius; }
		[[nodiscard]] float         HostOfChainsPropRate() const noexcept { return _hostOfChainsPropRate; }
		[[nodiscard]] float         HostOfChainsTension() const noexcept { return _hostOfChainsTension; }
		[[nodiscard]] float         HostOfChainsEnergyPerLink() const noexcept { return _hostOfChainsEnergyPerLink; }
		[[nodiscard]] float         HostOfChainsCollapse() const noexcept { return _hostOfChainsCollapse; }
		[[nodiscard]] float         HostOfChainsTime() const noexcept { return _hostOfChainsTime; }
		[[nodiscard]] float         HostOfChainsCrush() const noexcept { return _hostOfChainsCrush; }
		[[nodiscard]] float         HostOfChainsPulse() const noexcept { return _hostOfChainsPulse; }
		[[nodiscard]] float         HostOfChainsChargeRef() const noexcept { return _hostOfChainsChargeRef; }
		[[nodiscard]] float         HostOfChainsMaxDamage() const noexcept { return _hostOfChainsMaxDamage; }
		[[nodiscard]] float         HostOfChainsHitCooldown() const noexcept { return _hostOfChainsHitCooldown; }
		[[nodiscard]] bool          HostOfChainsHurtsCaster() const noexcept { return _hostOfChainsHurtsCaster; }
		[[nodiscard]] bool          HostOfChainsHurtsFriendly() const noexcept { return _hostOfChainsHurtsFriendly; }

		// --- shadow vortex (base spell + hang, Host of Chains dual-path) ---
		//
		// Rotating shadow singularity. Root tap Fire()s. Dual-cast Hang()s on
		// any live delivery and TryProc Fire()s at impact. Grid branches Fire
		// it as a hanging primary. fRadius / fPull / fGrowth / fOrbSpeed are
		// metres. sAnchor = field | orb | orbit. Not Mini Twister,
		// not Gravity Matrix, not Dim Rift, not Cloak. Meshless, no unique HAZD.
		[[nodiscard]] bool          ShadowVortexEnabled() const noexcept { return _shadowVortexEnabled; }
		[[nodiscard]] std::size_t   ShadowVortexMaxLive() const noexcept { return _shadowVortexMaxLive; }
		[[nodiscard]] float         ShadowVortexRadius() const noexcept { return _shadowVortexRadius; }
		[[nodiscard]] float         ShadowVortexPull() const noexcept { return _shadowVortexPull; }
		[[nodiscard]] float         ShadowVortexShearDps() const noexcept { return _shadowVortexShearDps; }
		[[nodiscard]] float         ShadowVortexInstabilityAmp() const noexcept { return _shadowVortexInstabilityAmp; }
		[[nodiscard]] float         ShadowVortexVisibility() const noexcept { return _shadowVortexVisibility; }
		[[nodiscard]] float         ShadowVortexTime() const noexcept { return _shadowVortexTime; }
		[[nodiscard]] float         ShadowVortexGrowth() const noexcept { return _shadowVortexGrowth; }
		[[nodiscard]] const std::string& ShadowVortexAnchor() const noexcept { return _shadowVortexAnchor; }
		[[nodiscard]] float         ShadowVortexOrbSpeed() const noexcept { return _shadowVortexOrbSpeed; }
		[[nodiscard]] float         ShadowVortexMaxDamage() const noexcept { return _shadowVortexMaxDamage; }
		[[nodiscard]] float         ShadowVortexHitCooldown() const noexcept { return _shadowVortexHitCooldown; }
		[[nodiscard]] float         ShadowVortexOxygenCost() const noexcept { return _shadowVortexOxygenCost; }
		[[nodiscard]] float         ShadowVortexInstabilityGain() const noexcept { return _shadowVortexInstabilityGain; }
		[[nodiscard]] bool          ShadowVortexHurtsCaster() const noexcept { return _shadowVortexHurtsCaster; }
		[[nodiscard]] bool          ShadowVortexHurtsFriendly() const noexcept { return _shadowVortexHurtsFriendly; }

		// --- electric charge (focused packet, dual-path) -------------------
		//
		// Hold stores a tight ChargeLevel packet; release dumps one ArcPath
		// strike (bolt / field / seed). Root tap Fire()s. Dual-cast Hang()s.
		// Metres: chain range, field radius, bolt reach.
		// Not Conductor Stream, Voltspike, Electric Orb, or Lightning Orb.
		[[nodiscard]] bool          ElectricChargeEnabled() const noexcept { return _electricChargeEnabled; }
		[[nodiscard]] std::size_t   ElectricChargeMaxLive() const noexcept { return _electricChargeMaxLive; }
		[[nodiscard]] float         ElectricChargeLevel() const noexcept { return _electricChargeLevel; }
		[[nodiscard]] float         ElectricChargeMax() const noexcept { return _electricChargeMax; }
		[[nodiscard]] float         ElectricChargeMinCast() const noexcept { return _electricChargeMinCast; }
		[[nodiscard]] float         ElectricChargeBaseDamage() const noexcept { return _electricChargeBaseDamage; }
		[[nodiscard]] std::uint32_t ElectricChargeChainCount() const noexcept { return _electricChargeChainCount; }
		[[nodiscard]] float         ElectricChargeChainRange() const noexcept { return _electricChargeChainRange; }
		[[nodiscard]] float         ElectricChargeBoltReach() const noexcept { return _electricChargeBoltReach; }
		[[nodiscard]] float         ElectricChargeFieldRadius() const noexcept { return _electricChargeFieldRadius; }
		[[nodiscard]] float         ElectricChargeTime() const noexcept { return _electricChargeTime; }
		[[nodiscard]] float         ElectricChargeTimeMin() const noexcept { return _electricChargeTimeMin; }
		[[nodiscard]] float         ElectricChargeTimeMax() const noexcept { return _electricChargeTimeMax; }
		[[nodiscard]] float         ElectricChargeDischargeDelay() const noexcept { return _electricChargeDischargeDelay; }
		[[nodiscard]] float         ElectricChargeOvercharge() const noexcept { return _electricChargeOvercharge; }
		[[nodiscard]] float         ElectricChargeOverchargePenalty() const noexcept { return _electricChargeOverchargePenalty; }
		[[nodiscard]] float         ElectricChargeInstabilityPerSecond() const noexcept { return _electricChargeInstabilityPerSecond; }
		[[nodiscard]] float         ElectricChargeInstabilityGain() const noexcept { return _electricChargeInstabilityGain; }
		[[nodiscard]] float         ElectricChargeOxygenCost() const noexcept { return _electricChargeOxygenCost; }
		[[nodiscard]] float         ElectricChargeDuration() const noexcept { return _electricChargeDuration; }
		[[nodiscard]] float         ElectricChargeDurationMin() const noexcept { return _electricChargeDurationMin; }
		[[nodiscard]] float         ElectricChargeDurationMax() const noexcept { return _electricChargeDurationMax; }
		[[nodiscard]] const std::string& ElectricChargeMode() const noexcept { return _electricChargeMode; }
		[[nodiscard]] float         ElectricChargeLaunchHeight() const noexcept { return _electricChargeLaunchHeight; }
		[[nodiscard]] float         ElectricChargeEnergyToShove() const noexcept { return _electricChargeEnergyToShove; }
		[[nodiscard]] float         ElectricChargeMaxDamage() const noexcept { return _electricChargeMaxDamage; }
		[[nodiscard]] float         ElectricChargeHitCooldown() const noexcept { return _electricChargeHitCooldown; }
		[[nodiscard]] float         ElectricChargeHopFalloff() const noexcept { return _electricChargeHopFalloff; }
		[[nodiscard]] float         ElectricChargeTickInterval() const noexcept { return _electricChargeTickInterval; }
		[[nodiscard]] float         ElectricChargeNoiseAmp() const noexcept { return _electricChargeNoiseAmp; }
		[[nodiscard]] float         ElectricChargeOrbitSpeed() const noexcept { return _electricChargeOrbitSpeed; }
		[[nodiscard]] float         ElectricChargeGrowth() const noexcept { return _electricChargeGrowth; }
		[[nodiscard]] float         ElectricChargeCapacitorLife() const noexcept { return _electricChargeCapacitorLife; }
		[[nodiscard]] float         ElectricChargeCapacitorDamage() const noexcept { return _electricChargeCapacitorDamage; }
		[[nodiscard]] bool          ElectricChargeHurtsCaster() const noexcept { return _electricChargeHurtsCaster; }
		[[nodiscard]] bool          ElectricChargeHurtsFriendly() const noexcept { return _electricChargeHurtsFriendly; }

		// --- spectral needle shower (channeled ice volley, dual-path) ------
		//
		// Hold-to-channel needles that phase into cold gas and reform.
		// Metres: shard speed, shard/gas/field radius, field range.
		// Not Spiral of Cold, Frostwall, Frostshard, or Void Needle.
		[[nodiscard]] bool          HorologyEnabled() const noexcept { return _horologyEnabled; }
		[[nodiscard]] std::size_t   HorologyMaxLive() const noexcept { return _horologyMaxLive; }
		[[nodiscard]] float         HorologyDuration() const noexcept { return _horologyDuration; }
		[[nodiscard]] float         HorologyRadius() const noexcept { return _horologyRadius; }
		[[nodiscard]] float         HorologyDamage() const noexcept { return _horologyDamage; }
		[[nodiscard]] float         HorologySpeed() const noexcept { return _horologySpeed; }
		[[nodiscard]] float         HorologyLaunchHeight() const noexcept { return _horologyLaunchHeight; }
		[[nodiscard]] float         HorologyPlaceRange() const noexcept { return _horologyPlaceRange; }
		[[nodiscard]] float         HorologyArmTime() const noexcept { return _horologyArmTime; }
		[[nodiscard]] float         HorologyTickInterval() const noexcept { return _horologyTickInterval; }
		[[nodiscard]] bool          HorologyFlying() const noexcept { return _horologyFlying; }
		[[nodiscard]] bool          HorologyPayloadOnly() const noexcept { return _horologyPayloadOnly; }

		[[nodiscard]] bool          SteamConeEnabled() const noexcept { return _steamconeEnabled; }
		[[nodiscard]] std::size_t   SteamConeMaxLive() const noexcept { return _steamconeMaxLive; }
		[[nodiscard]] float         SteamConeDuration() const noexcept { return _steamconeDuration; }
		[[nodiscard]] float         SteamConeRadius() const noexcept { return _steamconeRadius; }
		[[nodiscard]] float         SteamConeDamage() const noexcept { return _steamconeDamage; }
		[[nodiscard]] float         SteamConeSpeed() const noexcept { return _steamconeSpeed; }
		[[nodiscard]] float         SteamConeLaunchHeight() const noexcept { return _steamconeLaunchHeight; }
		[[nodiscard]] float         SteamConePlaceRange() const noexcept { return _steamconePlaceRange; }
		[[nodiscard]] float         SteamConeArmTime() const noexcept { return _steamconeArmTime; }
		[[nodiscard]] float         SteamConeTickInterval() const noexcept { return _steamconeTickInterval; }
		[[nodiscard]] bool          SteamConeFlying() const noexcept { return _steamconeFlying; }
		[[nodiscard]] bool          SteamConePayloadOnly() const noexcept { return _steamconePayloadOnly; }

		[[nodiscard]] bool          RatchetEnabled() const noexcept { return _ratchetEnabled; }
		[[nodiscard]] std::size_t   RatchetMaxLive() const noexcept { return _ratchetMaxLive; }
		[[nodiscard]] float         RatchetDuration() const noexcept { return _ratchetDuration; }
		[[nodiscard]] float         RatchetRadius() const noexcept { return _ratchetRadius; }
		[[nodiscard]] float         RatchetDamage() const noexcept { return _ratchetDamage; }
		[[nodiscard]] float         RatchetSpeed() const noexcept { return _ratchetSpeed; }
		[[nodiscard]] float         RatchetLaunchHeight() const noexcept { return _ratchetLaunchHeight; }
		[[nodiscard]] float         RatchetPlaceRange() const noexcept { return _ratchetPlaceRange; }
		[[nodiscard]] float         RatchetArmTime() const noexcept { return _ratchetArmTime; }
		[[nodiscard]] float         RatchetTickInterval() const noexcept { return _ratchetTickInterval; }
		[[nodiscard]] bool          RatchetFlying() const noexcept { return _ratchetFlying; }
		[[nodiscard]] bool          RatchetPayloadOnly() const noexcept { return _ratchetPayloadOnly; }

		[[nodiscard]] bool          CograilEnabled() const noexcept { return _cograilEnabled; }
		[[nodiscard]] std::size_t   CograilMaxLive() const noexcept { return _cograilMaxLive; }
		[[nodiscard]] float         CograilDuration() const noexcept { return _cograilDuration; }
		[[nodiscard]] float         CograilRadius() const noexcept { return _cograilRadius; }
		[[nodiscard]] float         CograilDamage() const noexcept { return _cograilDamage; }
		[[nodiscard]] float         CograilSpeed() const noexcept { return _cograilSpeed; }
		[[nodiscard]] float         CograilLaunchHeight() const noexcept { return _cograilLaunchHeight; }
		[[nodiscard]] float         CograilPlaceRange() const noexcept { return _cograilPlaceRange; }
		[[nodiscard]] float         CograilArmTime() const noexcept { return _cograilArmTime; }
		[[nodiscard]] float         CograilTickInterval() const noexcept { return _cograilTickInterval; }
		[[nodiscard]] bool          CograilFlying() const noexcept { return _cograilFlying; }
		[[nodiscard]] bool          CograilPayloadOnly() const noexcept { return _cograilPayloadOnly; }

		[[nodiscard]] bool          GlyphEnabled() const noexcept { return _glyphEnabled; }
		[[nodiscard]] std::size_t   GlyphMaxLive() const noexcept { return _glyphMaxLive; }
		[[nodiscard]] float         GlyphDuration() const noexcept { return _glyphDuration; }
		[[nodiscard]] float         GlyphRadius() const noexcept { return _glyphRadius; }
		[[nodiscard]] float         GlyphDamage() const noexcept { return _glyphDamage; }
		[[nodiscard]] float         GlyphSpeed() const noexcept { return _glyphSpeed; }
		[[nodiscard]] float         GlyphLaunchHeight() const noexcept { return _glyphLaunchHeight; }
		[[nodiscard]] float         GlyphPlaceRange() const noexcept { return _glyphPlaceRange; }
		[[nodiscard]] float         GlyphArmTime() const noexcept { return _glyphArmTime; }
		[[nodiscard]] float         GlyphTickInterval() const noexcept { return _glyphTickInterval; }
		[[nodiscard]] bool          GlyphFlying() const noexcept { return _glyphFlying; }
		[[nodiscard]] bool          GlyphPayloadOnly() const noexcept { return _glyphPayloadOnly; }

		[[nodiscard]] bool          WatchRuneEnabled() const noexcept { return _watchruneEnabled; }
		[[nodiscard]] std::size_t   WatchRuneMaxLive() const noexcept { return _watchruneMaxLive; }
		[[nodiscard]] float         WatchRuneDuration() const noexcept { return _watchruneDuration; }
		[[nodiscard]] float         WatchRuneRadius() const noexcept { return _watchruneRadius; }
		[[nodiscard]] float         WatchRuneDamage() const noexcept { return _watchruneDamage; }
		[[nodiscard]] float         WatchRuneSpeed() const noexcept { return _watchruneSpeed; }
		[[nodiscard]] float         WatchRuneLaunchHeight() const noexcept { return _watchruneLaunchHeight; }
		[[nodiscard]] float         WatchRunePlaceRange() const noexcept { return _watchrunePlaceRange; }
		[[nodiscard]] float         WatchRuneArmTime() const noexcept { return _watchruneArmTime; }
		[[nodiscard]] float         WatchRuneTickInterval() const noexcept { return _watchruneTickInterval; }
		[[nodiscard]] bool          WatchRuneFlying() const noexcept { return _watchruneFlying; }
		[[nodiscard]] bool          WatchRunePayloadOnly() const noexcept { return _watchrunePayloadOnly; }

		[[nodiscard]] bool          LaneEnabled() const noexcept { return _laneEnabled; }
		[[nodiscard]] std::size_t   LaneMaxLive() const noexcept { return _laneMaxLive; }
		[[nodiscard]] float         LaneDuration() const noexcept { return _laneDuration; }
		[[nodiscard]] float         LaneRadius() const noexcept { return _laneRadius; }
		[[nodiscard]] float         LaneDamage() const noexcept { return _laneDamage; }
		[[nodiscard]] float         LaneSpeed() const noexcept { return _laneSpeed; }
		[[nodiscard]] float         LaneLaunchHeight() const noexcept { return _laneLaunchHeight; }
		[[nodiscard]] float         LanePlaceRange() const noexcept { return _lanePlaceRange; }
		[[nodiscard]] float         LaneArmTime() const noexcept { return _laneArmTime; }
		[[nodiscard]] float         LaneTickInterval() const noexcept { return _laneTickInterval; }
		[[nodiscard]] bool          LaneFlying() const noexcept { return _laneFlying; }
		[[nodiscard]] bool          LanePayloadOnly() const noexcept { return _lanePayloadOnly; }

		[[nodiscard]] bool          StarSpikeEnabled() const noexcept { return _starspikeEnabled; }
		[[nodiscard]] std::size_t   StarSpikeMaxLive() const noexcept { return _starspikeMaxLive; }
		[[nodiscard]] float         StarSpikeDuration() const noexcept { return _starspikeDuration; }
		[[nodiscard]] float         StarSpikeRadius() const noexcept { return _starspikeRadius; }
		[[nodiscard]] float         StarSpikeDamage() const noexcept { return _starspikeDamage; }
		[[nodiscard]] float         StarSpikeSpeed() const noexcept { return _starspikeSpeed; }
		[[nodiscard]] float         StarSpikeLaunchHeight() const noexcept { return _starspikeLaunchHeight; }
		[[nodiscard]] float         StarSpikePlaceRange() const noexcept { return _starspikePlaceRange; }
		[[nodiscard]] float         StarSpikeArmTime() const noexcept { return _starspikeArmTime; }
		[[nodiscard]] float         StarSpikeTickInterval() const noexcept { return _starspikeTickInterval; }
		[[nodiscard]] bool          StarSpikeFlying() const noexcept { return _starspikeFlying; }
		[[nodiscard]] bool          StarSpikePayloadOnly() const noexcept { return _starspikePayloadOnly; }

		[[nodiscard]] bool          UmbraEnabled() const noexcept { return _umbraEnabled; }
		[[nodiscard]] std::size_t   UmbraMaxLive() const noexcept { return _umbraMaxLive; }
		[[nodiscard]] float         UmbraDuration() const noexcept { return _umbraDuration; }
		[[nodiscard]] float         UmbraRadius() const noexcept { return _umbraRadius; }
		[[nodiscard]] float         UmbraDamage() const noexcept { return _umbraDamage; }
		[[nodiscard]] float         UmbraSpeed() const noexcept { return _umbraSpeed; }
		[[nodiscard]] float         UmbraLaunchHeight() const noexcept { return _umbraLaunchHeight; }
		[[nodiscard]] float         UmbraPlaceRange() const noexcept { return _umbraPlaceRange; }
		[[nodiscard]] float         UmbraArmTime() const noexcept { return _umbraArmTime; }
		[[nodiscard]] float         UmbraTickInterval() const noexcept { return _umbraTickInterval; }
		[[nodiscard]] bool          UmbraFlying() const noexcept { return _umbraFlying; }
		[[nodiscard]] bool          UmbraPayloadOnly() const noexcept { return _umbraPayloadOnly; }

		[[nodiscard]] bool          StakeEnabled() const noexcept { return _stakeEnabled; }
		[[nodiscard]] std::size_t   StakeMaxLive() const noexcept { return _stakeMaxLive; }
		[[nodiscard]] float         StakeDuration() const noexcept { return _stakeDuration; }
		[[nodiscard]] float         StakeRadius() const noexcept { return _stakeRadius; }
		[[nodiscard]] float         StakeDamage() const noexcept { return _stakeDamage; }
		[[nodiscard]] float         StakeSpeed() const noexcept { return _stakeSpeed; }
		[[nodiscard]] float         StakeLaunchHeight() const noexcept { return _stakeLaunchHeight; }
		[[nodiscard]] float         StakePlaceRange() const noexcept { return _stakePlaceRange; }
		[[nodiscard]] float         StakeArmTime() const noexcept { return _stakeArmTime; }
		[[nodiscard]] float         StakeTickInterval() const noexcept { return _stakeTickInterval; }
		[[nodiscard]] bool          StakeFlying() const noexcept { return _stakeFlying; }
		[[nodiscard]] bool          StakePayloadOnly() const noexcept { return _stakePayloadOnly; }

		[[nodiscard]] bool          PrismEnabled() const noexcept { return _prismEnabled; }
		[[nodiscard]] std::size_t   PrismMaxLive() const noexcept { return _prismMaxLive; }
		[[nodiscard]] float         PrismDuration() const noexcept { return _prismDuration; }
		[[nodiscard]] float         PrismRadius() const noexcept { return _prismRadius; }
		[[nodiscard]] float         PrismDamage() const noexcept { return _prismDamage; }
		[[nodiscard]] float         PrismSpeed() const noexcept { return _prismSpeed; }
		[[nodiscard]] float         PrismLaunchHeight() const noexcept { return _prismLaunchHeight; }
		[[nodiscard]] float         PrismPlaceRange() const noexcept { return _prismPlaceRange; }
		[[nodiscard]] float         PrismArmTime() const noexcept { return _prismArmTime; }
		[[nodiscard]] float         PrismTickInterval() const noexcept { return _prismTickInterval; }
		[[nodiscard]] bool          PrismFlying() const noexcept { return _prismFlying; }
		[[nodiscard]] bool          PrismPayloadOnly() const noexcept { return _prismPayloadOnly; }

		[[nodiscard]] bool          CryoCrustEnabled() const noexcept { return _cryocrustEnabled; }
		[[nodiscard]] std::size_t   CryoCrustMaxLive() const noexcept { return _cryocrustMaxLive; }
		[[nodiscard]] float         CryoCrustDuration() const noexcept { return _cryocrustDuration; }
		[[nodiscard]] float         CryoCrustRadius() const noexcept { return _cryocrustRadius; }
		[[nodiscard]] float         CryoCrustDamage() const noexcept { return _cryocrustDamage; }
		[[nodiscard]] float         CryoCrustSpeed() const noexcept { return _cryocrustSpeed; }
		[[nodiscard]] float         CryoCrustLaunchHeight() const noexcept { return _cryocrustLaunchHeight; }
		[[nodiscard]] float         CryoCrustPlaceRange() const noexcept { return _cryocrustPlaceRange; }
		[[nodiscard]] float         CryoCrustArmTime() const noexcept { return _cryocrustArmTime; }
		[[nodiscard]] float         CryoCrustTickInterval() const noexcept { return _cryocrustTickInterval; }
		[[nodiscard]] bool          CryoCrustFlying() const noexcept { return _cryocrustFlying; }
		[[nodiscard]] bool          CryoCrustPayloadOnly() const noexcept { return _cryocrustPayloadOnly; }

		[[nodiscard]] bool          TacticsDashEnabled() const noexcept { return _tacticsdashEnabled; }
		[[nodiscard]] std::size_t   TacticsDashMaxLive() const noexcept { return _tacticsdashMaxLive; }
		[[nodiscard]] float         TacticsDashDuration() const noexcept { return _tacticsdashDuration; }
		[[nodiscard]] float         TacticsDashRadius() const noexcept { return _tacticsdashRadius; }
		[[nodiscard]] float         TacticsDashDamage() const noexcept { return _tacticsdashDamage; }
		[[nodiscard]] float         TacticsDashSpeed() const noexcept { return _tacticsdashSpeed; }
		[[nodiscard]] float         TacticsDashLaunchHeight() const noexcept { return _tacticsdashLaunchHeight; }
		[[nodiscard]] float         TacticsDashPlaceRange() const noexcept { return _tacticsdashPlaceRange; }
		[[nodiscard]] float         TacticsDashArmTime() const noexcept { return _tacticsdashArmTime; }
		[[nodiscard]] float         TacticsDashTickInterval() const noexcept { return _tacticsdashTickInterval; }
		[[nodiscard]] bool          TacticsDashFlying() const noexcept { return _tacticsdashFlying; }
		[[nodiscard]] bool          TacticsDashPayloadOnly() const noexcept { return _tacticsdashPayloadOnly; }

		[[nodiscard]] bool          BreachMarkEnabled() const noexcept { return _breachmarkEnabled; }
		[[nodiscard]] std::size_t   BreachMarkMaxLive() const noexcept { return _breachmarkMaxLive; }
		[[nodiscard]] float         BreachMarkDuration() const noexcept { return _breachmarkDuration; }
		[[nodiscard]] float         BreachMarkRadius() const noexcept { return _breachmarkRadius; }
		[[nodiscard]] float         BreachMarkDamage() const noexcept { return _breachmarkDamage; }
		[[nodiscard]] float         BreachMarkSpeed() const noexcept { return _breachmarkSpeed; }
		[[nodiscard]] float         BreachMarkLaunchHeight() const noexcept { return _breachmarkLaunchHeight; }
		[[nodiscard]] float         BreachMarkPlaceRange() const noexcept { return _breachmarkPlaceRange; }
		[[nodiscard]] float         BreachMarkArmTime() const noexcept { return _breachmarkArmTime; }
		[[nodiscard]] float         BreachMarkTickInterval() const noexcept { return _breachmarkTickInterval; }
		[[nodiscard]] bool          BreachMarkFlying() const noexcept { return _breachmarkFlying; }
		[[nodiscard]] bool          BreachMarkPayloadOnly() const noexcept { return _breachmarkPayloadOnly; }

		[[nodiscard]] bool          TracerNetEnabled() const noexcept { return _tracernetEnabled; }
		[[nodiscard]] std::size_t   TracerNetMaxLive() const noexcept { return _tracernetMaxLive; }
		[[nodiscard]] float         TracerNetDuration() const noexcept { return _tracernetDuration; }
		[[nodiscard]] float         TracerNetRadius() const noexcept { return _tracernetRadius; }
		[[nodiscard]] float         TracerNetDamage() const noexcept { return _tracernetDamage; }
		[[nodiscard]] float         TracerNetSpeed() const noexcept { return _tracernetSpeed; }
		[[nodiscard]] float         TracerNetLaunchHeight() const noexcept { return _tracernetLaunchHeight; }
		[[nodiscard]] float         TracerNetPlaceRange() const noexcept { return _tracernetPlaceRange; }
		[[nodiscard]] float         TracerNetArmTime() const noexcept { return _tracernetArmTime; }
		[[nodiscard]] float         TracerNetTickInterval() const noexcept { return _tracernetTickInterval; }
		[[nodiscard]] bool          TracerNetFlying() const noexcept { return _tracernetFlying; }
		[[nodiscard]] bool          TracerNetPayloadOnly() const noexcept { return _tracernetPayloadOnly; }

		[[nodiscard]] bool          PilotSealEnabled() const noexcept { return _pilotsealEnabled; }
		[[nodiscard]] std::size_t   PilotSealMaxLive() const noexcept { return _pilotsealMaxLive; }
		[[nodiscard]] float         PilotSealDuration() const noexcept { return _pilotsealDuration; }
		[[nodiscard]] float         PilotSealRadius() const noexcept { return _pilotsealRadius; }
		[[nodiscard]] float         PilotSealDamage() const noexcept { return _pilotsealDamage; }
		[[nodiscard]] float         PilotSealSpeed() const noexcept { return _pilotsealSpeed; }
		[[nodiscard]] float         PilotSealLaunchHeight() const noexcept { return _pilotsealLaunchHeight; }
		[[nodiscard]] float         PilotSealPlaceRange() const noexcept { return _pilotsealPlaceRange; }
		[[nodiscard]] float         PilotSealArmTime() const noexcept { return _pilotsealArmTime; }
		[[nodiscard]] float         PilotSealTickInterval() const noexcept { return _pilotsealTickInterval; }
		[[nodiscard]] bool          PilotSealFlying() const noexcept { return _pilotsealFlying; }
		[[nodiscard]] bool          PilotSealPayloadOnly() const noexcept { return _pilotsealPayloadOnly; }

		[[nodiscard]] bool          GravTetherEnabled() const noexcept { return _gravtetherEnabled; }
		[[nodiscard]] std::size_t   GravTetherMaxLive() const noexcept { return _gravtetherMaxLive; }
		[[nodiscard]] float         GravTetherDuration() const noexcept { return _gravtetherDuration; }
		[[nodiscard]] float         GravTetherRadius() const noexcept { return _gravtetherRadius; }
		[[nodiscard]] float         GravTetherDamage() const noexcept { return _gravtetherDamage; }
		[[nodiscard]] float         GravTetherSpeed() const noexcept { return _gravtetherSpeed; }
		[[nodiscard]] float         GravTetherLaunchHeight() const noexcept { return _gravtetherLaunchHeight; }
		[[nodiscard]] float         GravTetherPlaceRange() const noexcept { return _gravtetherPlaceRange; }
		[[nodiscard]] float         GravTetherArmTime() const noexcept { return _gravtetherArmTime; }
		[[nodiscard]] float         GravTetherTickInterval() const noexcept { return _gravtetherTickInterval; }
		[[nodiscard]] bool          GravTetherFlying() const noexcept { return _gravtetherFlying; }
		[[nodiscard]] bool          GravTetherPayloadOnly() const noexcept { return _gravtetherPayloadOnly; }

		[[nodiscard]] bool          LatticeEnabled() const noexcept { return _latticeEnabled; }
		[[nodiscard]] std::size_t   LatticeMaxLive() const noexcept { return _latticeMaxLive; }
		[[nodiscard]] float         LatticeDuration() const noexcept { return _latticeDuration; }
		[[nodiscard]] float         LatticeRadius() const noexcept { return _latticeRadius; }
		[[nodiscard]] float         LatticeDamage() const noexcept { return _latticeDamage; }
		[[nodiscard]] float         LatticeSpeed() const noexcept { return _latticeSpeed; }
		[[nodiscard]] float         LatticeLaunchHeight() const noexcept { return _latticeLaunchHeight; }
		[[nodiscard]] float         LatticePlaceRange() const noexcept { return _latticePlaceRange; }
		[[nodiscard]] float         LatticeArmTime() const noexcept { return _latticeArmTime; }
		[[nodiscard]] float         LatticeTickInterval() const noexcept { return _latticeTickInterval; }
		[[nodiscard]] bool          LatticeFlying() const noexcept { return _latticeFlying; }
		[[nodiscard]] bool          LatticePayloadOnly() const noexcept { return _latticePayloadOnly; }

		[[nodiscard]] bool          NeedleShowerEnabled() const noexcept { return _needleShowerEnabled; }
		[[nodiscard]] std::size_t   NeedleShowerMaxLive() const noexcept { return _needleShowerMaxLive; }
		[[nodiscard]] std::size_t   NeedleShowerMaxNeedles() const noexcept { return _needleShowerMaxNeedles; }
		[[nodiscard]] std::uint32_t NeedleShowerMaxGas() const noexcept { return _needleShowerMaxGas; }
		[[nodiscard]] bool          NeedleShowerHoldToChannel() const noexcept { return _needleShowerHoldToChannel; }
		[[nodiscard]] float         NeedleShowerChannelTime() const noexcept { return _needleShowerChannelTime; }
		[[nodiscard]] float         NeedleShowerMinDuration() const noexcept { return _needleShowerMinDuration; }
		[[nodiscard]] float         NeedleShowerShardRate() const noexcept { return _needleShowerShardRate; }
		[[nodiscard]] float         NeedleShowerShardSpeed() const noexcept { return _needleShowerShardSpeed; }
		[[nodiscard]] float         NeedleShowerShardDamage() const noexcept { return _needleShowerShardDamage; }
		[[nodiscard]] float         NeedleShowerShardRadius() const noexcept { return _needleShowerShardRadius; }
		[[nodiscard]] float         NeedleShowerGasDuration() const noexcept { return _needleShowerGasDuration; }
		[[nodiscard]] float         NeedleShowerGasRadius() const noexcept { return _needleShowerGasRadius; }
		[[nodiscard]] float         NeedleShowerPhaseChance() const noexcept { return _needleShowerPhaseChance; }
		[[nodiscard]] float         NeedleShowerChillPerHit() const noexcept { return _needleShowerChillPerHit; }
		[[nodiscard]] float         NeedleShowerStacksToFreeze() const noexcept { return _needleShowerStacksToFreeze; }
		[[nodiscard]] float         NeedleShowerFreezeVuln() const noexcept { return _needleShowerFreezeVuln; }
		[[nodiscard]] float         NeedleShowerFreezeDuration() const noexcept { return _needleShowerFreezeDuration; }
		[[nodiscard]] float         NeedleShowerChillDecay() const noexcept { return _needleShowerChillDecay; }
		[[nodiscard]] float         NeedleShowerChillSoak() const noexcept { return _needleShowerChillSoak; }
		[[nodiscard]] float         NeedleShowerBleedChance() const noexcept { return _needleShowerBleedChance; }
		[[nodiscard]] float         NeedleShowerBleedDps() const noexcept { return _needleShowerBleedDps; }
		[[nodiscard]] float         NeedleShowerBleedDuration() const noexcept { return _needleShowerBleedDuration; }
		[[nodiscard]] float         NeedleShowerFractureThreshold() const noexcept { return _needleShowerFractureThreshold; }
		[[nodiscard]] float         NeedleShowerFractureChance() const noexcept { return _needleShowerFractureChance; }
		[[nodiscard]] float         NeedleShowerFractureCooldown() const noexcept { return _needleShowerFractureCooldown; }
		[[nodiscard]] float         NeedleShowerFractureMul() const noexcept { return _needleShowerFractureMul; }
		[[nodiscard]] float         NeedleShowerEssencePerSecond() const noexcept { return _needleShowerEssencePerSecond; }
		[[nodiscard]] float         NeedleShowerInstabilityPerSecond() const noexcept { return _needleShowerInstabilityPerSecond; }
		[[nodiscard]] float         NeedleShowerInstabilityGain() const noexcept { return _needleShowerInstabilityGain; }
		[[nodiscard]] float         NeedleShowerLaunchHeight() const noexcept { return _needleShowerLaunchHeight; }
		[[nodiscard]] float         NeedleShowerEnergyToShove() const noexcept { return _needleShowerEnergyToShove; }
		[[nodiscard]] float         NeedleShowerMaxDamage() const noexcept { return _needleShowerMaxDamage; }
		[[nodiscard]] float         NeedleShowerHitCooldown() const noexcept { return _needleShowerHitCooldown; }
		[[nodiscard]] float         NeedleShowerConeSpread() const noexcept { return _needleShowerConeSpread; }
		[[nodiscard]] float         NeedleShowerNeedleLife() const noexcept { return _needleShowerNeedleLife; }
		[[nodiscard]] float         NeedleShowerTickInterval() const noexcept { return _needleShowerTickInterval; }
		[[nodiscard]] float         NeedleShowerFieldRadius() const noexcept { return _needleShowerFieldRadius; }
		[[nodiscard]] float         NeedleShowerFieldRange() const noexcept { return _needleShowerFieldRange; }
		[[nodiscard]] float         NeedleShowerSeedLife() const noexcept { return _needleShowerSeedLife; }
		[[nodiscard]] std::uint32_t NeedleShowerInterruptBurst() const noexcept { return _needleShowerInterruptBurst; }
		[[nodiscard]] float         NeedleShowerOrbitSpeed() const noexcept { return _needleShowerOrbitSpeed; }
		[[nodiscard]] float         NeedleShowerGasChillPerSecond() const noexcept { return _needleShowerGasChillPerSecond; }
		[[nodiscard]] float         NeedleShowerGasSlow() const noexcept { return _needleShowerGasSlow; }
		[[nodiscard]] float         NeedleShowerCapacitorGain() const noexcept { return _needleShowerCapacitorGain; }
		[[nodiscard]] float         NeedleShowerCapacitorDamage() const noexcept { return _needleShowerCapacitorDamage; }
		[[nodiscard]] const std::string& NeedleShowerMode() const noexcept { return _needleShowerMode; }
		[[nodiscard]] bool          NeedleShowerHurtsCaster() const noexcept { return _needleShowerHurtsCaster; }
		[[nodiscard]] bool          NeedleShowerHurtsFriendly() const noexcept { return _needleShowerHurtsFriendly; }

		// Magnetic Twister. Metres: radius, core, lift.
		// fRotationSpeed is degrees/s. Not Mini Twister, Shadow Vortex, or Gravity Matrix.
		[[nodiscard]] bool          MagneticTwisterEnabled() const noexcept { return _magneticTwisterEnabled; }
		[[nodiscard]] std::size_t   MagneticTwisterMaxLive() const noexcept { return _magneticTwisterMaxLive; }
		[[nodiscard]] std::size_t   MagneticTwisterMaxMagnetized() const noexcept { return _magneticTwisterMaxMagnetized; }
		[[nodiscard]] std::uint32_t MagneticTwisterMaxLooseMetal() const noexcept { return _magneticTwisterMaxLooseMetal; }
		[[nodiscard]] float         MagneticTwisterRadius() const noexcept { return _magneticTwisterRadius; }
		[[nodiscard]] float         MagneticTwisterCoreRadius() const noexcept { return _magneticTwisterCoreRadius; }
		[[nodiscard]] float         MagneticTwisterRotation() const noexcept { return _magneticTwisterRotation; }
		[[nodiscard]] float         MagneticTwisterPull() const noexcept { return _magneticTwisterPull; }
		[[nodiscard]] float         MagneticTwisterTorque() const noexcept { return _magneticTwisterTorque; }
		[[nodiscard]] float         MagneticTwisterLift() const noexcept { return _magneticTwisterLift; }
		[[nodiscard]] float         MagneticTwisterDuration() const noexcept { return _magneticTwisterDuration; }
		[[nodiscard]] float         MagneticTwisterEssencePerSecond() const noexcept { return _magneticTwisterEssencePerSecond; }
		[[nodiscard]] float         MagneticTwisterInstabilityPerSecond() const noexcept { return _magneticTwisterInstabilityPerSecond; }
		[[nodiscard]] float         MagneticTwisterAffinity() const noexcept { return _magneticTwisterAffinity; }
		[[nodiscard]] float         MagneticTwisterMagnetizeDuration() const noexcept { return _magneticTwisterMagnetizeDuration; }
		[[nodiscard]] float         MagneticTwisterHarvestRate() const noexcept { return _magneticTwisterHarvestRate; }
		[[nodiscard]] float         MagneticTwisterHarvestInstability() const noexcept { return _magneticTwisterHarvestInstability; }
		[[nodiscard]] float         MagneticTwisterShear() const noexcept { return _magneticTwisterShear; }
		[[nodiscard]] float         MagneticTwisterPulse() const noexcept { return _magneticTwisterPulse; }
		[[nodiscard]] float         MagneticTwisterMaxDamage() const noexcept { return _magneticTwisterMaxDamage; }
		[[nodiscard]] float         MagneticTwisterHitCooldown() const noexcept { return _magneticTwisterHitCooldown; }
		[[nodiscard]] float         MagneticTwisterOxygenCost() const noexcept { return _magneticTwisterOxygenCost; }
		[[nodiscard]] float         MagneticTwisterInstabilityGain() const noexcept { return _magneticTwisterInstabilityGain; }
		[[nodiscard]] const std::string& MagneticTwisterMode() const noexcept { return _magneticTwisterMode; }
		[[nodiscard]] bool          MagneticTwisterUniversal() const noexcept { return _magneticTwisterUniversal; }
		[[nodiscard]] bool          MagneticTwisterHurtsCaster() const noexcept { return _magneticTwisterHurtsCaster; }
		[[nodiscard]] bool          MagneticTwisterHurtsFriendly() const noexcept { return _magneticTwisterHurtsFriendly; }

		// Shrinkwarp. Metres: warp length, tunnel radius, warp speed.
		// Hold-to-channel shrink + TranslateTo corridor. Not Boost, Shadowphase,
		// Dim Rift, Cloak, or Portal.
		[[nodiscard]] bool          ShrinkwarpEnabled() const noexcept { return _shrinkwarpEnabled; }
		[[nodiscard]] std::size_t   ShrinkwarpMaxLive() const noexcept { return _shrinkwarpMaxLive; }
		[[nodiscard]] bool          ShrinkwarpHoldToChannel() const noexcept { return _shrinkwarpHoldToChannel; }
		[[nodiscard]] float         ShrinkwarpChannelMax() const noexcept { return _shrinkwarpChannelMax; }
		[[nodiscard]] float         ShrinkwarpMinDuration() const noexcept { return _shrinkwarpMinDuration; }
		[[nodiscard]] float         ShrinkwarpShrinkFactor() const noexcept { return _shrinkwarpShrinkFactor; }
		[[nodiscard]] float         ShrinkwarpWarpLength() const noexcept { return _shrinkwarpWarpLength; }
		[[nodiscard]] float         ShrinkwarpWarpSpeed() const noexcept { return _shrinkwarpWarpSpeed; }
		[[nodiscard]] float         ShrinkwarpTunnelRadius() const noexcept { return _shrinkwarpTunnelRadius; }
		[[nodiscard]] float         ShrinkwarpProjectileScale() const noexcept { return _shrinkwarpProjectileScale; }
		[[nodiscard]] float         ShrinkwarpMomentumScale() const noexcept { return _shrinkwarpMomentumScale; }
		[[nodiscard]] float         ShrinkwarpDualCastSpeed() const noexcept { return _shrinkwarpDualCastSpeed; }
		[[nodiscard]] float         ShrinkwarpDualCastEssence() const noexcept { return _shrinkwarpDualCastEssence; }
		[[nodiscard]] float         ShrinkwarpDualCastInstability() const noexcept { return _shrinkwarpDualCastInstability; }
		[[nodiscard]] float         ShrinkwarpEssencePerSecond() const noexcept { return _shrinkwarpEssencePerSecond; }
		[[nodiscard]] float         ShrinkwarpInstabilityPerSecond() const noexcept { return _shrinkwarpInstabilityPerSecond; }
		[[nodiscard]] float         ShrinkwarpInstabilityGain() const noexcept { return _shrinkwarpInstabilityGain; }
		[[nodiscard]] float         ShrinkwarpExitBurstChance() const noexcept { return _shrinkwarpExitBurstChance; }
		[[nodiscard]] float         ShrinkwarpExitBurstRadius() const noexcept { return _shrinkwarpExitBurstRadius; }
		[[nodiscard]] float         ShrinkwarpExitBurstDamage() const noexcept { return _shrinkwarpExitBurstDamage; }
		[[nodiscard]] float         ShrinkwarpCapacitorDamage() const noexcept { return _shrinkwarpCapacitorDamage; }
		[[nodiscard]] float         ShrinkwarpHeavyDamage() const noexcept { return _shrinkwarpHeavyDamage; }
		[[nodiscard]] float         ShrinkwarpMaxWarpPerWindow() const noexcept { return _shrinkwarpMaxWarpPerWindow; }
		[[nodiscard]] float         ShrinkwarpWarpWindow() const noexcept { return _shrinkwarpWarpWindow; }
		[[nodiscard]] float         ShrinkwarpSteer() const noexcept { return _shrinkwarpSteer; }
		[[nodiscard]] float         ShrinkwarpOxygenCost() const noexcept { return _shrinkwarpOxygenCost; }
		[[nodiscard]] float         ShrinkwarpMaxDamage() const noexcept { return _shrinkwarpMaxDamage; }
		[[nodiscard]] float         ShrinkwarpTickInterval() const noexcept { return _shrinkwarpTickInterval; }
		[[nodiscard]] float         ShrinkwarpBurstCooldown() const noexcept { return _shrinkwarpBurstCooldown; }
		[[nodiscard]] const std::string& ShrinkwarpMode() const noexcept { return _shrinkwarpMode; }

		// --- spiral of cold ------------------------------------------------
		//
		// Its own base spell. A rotating frost helix with piercing icicles
		// and a cryo vortex. Extra emitters fatten segments and icicle rate.
		// Frost Helix / Shard Cyclone / Glacial Anchor / Spiral of Needles
		// are grid rescales. Shard Burst / Frostbind / Cryo Overload fire
		// on hit, not as extra SPELs.
		[[nodiscard]] bool          SpiralEnabled() const noexcept { return _spiralEnabled; }
		[[nodiscard]] std::size_t   SpiralMaxLive() const noexcept { return _spiralMaxLive; }
		[[nodiscard]] std::size_t   SpiralMaxIcicles() const noexcept { return _spiralMaxIcicles; }
		[[nodiscard]] std::uint32_t SpiralSegments() const noexcept { return _spiralSegments; }
		[[nodiscard]] float         SpiralSegmentMass() const noexcept { return _spiralSegmentMass; }
		[[nodiscard]] float         SpiralOmega() const noexcept { return _spiralOmega; }
		[[nodiscard]] float         SpiralRadius() const noexcept { return _spiralRadius; }
		[[nodiscard]] float         SpiralHeight() const noexcept { return _spiralHeight; }
		[[nodiscard]] float         SpiralBuild() const noexcept { return _spiralBuild; }
		[[nodiscard]] float         SpiralLifetime() const noexcept { return _spiralLifetime; }
		[[nodiscard]] float         SpiralSustainEssence() const noexcept { return _spiralSustainEssence; }
		[[nodiscard]] float         SpiralSustainPullMult() const noexcept { return _spiralSustainPullMult; }
		[[nodiscard]] float         SpiralIcicleRate() const noexcept { return _spiralIcicleRate; }
		[[nodiscard]] float         SpiralIcicleMass() const noexcept { return _spiralIcicleMass; }
		[[nodiscard]] float         SpiralIcicleSpeed() const noexcept { return _spiralIcicleSpeed; }
		[[nodiscard]] float         SpiralIcicleLifetime() const noexcept { return _spiralIcicleLifetime; }
		[[nodiscard]] float         SpiralIcicleRadius() const noexcept { return _spiralIcicleRadius; }
		[[nodiscard]] float         SpiralIcicleDrag() const noexcept { return _spiralIcicleDrag; }
		[[nodiscard]] float         SpiralEnergyToDamage() const noexcept { return _spiralEnergyToDamage; }
		[[nodiscard]] float         SpiralEnergyToShove() const noexcept { return _spiralEnergyToShove; }
		[[nodiscard]] float         SpiralMaxDamage() const noexcept { return _spiralMaxDamage; }
		[[nodiscard]] float         SpiralKnockdownImpulse() const noexcept { return _spiralKnockdownImpulse; }
		[[nodiscard]] float         SpiralHitCooldown() const noexcept { return _spiralHitCooldown; }
		[[nodiscard]] float         SpiralImpactStress() const noexcept { return _spiralImpactStress; }
		[[nodiscard]] float         SpiralBreakArcaneShare() const noexcept { return _spiralBreakArcaneShare; }
		[[nodiscard]] std::uint32_t SpiralShards() const noexcept { return _spiralShards; }
		[[nodiscard]] float         SpiralShardShare() const noexcept { return _spiralShardShare; }
		[[nodiscard]] float         SpiralShardSpeed() const noexcept { return _spiralShardSpeed; }
		[[nodiscard]] float         SpiralCraterDuration() const noexcept { return _spiralCraterDuration; }
		[[nodiscard]] std::uint32_t SpiralBindStacks() const noexcept { return _spiralBindStacks; }
		[[nodiscard]] float         SpiralBindEssence() const noexcept { return _spiralBindEssence; }
		[[nodiscard]] float         SpiralVortexRadius() const noexcept { return _spiralVortexRadius; }
		[[nodiscard]] float         SpiralVortexPull() const noexcept { return _spiralVortexPull; }
		[[nodiscard]] float         SpiralSlowMax() const noexcept { return _spiralSlowMax; }
		[[nodiscard]] float         SpiralHomingTurn() const noexcept { return _spiralHomingTurn; }
		[[nodiscard]] float         SpiralHomingRange() const noexcept { return _spiralHomingRange; }
		[[nodiscard]] float         SpiralNeedlesRateMult() const noexcept { return _spiralNeedlesRateMult; }
		[[nodiscard]] float         SpiralNeedlesMassMult() const noexcept { return _spiralNeedlesMassMult; }
		[[nodiscard]] float         SpiralNeedlesSpeedMult() const noexcept { return _spiralNeedlesSpeedMult; }
		[[nodiscard]] float         SpiralNeedlesDurMult() const noexcept { return _spiralNeedlesDurMult; }
		[[nodiscard]] float         SpiralCycloneOmegaMult() const noexcept { return _spiralCycloneOmegaMult; }
		[[nodiscard]] float         SpiralCycloneMassMult() const noexcept { return _spiralCycloneMassMult; }
		[[nodiscard]] float         SpiralCycloneRateMult() const noexcept { return _spiralCycloneRateMult; }
		[[nodiscard]] float         SpiralAnchorOmegaMult() const noexcept { return _spiralAnchorOmegaMult; }
		[[nodiscard]] float         SpiralAnchorVortexMult() const noexcept { return _spiralAnchorVortexMult; }
		[[nodiscard]] float         SpiralAnchorLifeMult() const noexcept { return _spiralAnchorLifeMult; }
		[[nodiscard]] float         SpiralMagnetPullMult() const noexcept { return _spiralMagnetPullMult; }
		[[nodiscard]] bool          SpiralHurtsCaster() const noexcept { return _spiralHurtsCaster; }
		[[nodiscard]] bool          SpiralTriggersOnFriendly() const noexcept { return _spiralTriggersOnFriendly; }
		[[nodiscard]] float         SpiralFriendlyDamage() const noexcept { return _spiralFriendlyDamage; }
		[[nodiscard]] float         SpiralCasterDamage() const noexcept { return _spiralCasterDamage; }
		[[nodiscard]] float         SpiralNeutralDamage() const noexcept { return _spiralNeutralDamage; }
		[[nodiscard]] float         SpiralFriendlyShove() const noexcept { return _spiralFriendlyShove; }
		[[nodiscard]] float         SpiralCasterShove() const noexcept { return _spiralCasterShove; }
		[[nodiscard]] float         SpiralNeutralShove() const noexcept { return _spiralNeutralShove; }

		// --- charged frostshard (virtual Rare on Spiral Cold) ---------------
		//
		// Iron-sights hold ramps Chamber::Grow01 charge. Icicle damage and
		// lifetime (range) lerp lo→hi. Chill soak on shard hits. Not Spirally.
		[[nodiscard]] bool  FrostshardEnabled() const noexcept { return _frostshardEnabled; }
		[[nodiscard]] float FrostshardChargeSeconds() const noexcept { return _frostshardChargeSeconds; }
		[[nodiscard]] float FrostshardDmgLo() const noexcept { return _frostshardDmgLo; }
		[[nodiscard]] float FrostshardDmgHi() const noexcept { return _frostshardDmgHi; }
		[[nodiscard]] float FrostshardRangeLo() const noexcept { return _frostshardRangeLo; }
		[[nodiscard]] float FrostshardRangeHi() const noexcept { return _frostshardRangeHi; }
		[[nodiscard]] float FrostshardChill() const noexcept { return _frostshardChill; }

		// --- frostwall impact (Cryonics base conjuration) -----------------
		//
		// Lobbed seed → ground fabricate vertical frost wall + freeze pulse +
		// shatter shards. Claim by keyword or Editor ID.
		[[nodiscard]] bool          FrostwallEnabled() const noexcept { return _frostwallEnabled; }
		[[nodiscard]] bool          IsFrostwallEditorID(std::string_view a_id) const noexcept;
		[[nodiscard]] const std::string& FrostwallEditorID() const noexcept { return _frostwallEditorID; }
		[[nodiscard]] float         FrostwallLaunchHeight() const noexcept { return _frostwallLaunchHeight; }
		[[nodiscard]] float         FrostwallSeedSpeed() const noexcept { return _frostwallSeedSpeed; }
		[[nodiscard]] float         FrostwallSeedRadius() const noexcept { return _frostwallSeedRadius; }
		[[nodiscard]] float         FrostwallSeedLife() const noexcept { return _frostwallSeedLife; }
		[[nodiscard]] float         FrostwallGravity() const noexcept { return _frostwallGravity; }
		[[nodiscard]] float         FrostwallGroundDrop() const noexcept { return _frostwallGroundDrop; }
		[[nodiscard]] float         FrostwallHeight() const noexcept { return _frostwallHeight; }
		[[nodiscard]] float         FrostwallWidth() const noexcept { return _frostwallWidth; }
		[[nodiscard]] float         FrostwallThickness() const noexcept { return _frostwallThickness; }
		[[nodiscard]] float         FrostwallDuration() const noexcept { return _frostwallDuration; }
		[[nodiscard]] float         FrostwallHpBase() const noexcept { return _frostwallHpBase; }
		[[nodiscard]] float         FrostwallHpPerThickness() const noexcept { return _frostwallHpPerThickness; }
		[[nodiscard]] float         FrostwallFreezeRadius() const noexcept { return _frostwallFreezeRadius; }
		[[nodiscard]] float         FrostwallFreezeChill() const noexcept { return _frostwallFreezeChill; }
		[[nodiscard]] float         FrostwallFreezeDamage() const noexcept { return _frostwallFreezeDamage; }
		[[nodiscard]] float         FrostwallContactInterval() const noexcept { return _frostwallContactInterval; }
		[[nodiscard]] float         FrostwallContactChill() const noexcept { return _frostwallContactChill; }
		[[nodiscard]] float         FrostwallContactDamage() const noexcept { return _frostwallContactDamage; }
		[[nodiscard]] float         FrostwallContactShove() const noexcept { return _frostwallContactShove; }
		[[nodiscard]] float         FrostwallContactHpDrain() const noexcept { return _frostwallContactHpDrain; }
		[[nodiscard]] std::uint32_t FrostwallShardMin() const noexcept { return _frostwallShardMin; }
		[[nodiscard]] std::uint32_t FrostwallShardMax() const noexcept { return _frostwallShardMax; }
		[[nodiscard]] float         FrostwallShardDamage() const noexcept { return _frostwallShardDamage; }
		[[nodiscard]] float         FrostwallShardSpeed() const noexcept { return _frostwallShardSpeed; }
		[[nodiscard]] float         FrostwallShardRadius() const noexcept { return _frostwallShardRadius; }
		[[nodiscard]] float         FrostwallShardLife() const noexcept { return _frostwallShardLife; }
		[[nodiscard]] float         FrostwallShardChill() const noexcept { return _frostwallShardChill; }
		[[nodiscard]] float         FrostwallShardShove() const noexcept { return _frostwallShardShove; }
		[[nodiscard]] float         FrostwallMaxDamage() const noexcept { return _frostwallMaxDamage; }
		[[nodiscard]] float         FrostwallChargeRef() const noexcept { return _frostwallChargeRef; }
		[[nodiscard]] std::size_t   FrostwallMaxLive() const noexcept { return _frostwallMaxLive; }
		[[nodiscard]] std::size_t   FrostwallMaxSeeds() const noexcept { return _frostwallMaxSeeds; }
		[[nodiscard]] bool          FrostwallHurtsCaster() const noexcept { return _frostwallHurtsCaster; }
		[[nodiscard]] const std::string& FrostwallCollisionObject() const noexcept
		{
			return _frostwallCollisionObject;
		}

		// --- orbit modifier ------------------------------------------------
		//
		// Grid slot, not a catalog SPEL and not Flight's Arc_Behavior_Orbit.
		// When a branch carries +Orbit, spawned plugin bodies are captured
		// into circular motion. Orbiting (extra count) is a different rune.
		[[nodiscard]] bool          OrbitEnabled() const noexcept { return _orbitEnabled; }
		[[nodiscard]] std::size_t   OrbitMaxLive() const noexcept { return _orbitMaxLive; }
		[[nodiscard]] float         OrbitRadius() const noexcept { return _orbitRadius; }
		[[nodiscard]] float         OrbitOmega() const noexcept { return _orbitOmega; }
		[[nodiscard]] float         OrbitPlaneTilt() const noexcept { return _orbitPlaneTilt; }
		[[nodiscard]] float         OrbitMaxMass() const noexcept { return _orbitMaxMass; }
		[[nodiscard]] float         OrbitCentripetalScale() const noexcept { return _orbitCentripetal; }
		[[nodiscard]] float         OrbitChargePerPass() const noexcept { return _orbitChargePerPass; }
		[[nodiscard]] std::uint32_t OrbitPassesToBurst() const noexcept { return _orbitPassesToBurst; }
		[[nodiscard]] float         OrbitDecayTime() const noexcept { return _orbitDecayTime; }
		[[nodiscard]] std::uint32_t OrbitCollisionDefault() const noexcept { return _orbitCollision; }
		[[nodiscard]] float         OrbitCraterDuration() const noexcept { return _orbitCraterDuration; }
		[[nodiscard]] float         OrbitEnergyToDamage() const noexcept { return _orbitEnergyToDamage; }
		[[nodiscard]] float         OrbitEnergyToShove() const noexcept { return _orbitEnergyToShove; }
		[[nodiscard]] float         OrbitMaxDamage() const noexcept { return _orbitMaxDamage; }
		[[nodiscard]] float         OrbitHitCooldown() const noexcept { return _orbitHitCooldown; }
		[[nodiscard]] float         OrbitAttractRate() const noexcept { return _orbitAttractRate; }
		[[nodiscard]] float         OrbitRepelRate() const noexcept { return _orbitRepelRate; }
		[[nodiscard]] bool          OrbitHurtsCaster() const noexcept { return _orbitHurtsCaster; }
		[[nodiscard]] float         OrbitFriendlyDamage() const noexcept { return _orbitFriendlyDamage; }
		[[nodiscard]] float         OrbitCasterDamage() const noexcept { return _orbitCasterDamage; }
		[[nodiscard]] float         OrbitNeutralDamage() const noexcept { return _orbitNeutralDamage; }
		[[nodiscard]] float         OrbitFriendlyShove() const noexcept { return _orbitFriendlyShove; }
		[[nodiscard]] float         OrbitCasterShove() const noexcept { return _orbitCasterShove; }
		[[nodiscard]] float         OrbitNeutralShove() const noexcept { return _orbitNeutralShove; }

		// --- telekinesis deliveries ---------------------------------------
		//
		// A held physics field. Essence per second while anything is held;
		// potential from mass and height; DEST durability on the construct.
		// Extra projectiles add bodies, not a second field (except stack on
		// lift/throw/slam/restrain, which is extra grasps).
		[[nodiscard]] bool        TkEnabled() const noexcept { return _tkEnabled; }
		[[nodiscard]] std::size_t TkMaxLive() const noexcept { return _tkMaxLive; }
		[[nodiscard]] float       TkDuration() const noexcept { return _tkDuration; }
		[[nodiscard]] float       TkTickInterval() const noexcept { return _tkTickInterval; }
		[[nodiscard]] float       TkRange() const noexcept { return _tkRange; }
		[[nodiscard]] float       TkHoldDistance() const noexcept { return _tkHoldDistance; }
		[[nodiscard]] float       TkLiftHeight() const noexcept { return _tkLiftHeight; }
		[[nodiscard]] float       TkEssencePerSecond() const noexcept { return _tkEssence; }
		[[nodiscard]] float       TkEnergyToDamage() const noexcept { return _tkEnergyToDamage; }
		[[nodiscard]] float       TkEnergyToShove() const noexcept { return _tkEnergyToShove; }
		[[nodiscard]] float       TkMaxDamage() const noexcept { return _tkMaxDamage; }
		[[nodiscard]] bool        TkHurtsCaster() const noexcept { return _tkHurtsCaster; }
		[[nodiscard]] std::uint32_t TkMaxHeld() const noexcept { return _tkMaxHeld; }
		[[nodiscard]] float         TkStiffness() const noexcept { return _tkStiffness; }
		[[nodiscard]] float         TkCrushPerSecond() const noexcept { return _tkCrush; }
		[[nodiscard]] float         TkThrowForce() const noexcept { return _tkThrowForce; }
		[[nodiscard]] float         TkSlamForce() const noexcept { return _tkSlamForce; }
		[[nodiscard]] float         TkOrbitRadius() const noexcept { return _tkOrbitRadius; }
		[[nodiscard]] float         TkOrbitRate() const noexcept { return _tkOrbitRate; }
		[[nodiscard]] float         TkShieldDistance() const noexcept { return _tkShieldDistance; }
		[[nodiscard]] float         TkScatterForce() const noexcept { return _tkScatterForce; }
		[[nodiscard]] float         TkRestrainDrain() const noexcept { return _tkRestrainDrain; }
		[[nodiscard]] float         TkMassToPotential() const noexcept { return _tkMassToPotential; }

		// --- non-lethal / EM knockout ------------------------------------
		//
		// Soft support for Non-Lethal Framework. Stun-tagged kinetics wound
		// ElectromagneticHealth instead of Health and SetUnconscious at zero.
		// NLF is optional: the KO works without it; cuffing is what NLF adds.
		// --- charged runes (payload tag) ---------------------------------
		//
		// Arc_Behavior_ChargedRunes attaches charging glyph nodes to live
		// shots. ChargeRate / MaxCharge / Burst* match the design table.
		// Burst DrawBolts glyph → victims; leftover hops use ChainChance /
		// ChainCap. DischargeType other than Burst and remote detonate are
		// stubbed for later slices.
		[[nodiscard]] bool          ChargedRunesEnabled() const noexcept { return _chargedRunesEnabled; }
		[[nodiscard]] float         ChargedRunesChargeRate() const noexcept { return _chargedRunesChargeRate; }
		[[nodiscard]] float         ChargedRunesMaxCharge() const noexcept { return _chargedRunesMaxCharge; }
		[[nodiscard]] const std::string& ChargedRunesDischargeType() const noexcept { return _chargedRunesDischargeType; }
		[[nodiscard]] float         ChargedRunesBurstRadius() const noexcept { return _chargedRunesBurstRadius; }
		[[nodiscard]] float         ChargedRunesBurstDamageScale() const noexcept { return _chargedRunesBurstDamageScale; }
		[[nodiscard]] float         ChargedRunesChainChance() const noexcept { return _chargedRunesChainChance; }
		[[nodiscard]] std::uint32_t ChargedRunesChainCap() const noexcept { return _chargedRunesChainCap; }
		[[nodiscard]] float         ChargedRunesAutoFailThreshold() const noexcept { return _chargedRunesAutoFailThreshold; }
		[[nodiscard]] float         ChargedRunesUpkeepPerSecond() const noexcept { return _chargedRunesUpkeepPerSecond; }
		[[nodiscard]] std::size_t   ChargedRunesMaxLive() const noexcept { return _chargedRunesMaxLive; }
		[[nodiscard]] float         ChargedRunesConductivityChargeMul() const noexcept { return _chargedRunesConductivityMul; }

		// --- hollow burst (virtual Epic ShotPatch) --------------------------
		//
		// First hostile hit pops a small void AoE for hollowBurstFrac of that
		// hit's damage. Tunables here are the fallback when the ShotPatch
		// omits a frac (patch frac still gates arming).
		[[nodiscard]] bool  HollowBurstEnabled() const noexcept { return _hollowBurstEnabled; }
		[[nodiscard]] float HollowBurstDamageFrac() const noexcept { return _hollowBurstDamageFrac; }
		[[nodiscard]] float HollowBurstRadius() const noexcept { return _hollowBurstRadius; }
		[[nodiscard]] float HollowBurstMaxDamage() const noexcept { return _hollowBurstMaxDamage; }
		[[nodiscard]] bool  HollowBurstHurtsFriendly() const noexcept { return _hollowBurstHurtsFriendly; }

		// --- magitech mech (piloted vehicle, CreatureMount + Essence) -------
		//
		// Magi-Tech Adaptive chassis. Board with CreatureMount; F cycles
		// forms (JSON slots). Q/R/T Fire() existing Conduit modules.
		[[nodiscard]] bool          MagitechMechEnabled() const noexcept { return _magitechMechEnabled; }
		[[nodiscard]] const std::string& MagitechMechFile() const noexcept { return _magitechMechFile; }
		[[nodiscard]] std::uint32_t MagitechMechCycleKey() const noexcept { return _magitechMechCycleKey; }
		[[nodiscard]] std::uint32_t MagitechMechAbility1Key() const noexcept { return _magitechMechAbility1Key; }
		[[nodiscard]] std::uint32_t MagitechMechAbility2Key() const noexcept { return _magitechMechAbility2Key; }
		[[nodiscard]] std::uint32_t MagitechMechAbility3Key() const noexcept { return _magitechMechAbility3Key; }
		// Fraction of post-mitigation hull HP loss applied to the pilot.
		// 0 = sealed cockpit. 1 = player loses the same HP the hull lost.
		[[nodiscard]] float         MagitechMechBleedThrough() const noexcept { return _magitechMechBleedThrough; }
		// While mounted, player O2 / EnvDmg / CO2 are restored; the prevented
		// leak is converted to hull HP (then fBleedThrough can leak it back).
		[[nodiscard]] bool          MagitechMechCockpitSeal() const noexcept { return _magitechMechCockpitSeal; }
		[[nodiscard]] float         MagitechMechO2ToHull() const noexcept { return _magitechMechO2ToHull; }
		[[nodiscard]] float         MagitechMechEnvToHull() const noexcept { return _magitechMechEnvToHull; }
		[[nodiscard]] float         MagitechMechCo2ToHull() const noexcept { return _magitechMechCo2ToHull; }

		// --- pattern echo (virtual Rare compile rule) -----------------------
		//
		// Copies ShotPatch + cheap addSpell graft of the rune directly north
		// (same x, y-1), extraProjectiles capped at ExtraCap (Level 1).
		// Refuses Unique / Mythic / nested Pattern Echo. Not dual-cast fusion.
		[[nodiscard]] bool          PatternEchoEnabled() const noexcept { return _patternEchoEnabled; }
		[[nodiscard]] std::uint32_t PatternEchoExtraCap() const noexcept { return _patternEchoExtraCap; }

		// --- wildmagic (payload tag) ----------------------------------------
		//
		// Arc_Behavior_Wildmagic amplifies Overheat instability, rolls
		// TriggerChaos microbursts, and may mutate Construct::Dump into
		// InstabilityPulse. Not a delivery.
		[[nodiscard]] bool  WildmagicEnabled() const noexcept { return _wildmagicEnabled; }
		[[nodiscard]] float WildmagicInstabilityGain() const noexcept { return _wildmagicInstabilityGain; }
		[[nodiscard]] float WildmagicTriggerChaos() const noexcept { return _wildmagicTriggerChaos; }
		[[nodiscard]] float WildmagicMutationChance() const noexcept { return _wildmagicMutationChance; }
		[[nodiscard]] float WildmagicElementalDriftRate() const noexcept { return _wildmagicElementalDriftRate; }
		[[nodiscard]] float WildmagicEnergyLeakRadius() const noexcept { return _wildmagicEnergyLeakRadius; }
		[[nodiscard]] float WildmagicFriendlyDamage() const noexcept { return _wildmagicFriendlyDamage; }
		[[nodiscard]] bool  WildmagicRiskMode() const noexcept { return _wildmagicRiskMode; }
		[[nodiscard]] float WildmagicChaosBurstScale() const noexcept { return _wildmagicChaosBurstScale; }
		[[nodiscard]] float WildmagicPulseRadius() const noexcept { return _wildmagicPulseRadius; }
		[[nodiscard]] float WildmagicPulseDamageScale() const noexcept { return _wildmagicPulseDamageScale; }

		// --- magitech (payload tag) ------------------------------------------
		//
		// Arc_Behavior_Magitech is Magi-Tech spellshape ShotPatch stacked onto
		// the Echoes of Mystralia base shot (the Conduit grid compile). Not a
		// delivery and not a second spell system. Dual-cast hangs it. Unique
		// Magi-Tech SPELs keep a real delivery plus this tag. Strength is JSON
		// weight × copies on the hex. Physical launcher shells skip Conduit
		// sticky Arm and Mix loadout reagents (cap 3). Three inventory sockets
		// fill first; hex dual-cast fills leftovers. uSphereKey toggles bouncing
		// sphere vs grenade. uFuseKey cycles impact / timer / proximity on the
		// existing shell. While Arc_Weap_Conduit or a KW_MagitechCaster gun
		// (wand / staff / orb / device) is equipped (not the launcher),
		// G and keys 1–N socket Magi-Tech spellshape SPELs onto the live shot
		// (wand/orb/device = stones.slots; staff = stones.staffSlots). Dual-cast
		// hex still hangs extras.
		// sModifiers is the JSON
		// next to MadScience.dll (Data/SFSE/Plugins/MadScience/MagiTechModifiers.json).
		[[nodiscard]] bool MagitechEnabled() const noexcept { return _magitechEnabled; }
		[[nodiscard]] const std::string& MagitechModifiers() const noexcept { return _magitechModifiers; }
		[[nodiscard]] bool MagitechConsumeSockets() const noexcept { return _magitechConsumeSockets; }
		[[nodiscard]] std::uint32_t MagitechSocketKey() const noexcept { return _magitechSocketKey; }
		[[nodiscard]] std::uint32_t MagitechSphereKey() const noexcept { return _magitechSphereKey; }
		[[nodiscard]] std::uint32_t MagitechFuseKey() const noexcept { return _magitechFuseKey; }

		// --- hydra (payload tag) ---------------------------------------------
		//
		// Arc_Behavior_Hydra grows extra heads of the same delivery on impact
		// / construct break / kill / overcharge / potential threshold.
		// Heads are mini-turrets of that spell (same mesh/material). The HAZD
		// is the turret shell, not a reskin. Not a delivery. Not Cluster.
		[[nodiscard]] bool          HydraEnabled() const noexcept { return _hydraEnabled; }
		[[nodiscard]] std::uint32_t HydraHeadCount() const noexcept { return _hydraHeadCount; }
		[[nodiscard]] float         HydraHeadStrength() const noexcept { return _hydraHeadStrength; }
		[[nodiscard]] float         HydraArcaneCostMul() const noexcept { return _hydraArcaneCostMul; }
		[[nodiscard]] float         HydraInstabilityGain() const noexcept { return _hydraInstabilityGain; }
		[[nodiscard]] float         HydraSpreadAngle() const noexcept { return _hydraSpreadAngle; }
		[[nodiscard]] std::uint32_t HydraMaxGeneration() const noexcept { return _hydraMaxGeneration; }
		[[nodiscard]] std::size_t   HydraMaxLiveHeads() const noexcept { return _hydraMaxLiveHeads; }
		[[nodiscard]] const std::string& HydraPattern() const noexcept { return _hydraPattern; }
		[[nodiscard]] float         HydraFriendlyDamage() const noexcept { return _hydraFriendlyDamage; }
		[[nodiscard]] float         HydraCascadeDelay() const noexcept { return _hydraCascadeDelay; }
		[[nodiscard]] float         HydraSeekRange() const noexcept { return _hydraSeekRange; }
		[[nodiscard]] float         HydraThresholdPotential() const noexcept { return _hydraThresholdPotential; }
		[[nodiscard]] bool          HydraMutate() const noexcept { return _hydraMutate; }
		[[nodiscard]] float         HydraElementalDrift() const noexcept { return _hydraElementalDrift; }
		[[nodiscard]] float         HydraVelocityDrift() const noexcept { return _hydraVelocityDrift; }

		// --- cluster bomb (payload tag) ------------------------------------
		//
		// Arc_Behavior_ClusterBomb divides remaining PE/AR/durability into
		// sub-munitions on impact / break. Not Hydra. Not Flight Cluster.
		[[nodiscard]] bool          ClusterBombEnabled() const noexcept { return _clusterBombEnabled; }
		[[nodiscard]] std::uint32_t ClusterBombSubCount() const noexcept { return _clusterBombSubCount; }
		[[nodiscard]] float         ClusterBombSubStrength() const noexcept { return _clusterBombSubStrength; }
		[[nodiscard]] float         ClusterBombScatterImpulse() const noexcept { return _clusterBombScatterImpulse; }
		[[nodiscard]] float         ClusterBombInstabilityGain() const noexcept { return _clusterBombInstabilityGain; }
		[[nodiscard]] float         ClusterBombSpreadAngle() const noexcept { return _clusterBombSpreadAngle; }
		[[nodiscard]] std::uint32_t ClusterBombMaxGeneration() const noexcept { return _clusterBombMaxGeneration; }
		[[nodiscard]] std::size_t   ClusterBombMaxLiveSubs() const noexcept { return _clusterBombMaxLiveSubs; }
		[[nodiscard]] const std::string& ClusterBombPattern() const noexcept { return _clusterBombPattern; }
		[[nodiscard]] float         ClusterBombFriendlyDamage() const noexcept { return _clusterBombFriendlyDamage; }
		[[nodiscard]] float         ClusterBombSeekRange() const noexcept { return _clusterBombSeekRange; }
		[[nodiscard]] float         ClusterBombChainChance() const noexcept { return _clusterBombChainChance; }
		[[nodiscard]] float         ClusterBombCascadeDelay() const noexcept { return _clusterBombCascadeDelay; }
		[[nodiscard]] float         ClusterBombThresholdPotential() const noexcept { return _clusterBombThresholdPotential; }
		[[nodiscard]] float         ClusterBombArcaneCostMul() const noexcept { return _clusterBombArcaneCostMul; }

		// --- piercing (payload tag) -----------------------------------------
		//
		// Arc_Behavior_Piercing: hits do not stop the projectile. Distinct
		// from Flight/Saw Arc_Behavior_Pierce. Audio is a filter, not a bank.
		[[nodiscard]] bool          PiercingEnabled() const noexcept { return _piercingEnabled; }
		[[nodiscard]] bool          PiercingRiskMode() const noexcept { return _piercingRiskMode; }
		[[nodiscard]] float         PiercingPenetrationDepth() const noexcept { return _piercingPenetrationDepth; }
		[[nodiscard]] float         PiercingArmorIgnore() const noexcept { return _piercingArmorIgnore; }
		[[nodiscard]] float         PiercingEnergyRetention() const noexcept { return _piercingEnergyRetention; }
		[[nodiscard]] std::uint32_t PiercingMultiHitCap() const noexcept { return _piercingMultiHitCap; }
		[[nodiscard]] float         PiercingRicochetChance() const noexcept { return _piercingRicochetChance; }
		[[nodiscard]] float         PiercingFriendlyDamage() const noexcept { return _piercingFriendlyDamage; }
		[[nodiscard]] float         PiercingInstabilityGain() const noexcept { return _piercingInstabilityGain; }
		[[nodiscard]] bool          PiercingExitBurst() const noexcept { return _piercingExitBurst; }

		// --- forking (payload tag) ------------------------------------------
		//
		// Arc_Behavior_Forking: live shot splits into children of the same
		// spell. Divides PE/AR/durability (not Hydra PayGrow). Mid-flight
		// timer / proximity are the signature. Audio/visual are filters.
		[[nodiscard]] bool          ForkingEnabled() const noexcept { return _forkingEnabled; }
		[[nodiscard]] bool          ForkingRiskMode() const noexcept { return _forkingRiskMode; }
		[[nodiscard]] std::uint32_t ForkingHeadCount() const noexcept { return _forkingHeadCount; }
		[[nodiscard]] float         ForkingHeadStrength() const noexcept { return _forkingHeadStrength; }
		[[nodiscard]] float         ForkingEnergyRetention() const noexcept { return _forkingEnergyRetention; }
		[[nodiscard]] float         ForkingArcaneCostMul() const noexcept { return _forkingArcaneCostMul; }
		[[nodiscard]] float         ForkingInstabilityGain() const noexcept { return _forkingInstabilityGain; }
		[[nodiscard]] float         ForkingSpreadAngle() const noexcept { return _forkingSpreadAngle; }
		[[nodiscard]] std::uint32_t ForkingMaxGeneration() const noexcept { return _forkingMaxGeneration; }
		[[nodiscard]] std::size_t   ForkingMaxLiveHeads() const noexcept { return _forkingMaxLiveHeads; }
		[[nodiscard]] const std::string& ForkingPattern() const noexcept { return _forkingPattern; }
		[[nodiscard]] const std::string& ForkingSplitCondition() const noexcept { return _forkingSplitCondition; }
		[[nodiscard]] float         ForkingSplitDelay() const noexcept { return _forkingSplitDelay; }
		[[nodiscard]] float         ForkingProximityRange() const noexcept { return _forkingProximityRange; }
		[[nodiscard]] float         ForkingFriendlyDamage() const noexcept { return _forkingFriendlyDamage; }
		[[nodiscard]] float         ForkingSeekRange() const noexcept { return _forkingSeekRange; }
		[[nodiscard]] float         ForkingThresholdPotential() const noexcept { return _forkingThresholdPotential; }

		// --- splitter (payload tag) -----------------------------------------
		//
		// Arc_Behavior_Splitter: distance mitosis of a live shot.
		// Default two equal halves (mirrored cleavage). Four children
		// use the orthogonal lattice. E_child = 1/N. Not Forking, not
		// ClusterBomb, not Twining.
		[[nodiscard]] bool          SplitterEnabled() const noexcept { return _splitterEnabled; }
		[[nodiscard]] bool          SplitterRiskMode() const noexcept { return _splitterRiskMode; }
		[[nodiscard]] bool          SplitterCascade() const noexcept { return _splitterCascade; }
		[[nodiscard]] bool          SplitterChildPierce() const noexcept { return _splitterChildPierce; }
		[[nodiscard]] bool          SplitterChildSeek() const noexcept { return _splitterChildSeek; }
		[[nodiscard]] bool          SplitterBurst() const noexcept { return _splitterBurst; }
		[[nodiscard]] std::uint32_t SplitterSplitCount() const noexcept { return _splitterSplitCount; }
		[[nodiscard]] float         SplitterEnergyShare() const noexcept { return _splitterEnergyShare; }
		[[nodiscard]] float         SplitterVelocityRetention() const noexcept { return _splitterVelocityRetention; }
		[[nodiscard]] float         SplitterArcaneCostMul() const noexcept { return _splitterArcaneCostMul; }
		[[nodiscard]] float         SplitterInstabilityGain() const noexcept { return _splitterInstabilityGain; }
		[[nodiscard]] float         SplitterSpreadAngle() const noexcept { return _splitterSpreadAngle; }
		[[nodiscard]] std::uint32_t SplitterMaxGeneration() const noexcept { return _splitterMaxGeneration; }
		[[nodiscard]] std::size_t   SplitterMaxLiveChildren() const noexcept { return _splitterMaxLiveChildren; }
		[[nodiscard]] const std::string& SplitterPattern() const noexcept { return _splitterPattern; }
		[[nodiscard]] const std::string& SplitterSplitCondition() const noexcept { return _splitterSplitCondition; }
		[[nodiscard]] float         SplitterSplitDelay() const noexcept { return _splitterSplitDelay; }
		[[nodiscard]] float         SplitterSplitDistance() const noexcept { return _splitterSplitDistance; }
		[[nodiscard]] float         SplitterProximityRange() const noexcept { return _splitterProximityRange; }
		[[nodiscard]] float         SplitterFriendlyDamage() const noexcept { return _splitterFriendlyDamage; }
		[[nodiscard]] float         SplitterSeekRange() const noexcept { return _splitterSeekRange; }

		// --- devouring chaos (payload tag / consumption trigger) ------------
		//
		// Arc_Behavior_DevouringChaos: the live shot becomes a consumption
		// field. Pulls hostiles, eats other plugin rounds, converts to
		// ChaosCharge, mutates, then collapses. Not Wildmagic, not DimRift,
		// not Field Well. Allies are never consumed.
		[[nodiscard]] bool  DevouringChaosEnabled() const noexcept { return _devouringChaosEnabled; }
		[[nodiscard]] bool  DevouringChaosRiskMode() const noexcept { return _devouringChaosRiskMode; }
		[[nodiscard]] float DevouringChaosRadius() const noexcept { return _devouringChaosRadius; }
		[[nodiscard]] float DevouringChaosPullStrength() const noexcept { return _devouringChaosPullStrength; }
		[[nodiscard]] float DevouringChaosChargeGain() const noexcept { return _devouringChaosChargeGain; }
		[[nodiscard]] float DevouringChaosMutationThreshold() const noexcept { return _devouringChaosMutationThreshold; }
		[[nodiscard]] float DevouringChaosCollapseThreshold() const noexcept { return _devouringChaosCollapseThreshold; }
		[[nodiscard]] float DevouringChaosDuration() const noexcept { return _devouringChaosDuration; }
		[[nodiscard]] float DevouringChaosArcaneCostMul() const noexcept { return _devouringChaosArcaneCostMul; }
		[[nodiscard]] float DevouringChaosInstabilityGain() const noexcept { return _devouringChaosInstabilityGain; }
		[[nodiscard]] float DevouringChaosFriendlyDamage() const noexcept { return _devouringChaosFriendlyDamage; }
		[[nodiscard]] std::size_t DevouringChaosMaxLive() const noexcept { return _devouringChaosMaxLive; }
		[[nodiscard]] const std::string& DevouringChaosConditions() const noexcept { return _devouringChaosConditions; }

		// --- seeking (payload tag) ------------------------------------------
		//
		// Arc_Behavior_Seeking: lock cone + angular steering on any ranged
		// delivery. Distinct from Arc_Behavior_Homing (Flight/Saw shape).
		// Audio/visual are filters. No unique HAZD.
		[[nodiscard]] bool  SeekingEnabled() const noexcept { return _seekingEnabled; }
		[[nodiscard]] const std::string& SeekingMode() const noexcept { return _seekingMode; }
		[[nodiscard]] const std::string& SeekingPriority() const noexcept { return _seekingPriority; }
		[[nodiscard]] float SeekingLockConeAngle() const noexcept { return _seekingLockConeAngle; }
		[[nodiscard]] float SeekingLockRadius() const noexcept { return _seekingLockRadius; }
		[[nodiscard]] float SeekingTurnRate() const noexcept { return _seekingTurnRate; }
		[[nodiscard]] float SeekingEnergyCostPerTurn() const noexcept { return _seekingEnergyCostPerTurn; }
		[[nodiscard]] float SeekingLockPersistence() const noexcept { return _seekingLockPersistence; }
		[[nodiscard]] float SeekingInstabilityGain() const noexcept { return _seekingInstabilityGain; }
		[[nodiscard]] std::uint32_t SeekingMaxHops() const noexcept { return _seekingMaxHops; }
		[[nodiscard]] float SeekingLeadTime() const noexcept { return _seekingLeadTime; }
		[[nodiscard]] bool  SeekingLockPulse() const noexcept { return _seekingLockPulse; }

		// --- lobbing grenade (payload tag) ---------------------------------
		//
		// Arc_Behavior_LobbingGrenade: high-arc ballistic fuse on any ranged
		// shot. Not a delivery. Overlay keeps the parent mesh; trigger SPELs
		// throw a segmented-link container. Hits peel links; the compressed
		// spell stays held while enough remain, or the fuse dumps it.
		[[nodiscard]] bool          LobbingGrenadeEnabled() const noexcept { return _lobbingGrenadeEnabled; }
		[[nodiscard]] float         LobbingGrenadeLaunchAngle() const noexcept { return _lobbingGrenadeLaunchAngle; }
		[[nodiscard]] float         LobbingGrenadeThrowForce() const noexcept { return _lobbingGrenadeThrowForce; }
		[[nodiscard]] const std::string& LobbingGrenadeDetonationMode() const noexcept { return _lobbingGrenadeDetonationMode; }
		[[nodiscard]] float         LobbingGrenadePayloadStrength() const noexcept { return _lobbingGrenadePayloadStrength; }
		[[nodiscard]] float         LobbingGrenadeFuseTime() const noexcept { return _lobbingGrenadeFuseTime; }
		[[nodiscard]] float         LobbingGrenadeGravityFactor() const noexcept { return _lobbingGrenadeGravityFactor; }
		[[nodiscard]] float         LobbingGrenadeProximityRange() const noexcept { return _lobbingGrenadeProximityRange; }
		[[nodiscard]] bool          LobbingGrenadeBounce() const noexcept { return _lobbingGrenadeBounce; }
		[[nodiscard]] std::uint32_t LobbingGrenadeBounces() const noexcept { return _lobbingGrenadeBounces; }
		[[nodiscard]] float         LobbingGrenadeRestitution() const noexcept { return _lobbingGrenadeRestitution; }
		[[nodiscard]] float         LobbingGrenadeInstabilityGain() const noexcept { return _lobbingGrenadeInstabilityGain; }
		[[nodiscard]] float         LobbingGrenadeRuptureInstability() const noexcept { return _lobbingGrenadeRuptureInstability; }
		[[nodiscard]] float         LobbingGrenadeWaterDamp() const noexcept { return _lobbingGrenadeWaterDamp; }
		[[nodiscard]] float         LobbingGrenadeMetalAmp() const noexcept { return _lobbingGrenadeMetalAmp; }
		[[nodiscard]] float         LobbingGrenadeCorpseAmp() const noexcept { return _lobbingGrenadeCorpseAmp; }
		[[nodiscard]] std::size_t   LobbingGrenadeMaxLive() const noexcept { return _lobbingGrenadeMaxLive; }
		[[nodiscard]] std::uint32_t LobbingGrenadeLinks() const noexcept { return _lobbingGrenadeLinks; }
		[[nodiscard]] std::uint32_t LobbingGrenadeMinLinksHold() const noexcept { return _lobbingGrenadeMinLinksHold; }
		[[nodiscard]] float         LobbingGrenadeLinkHitCooldown() const noexcept { return _lobbingGrenadeLinkHitCooldown; }

		// --- gravity matrix (payload tag / field overlay) -------------------
		//
		// Arc_Behavior_GravityMatrix: overlays a programmable gravity field
		// on a spell instance. Attract / Repel / Nullify / Spin / Shear.
		// Not CellG (ARC::Gravity) and not Field Well. Allies are never
		// yanked unless Risk Mode is on. Audio/visual are filters.
		[[nodiscard]] bool  GravityMatrixEnabled() const noexcept { return _gravityMatrixEnabled; }
		[[nodiscard]] bool  GravityMatrixRiskMode() const noexcept { return _gravityMatrixRiskMode; }
		[[nodiscard]] bool  GravityMatrixHurtsCaster() const noexcept { return _gravityMatrixHurtsCaster; }
		[[nodiscard]] const std::string& GravityMatrixMode() const noexcept { return _gravityMatrixMode; }
		[[nodiscard]] const std::string& GravityMatrixPattern() const noexcept { return _gravityMatrixPattern; }
		[[nodiscard]] float GravityMatrixRadius() const noexcept { return _gravityMatrixRadius; }
		[[nodiscard]] float GravityMatrixStrength() const noexcept { return _gravityMatrixStrength; }
		[[nodiscard]] float GravityMatrixDuration() const noexcept { return _gravityMatrixDuration; }
		[[nodiscard]] float GravityMatrixEnergyCostMul() const noexcept { return _gravityMatrixEnergyCostMul; }
		[[nodiscard]] float GravityMatrixInstabilityGain() const noexcept { return _gravityMatrixInstabilityGain; }
		[[nodiscard]] float GravityMatrixOverloadThreshold() const noexcept { return _gravityMatrixOverloadThreshold; }
		[[nodiscard]] float GravityMatrixMassRef() const noexcept { return _gravityMatrixMassRef; }
		[[nodiscard]] std::size_t GravityMatrixMaxLive() const noexcept { return _gravityMatrixMaxLive; }
		[[nodiscard]] const std::string& GravityMatrixConditions() const noexcept { return _gravityMatrixConditions; }

		// --- spirally (payload tag / helix overlay) -------------------------
		//
		// Arc_Behavior_Spirally: helical trajectory on any ranged delivery.
		// Not Arc_Behavior_Spiral (Flight/Saw shape) and not Spiral Cold.
		// Audio/visual are filters. No unique HAZD.
		[[nodiscard]] bool  SpirallyEnabled() const noexcept { return _spirallyEnabled; }
		[[nodiscard]] const std::string& SpirallyMode() const noexcept { return _spirallyMode; }
		[[nodiscard]] float SpirallySpinRate() const noexcept { return _spirallySpinRate; }
		[[nodiscard]] float SpirallyRadius() const noexcept { return _spirallyRadius; }
		[[nodiscard]] float SpirallyForwardMul() const noexcept { return _spirallyForwardMul; }
		[[nodiscard]] float SpirallyEnergyPerMeter() const noexcept { return _spirallyEnergyPerMeter; }
		[[nodiscard]] float SpirallyEnergyCostMul() const noexcept { return _spirallyEnergyCostMul; }
		[[nodiscard]] float SpirallyInstabilityGain() const noexcept { return _spirallyInstabilityGain; }
		// Mild lifetime / size while Spirally is armed (not a separate Common rune).
		[[nodiscard]] float SpirallyLifeAdd() const noexcept { return _spirallyLifeAdd; }
		[[nodiscard]] float SpirallyLifeScale() const noexcept { return _spirallyLifeScale; }

		// --- twining (payload tag / dual-path braid) ------------------------
		//
		// Arc_Behavior_Twining: two strands around a shared centerline.
		// Not Spirally, not Flight Spiral, not Forking/Splitter/Hydra.
		// Audio/visual are filters. No unique HAZD. fRadius is meters.
		[[nodiscard]] bool  TwiningEnabled() const noexcept { return _twiningEnabled; }
		[[nodiscard]] const std::string& TwiningMode() const noexcept { return _twiningMode; }
		[[nodiscard]] float TwiningRadius() const noexcept { return _twiningRadius; }
		[[nodiscard]] float TwiningRate() const noexcept { return _twiningRate; }
		[[nodiscard]] float TwiningShare() const noexcept { return _twiningShare; }
		[[nodiscard]] float TwiningPhaseDeg() const noexcept { return _twiningPhaseDeg; }
		[[nodiscard]] float TwiningResonance() const noexcept { return _twiningResonance; }
		[[nodiscard]] float TwiningWidow() const noexcept { return _twiningWidow; }
		[[nodiscard]] float TwiningInstabilityGain() const noexcept { return _twiningInstabilityGain; }

		// --- energy leach (payload tag / harvest + slow field) --------------
		//
		// Arc_Behavior_EnergyLeach: on hit, convert kinetic + residual arcane
		// into PotentialEnergy and open a viscous slow field. Not a delivery.
		// Audio/visual are filters. No unique HAZD.
		[[nodiscard]] bool  EnergyLeachEnabled() const noexcept { return _energyLeachEnabled; }
		[[nodiscard]] bool  EnergyLeachRiskMode() const noexcept { return _energyLeachRiskMode; }
		[[nodiscard]] bool  EnergyLeachHurtsCaster() const noexcept { return _energyLeachHurtsCaster; }
		[[nodiscard]] float EnergyLeachHarvestKinetic() const noexcept { return _energyLeachHarvestKinetic; }
		[[nodiscard]] float EnergyLeachHarvestArcane() const noexcept { return _energyLeachHarvestArcane; }
		[[nodiscard]] float EnergyLeachSlowRadius() const noexcept { return _energyLeachSlowRadius; }
		[[nodiscard]] float EnergyLeachSlowStrength() const noexcept { return _energyLeachSlowStrength; }
		[[nodiscard]] float EnergyLeachFeedbackCap() const noexcept { return _energyLeachFeedbackCap; }
		[[nodiscard]] float EnergyLeachDecayTime() const noexcept { return _energyLeachDecayTime; }
		[[nodiscard]] float EnergyLeachKineticToPE() const noexcept { return _energyLeachKineticToPE; }
		[[nodiscard]] float EnergyLeachMinSpeed() const noexcept { return _energyLeachMinSpeed; }
		[[nodiscard]] float EnergyLeachCooldown() const noexcept { return _energyLeachCooldown; }
		[[nodiscard]] float EnergyLeachDiminish() const noexcept { return _energyLeachDiminish; }
		[[nodiscard]] float EnergyLeachInstabilityGain() const noexcept { return _energyLeachInstabilityGain; }
		[[nodiscard]] float EnergyLeachOxygenCost() const noexcept { return _energyLeachOxygenCost; }
		[[nodiscard]] std::size_t   EnergyLeachMaxLive() const noexcept { return _energyLeachMaxLive; }
		[[nodiscard]] std::uint32_t EnergyLeachMaxHits() const noexcept { return _energyLeachMaxHits; }

		// --- storm (spell trigger / localized weather field) ----------------
		//
		// Arc_Behavior_Storm: hanging weather trigger (Mini Twister class).
		// Socket OnImpact / OnBreak / OnTimer; root tap no-ops. Dual-cast
		// hangs it. Not Mini Twister, Magnetic Twister, Gravity Matrix,
		// Field Well, Shadow Vortex, or Groundburst. Audio/visual are
		// filters. No unique HAZD.
		[[nodiscard]] bool          StormEnabled() const noexcept { return _stormEnabled; }
		[[nodiscard]] bool          StormRiskMode() const noexcept { return _stormRiskMode; }
		[[nodiscard]] bool          StormHurtsCaster() const noexcept { return _stormHurtsCaster; }
		[[nodiscard]] float         StormRadius() const noexcept { return _stormRadius; }
		[[nodiscard]] float         StormDuration() const noexcept { return _stormDuration; }
		[[nodiscard]] float         StormPulseInterval() const noexcept { return _stormPulseInterval; }
		[[nodiscard]] float         StormPulseDamage() const noexcept { return _stormPulseDamage; }
		[[nodiscard]] std::uint32_t StormStrikeCount() const noexcept { return _stormStrikeCount; }
		[[nodiscard]] float         StormWindForce() const noexcept { return _stormWindForce; }
		[[nodiscard]] float         StormDebuffSlow() const noexcept { return _stormDebuffSlow; }
		[[nodiscard]] float         StormDebuffDuration() const noexcept { return _stormDebuffDuration; }
		[[nodiscard]] float         StormAetherCostMod() const noexcept { return _stormAetherCostMod; }
		[[nodiscard]] float         StormInstabilityPerSecond() const noexcept { return _stormInstabilityPerSecond; }
		[[nodiscard]] float         StormInstabilityGain() const noexcept { return _stormInstabilityGain; }
		[[nodiscard]] float         StormChaosVariance() const noexcept { return _stormChaosVariance; }
		[[nodiscard]] float         StormHitCooldown() const noexcept { return _stormHitCooldown; }
		[[nodiscard]] float         StormEnergyCostMul() const noexcept { return _stormEnergyCostMul; }
		[[nodiscard]] std::size_t   StormMaxLive() const noexcept { return _stormMaxLive; }
		[[nodiscard]] const std::string& StormCastMode() const noexcept { return _stormCastMode; }

		// --- groundburst (payload tag / terrain AOE dump) -------------------
		//
		// Arc_Behavior_Groundburst: live shot that strikes terrain converts
		// into an AOE dump at that point and stops travelling. Actor hits
		// do not convert. Not Cluster Bomb, Nova, Hollow Burst, Storm, or
		// Bloom. Audio/visual are filters. No unique HAZD.
		[[nodiscard]] bool  GroundburstEnabled() const noexcept { return _groundburstEnabled; }
		[[nodiscard]] bool  GroundburstRiskMode() const noexcept { return _groundburstRiskMode; }
		[[nodiscard]] bool  GroundburstHurtsCaster() const noexcept { return _groundburstHurtsCaster; }
		[[nodiscard]] float GroundburstRadius() const noexcept { return _groundburstRadius; }
		[[nodiscard]] float GroundburstDamageMul() const noexcept { return _groundburstDamageMul; }
		[[nodiscard]] float GroundburstInstabilityGain() const noexcept { return _groundburstInstabilityGain; }
		[[nodiscard]] float GroundburstResidueSeconds() const noexcept { return _groundburstResidueSeconds; }
		[[nodiscard]] std::size_t GroundburstMaxLive() const noexcept { return _groundburstMaxLive; }
		[[nodiscard]] const std::string& GroundburstFalloff() const noexcept { return _groundburstFalloff; }

		// --- rat swarm (kinematic energy-gel seeker delivery) ----------------
		//
		// Arc_Behavior_RatSwarm: root-tap Fire()s a pool of tiny seekers.
		// Metres in INI. Extra emitters fatten count via sqrt
		// and split LastCost. sCastMode = cone | stream | spray.
		[[nodiscard]] bool          RatSwarmEnabled() const noexcept { return _ratSwarmEnabled; }
		[[nodiscard]] bool          RatSwarmHurtsCaster() const noexcept { return _ratSwarmHurtsCaster; }
		[[nodiscard]] bool          RatSwarmDeathBurst() const noexcept { return _ratSwarmDeathBurst; }
		[[nodiscard]] float         RatSwarmMass() const noexcept { return _ratSwarmMass; }
		[[nodiscard]] float         RatSwarmSpeed() const noexcept { return _ratSwarmSpeed; }
		[[nodiscard]] float         RatSwarmRadius() const noexcept { return _ratSwarmRadius; }
		[[nodiscard]] float         RatSwarmTurnRate() const noexcept { return _ratSwarmTurn; }
		[[nodiscard]] float         RatSwarmSeekRange() const noexcept { return _ratSwarmSeek; }
		[[nodiscard]] float         RatSwarmLife() const noexcept { return _ratSwarmLife; }
		[[nodiscard]] float         RatSwarmBiteDamage() const noexcept { return _ratSwarmBiteDamage; }
		[[nodiscard]] float         RatSwarmBiteCooldown() const noexcept { return _ratSwarmBiteCd; }
		[[nodiscard]] float         RatSwarmLaunchHeight() const noexcept { return _ratSwarmLaunchHeight; }
		[[nodiscard]] float         RatSwarmSeparation() const noexcept { return _ratSwarmSeparation; }
		[[nodiscard]] float         RatSwarmConeSpread() const noexcept { return _ratSwarmConeSpread; }
		[[nodiscard]] float         RatSwarmStreamSpread() const noexcept { return _ratSwarmStreamSpread; }
		[[nodiscard]] float         RatSwarmSpraySpread() const noexcept { return _ratSwarmSpraySpread; }
		[[nodiscard]] std::uint32_t RatSwarmConeCount() const noexcept { return _ratSwarmConeCount; }
		[[nodiscard]] std::uint32_t RatSwarmStreamCount() const noexcept { return _ratSwarmStreamCount; }
		[[nodiscard]] std::uint32_t RatSwarmSprayCount() const noexcept { return _ratSwarmSprayCount; }
		[[nodiscard]] std::size_t   RatSwarmMaxLive() const noexcept { return _ratSwarmMaxLive; }
		[[nodiscard]] const std::string& RatSwarmCastMode() const noexcept { return _ratSwarmCastMode; }

		// --- shadowphase (payload tag / dimensional flicker) ----------------
		//
		// Arc_Behavior_Shadowphase: live shot swaps Phased Out / Phased In.
		// Out ghosts geometry (ProcessImpacts + Drive, never UpdateImpl).
		// In collides and deals damage. Not Piercing, not Dim Rift, not Cloak,
		// not Shadow Vortex. Audio/visual are filters. No unique HAZD.
		[[nodiscard]] bool          ShadowphaseEnabled() const noexcept { return _shadowphaseEnabled; }
		[[nodiscard]] bool          ShadowphaseRiskMode() const noexcept { return _shadowphaseRiskMode; }
		[[nodiscard]] bool          ShadowphaseHurtsCaster() const noexcept { return _shadowphaseHurtsCaster; }
		[[nodiscard]] bool          ShadowphasePhaseInPulse() const noexcept { return _shadowphasePhaseInPulse; }
		[[nodiscard]] float         ShadowphasePeriod() const noexcept { return _shadowphasePeriod; }
		[[nodiscard]] float         ShadowphaseDuty() const noexcept { return _shadowphaseDuty; }
		[[nodiscard]] float         ShadowphaseJitter() const noexcept { return _shadowphaseJitter; }
		[[nodiscard]] float         ShadowphaseFade() const noexcept { return _shadowphaseFade; }
		[[nodiscard]] float         ShadowphaseAetherCost() const noexcept { return _shadowphaseAetherCost; }
		[[nodiscard]] float         ShadowphaseInstabilityPerSecond() const noexcept { return _shadowphaseInstabilityPerSecond; }
		[[nodiscard]] float         ShadowphaseInstabilityGain() const noexcept { return _shadowphaseInstabilityGain; }
		[[nodiscard]] float         ShadowphaseOxygenCost() const noexcept { return _shadowphaseOxygenCost; }
		[[nodiscard]] float         ShadowphaseMaxOutDistance() const noexcept { return _shadowphaseMaxOutDistance; }
		[[nodiscard]] float         ShadowphaseHitCooldown() const noexcept { return _shadowphaseHitCooldown; }
		[[nodiscard]] float         ShadowphaseArmorIgnore() const noexcept { return _shadowphaseArmorIgnore; }
		[[nodiscard]] float         ShadowphaseRefund() const noexcept { return _shadowphaseRefund; }
		[[nodiscard]] float         ShadowphaseRiftSeed() const noexcept { return _shadowphaseRiftSeed; }
		[[nodiscard]] std::uint32_t ShadowphaseMaxCount() const noexcept { return _shadowphaseMaxCount; }
		[[nodiscard]] std::size_t   ShadowphaseMaxLive() const noexcept { return _shadowphaseMaxLive; }
		[[nodiscard]] const std::string& ShadowphaseWall() const noexcept { return _shadowphaseWall; }

		// --- catch projectile (spell trigger / intercept field) -------------
		//
		// Arc_Behavior_CatchProjectile: hanging micro-rift that grabs incoming
		// Flight rounds and hostile TES projectiles. Root tap no-ops.
		// Audio/visual are filters. No unique HAZD.
		[[nodiscard]] bool  CatchProjectileEnabled() const noexcept { return _catchProjectileEnabled; }
		[[nodiscard]] float CatchProjectileRadius() const noexcept { return _catchProjectileRadius; }
		[[nodiscard]] float CatchProjectileMaxMass() const noexcept { return _catchProjectileMaxMass; }
		[[nodiscard]] float CatchProjectileMomentumLimit() const noexcept { return _catchProjectileMomentumLimit; }
		[[nodiscard]] float CatchProjectileConversion() const noexcept { return _catchProjectileConversion; }
		[[nodiscard]] float CatchProjectileHoldDuration() const noexcept { return _catchProjectileHoldDuration; }
		[[nodiscard]] float CatchProjectileOxygenCost() const noexcept { return _catchProjectileOxygenCost; }
		[[nodiscard]] float CatchProjectileInstabilityGain() const noexcept { return _catchProjectileInstabilityGain; }
		[[nodiscard]] const std::string& CatchProjectileRelease() const noexcept { return _catchProjectileRelease; }
		[[nodiscard]] const std::string& CatchProjectileOverload() const noexcept { return _catchProjectileOverload; }
		[[nodiscard]] std::size_t   CatchProjectileMaxLive() const noexcept { return _catchProjectileMaxLive; }
		[[nodiscard]] std::uint32_t CatchProjectileMaxCaught() const noexcept { return _catchProjectileMaxCaught; }

		// --- reflect energy (spell trigger / immediate parry) -------------
		//
		// Arc_Behavior_ReflectEnergy: intercept → convert → reflect. Not
		// CatchProjectile (no stasis hold). Root tap no-ops.
		[[nodiscard]] bool  ReflectEnergyEnabled() const noexcept { return _reflectEnergyEnabled; }
		[[nodiscard]] float ReflectEnergyRadius() const noexcept { return _reflectEnergyRadius; }
		[[nodiscard]] float ReflectEnergyMaxMass() const noexcept { return _reflectEnergyMaxMass; }
		[[nodiscard]] float ReflectEnergyMomentumThreshold() const noexcept { return _reflectEnergyMomentumThreshold; }
		[[nodiscard]] float ReflectEnergyConversion() const noexcept { return _reflectEnergyConversion; }
		[[nodiscard]] float ReflectEnergyPotentialReturn() const noexcept { return _reflectEnergyPotentialReturn; }
		[[nodiscard]] float ReflectEnergyDelay() const noexcept { return _reflectEnergyDelay; }
		[[nodiscard]] float ReflectEnergyOxygenCost() const noexcept { return _reflectEnergyOxygenCost; }
		[[nodiscard]] float ReflectEnergyInstabilityGain() const noexcept { return _reflectEnergyInstabilityGain; }
		[[nodiscard]] const std::string& ReflectEnergyMode() const noexcept { return _reflectEnergyMode; }
		[[nodiscard]] const std::string& ReflectEnergyVectorMode() const noexcept { return _reflectEnergyVectorMode; }
		[[nodiscard]] std::size_t   ReflectEnergyMaxLive() const noexcept { return _reflectEnergyMaxLive; }
		[[nodiscard]] std::uint32_t ReflectEnergyMaxPending() const noexcept { return _reflectEnergyMaxPending; }

		// --- blast nova (hanging trigger) ---------------------------------
		//
		// INI-only trigger, not a SPEL. Kind `nova` (and nova-kill / nova-broken
		// / nova-delay / nova-overcharge) waits on the matching condition, then
		// the hanging form is payload on an expanding shell at LastHit.
		[[nodiscard]] bool          NovaEnabled() const noexcept { return _novaEnabled; }
		[[nodiscard]] float         NovaRadius() const noexcept { return _novaRadius; }
		[[nodiscard]] float         NovaStartRadius() const noexcept { return _novaStartRadius; }
		[[nodiscard]] float         NovaSpeed() const noexcept { return _novaSpeed; }
		[[nodiscard]] float         NovaDamageScale() const noexcept { return _novaDamageScale; }
		[[nodiscard]] float         NovaMaxDamage() const noexcept { return _novaMaxDamage; }
		[[nodiscard]] float         NovaImpulseForce() const noexcept { return _novaImpulseForce; }
		[[nodiscard]] const std::string& NovaFalloff() const noexcept { return _novaFalloff; }
		[[nodiscard]] const std::string& NovaShape() const noexcept { return _novaShape; }
		[[nodiscard]] float         NovaConeAngle() const noexcept { return _novaConeAngle; }
		[[nodiscard]] float         NovaRingInner() const noexcept { return _novaRingInner; }
		[[nodiscard]] std::uint32_t NovaPulseRings() const noexcept { return _novaPulseRings; }
		[[nodiscard]] float         NovaCascadeDecay() const noexcept { return _novaCascadeDecay; }
		[[nodiscard]] std::uint32_t NovaMaxChain() const noexcept { return _novaMaxChain; }
		[[nodiscard]] float         NovaFriendlyDamage() const noexcept { return _novaFriendlyDamage; }
		[[nodiscard]] float         NovaFriendlyImpulse() const noexcept { return _novaFriendlyImpulse; }
		[[nodiscard]] bool          NovaHurtsCaster() const noexcept { return _novaHurtsCaster; }
		[[nodiscard]] std::size_t   NovaMaxLive() const noexcept { return _novaMaxLive; }
		[[nodiscard]] float         NovaInstability() const noexcept { return _novaInstability; }

		// --- NPC / companion / xeno casters --------------------------------
		//
		// Kit is a text string (template id or compact JSON). Give() writes it
		// onto the actor; [CasterTemplates] is the default when nothing has
		// been given yet. Xenos in this plugin (Myconidra, Hydromeycel,
		// IronShell, SporeFlier) wire through species keywords + Editor IDs.
		[[nodiscard]] bool        CastersEnabled() const noexcept { return _castersEnabled; }
		[[nodiscard]] const std::string& CasterKeyword() const noexcept { return _casterKeyword; }
		[[nodiscard]] const std::string& XenoKeyword() const noexcept { return _xenoKeyword; }
		[[nodiscard]] const std::vector<std::string>& XenoKeywords() const noexcept { return _xenoKeywords; }
		[[nodiscard]] const std::string& DefaultCasterTemplate() const noexcept { return _defaultCasterTemplate; }
		[[nodiscard]] const std::string& DefaultXenoTemplate() const noexcept { return _defaultXenoTemplate; }
		[[nodiscard]] float       XenoInterval() const noexcept { return _xenoInterval; }
		[[nodiscard]] std::uint32_t MaxLiveCasters() const noexcept { return _maxLiveCasters; }
		[[nodiscard]] float       CasterRegen() const noexcept { return _casterRegen; }
		[[nodiscard]] const std::unordered_map<std::string, std::string>& CasterTemplates() const noexcept
		{
			return _casterTemplates;
		}

		[[nodiscard]] bool                       NonLethalEnabled() const noexcept { return _nlEnabled; }
		[[nodiscard]] bool                       NonLethalRequireFramework() const noexcept { return _nlRequireFramework; }
		[[nodiscard]] bool                       NonLethalRestrainStuns() const noexcept { return _nlRestrainStuns; }
		[[nodiscard]] bool                       NonLethalZeroOverflow() const noexcept { return _nlZeroOverflow; }
		[[nodiscard]] float                      NonLethalEMScale() const noexcept { return _nlEMScale; }
		[[nodiscard]] float                      NonLethalKnockoutFloor() const noexcept { return _nlKnockoutFloor; }
		[[nodiscard]] const std::vector<std::string>& NonLethalStunSpells() const noexcept { return _nlStunSpells; }

		// --- radiation (ENV meter) ----------------------------------------
		//
		// Entropy rad clones ENV_DMG_Radiation_AppliedSpell_Generic_Effect
		// so CastSpell hits EnvDmg with ENV_EnvDamageType_Radiation and
		// BGSRadiationDamageEvent fires. Irradiate-tagged kinetics drain
		// soak then EnvDmg instead of Health.
		[[nodiscard]] bool  RadEnabled() const noexcept { return _radEnabled; }
		[[nodiscard]] float RadScale() const noexcept { return _radScale; }

		// --- timed ward ---
		//
		// A short native window that catches incoming shot energy and sends it
		// back. The window and the health sample both run on the SFSE frame
		// tick; Papyrus is not in that loop, because a script timer is already
		// late by the time the health has been taken.
		//
		// fAbsorb is how much health the plate can restore (and therefore
		// return) this window. Extra emitters scale that linearly and the
		// window as sqrt. fRedirect is the fraction of caught energy sent
		// back -- 1.0 returns what hit you, which is the honest default.
		[[nodiscard]] bool  WardEnabled() const noexcept { return _wardEnabled; }
		[[nodiscard]] float WardWindow() const noexcept { return _wardWindow; }
		[[nodiscard]] float WardWindowMin() const noexcept { return _wardWindowMin; }
		[[nodiscard]] float WardWindowMax() const noexcept { return _wardWindowMax; }
		[[nodiscard]] float WardAbsorb() const noexcept { return _wardAbsorb; }
		[[nodiscard]] float WardMagnitudeRef() const noexcept { return _wardMagnitudeRef; }
		[[nodiscard]] float WardRedirect() const noexcept { return _wardRedirect; }
		[[nodiscard]] float WardMaxReturn() const noexcept { return _wardMaxReturn; }
		[[nodiscard]] float WardShovePerDamage() const noexcept { return _wardShovePerDamage; }
		[[nodiscard]] float WardReturnRange() const noexcept { return _wardReturnRange; }
		[[nodiscard]] float WardPayloadCooldown() const noexcept { return _wardPayloadCooldown; }
		[[nodiscard]] bool  WardHoldOnIronSights() const noexcept { return _wardHoldOnSights; }
		[[nodiscard]] float WardHoldEssencePerSecond() const noexcept { return _wardHoldEssence; }
		[[nodiscard]] const std::string& WardShader() const noexcept { return _wardShader; }

		// --- cloak (TES CloakEffect leftover) -----------------------------
		//
		// A shroud that rides the caster. TES CloakEffect applies spell
		// magnitude to whoever enters an aura; combat here is guns, so that
		// pipeline would cook nobody. Kinetic DPS plus dual-cast payloads on
		// a tick interval. Iron sights hold it open (concentration leftover).
		[[nodiscard]] bool  CloakEnabled() const noexcept { return _cloakEnabled; }
		[[nodiscard]] float CloakRadius() const noexcept { return _cloakRadius; }
		[[nodiscard]] float CloakDuration() const noexcept { return _cloakDuration; }
		[[nodiscard]] float CloakTickInterval() const noexcept { return _cloakTickInterval; }
		[[nodiscard]] float CloakPower() const noexcept { return _cloakPower; }
		[[nodiscard]] float CloakEnergyToDamage() const noexcept { return _cloakEnergyToDamage; }
		[[nodiscard]] float CloakMaxDamage() const noexcept { return _cloakMaxDamage; }
		[[nodiscard]] float CloakEssencePerSecond() const noexcept { return _cloakEssence; }
		[[nodiscard]] bool  CloakHoldOnIronSights() const noexcept { return _cloakHoldOnSights; }
		[[nodiscard]] float CloakHoldEssencePerSecond() const noexcept { return _cloakHoldEssence; }

		// --- boostpack dash (archetype 48) --------------------------------
		//
		// Native BoostpackEffect as a delivery. Dash-cast along aim;
		// iron sights hold a hover-beam. High/low-g dampening AVs scale
		// thrust. BoostpackFuel drains only when the actor has some.
		[[nodiscard]] bool  BoostEnabled() const noexcept { return _boostEnabled; }
		[[nodiscard]] float BoostDuration() const noexcept { return _boostDuration; }
		[[nodiscard]] float BoostThrust() const noexcept { return _boostThrust; }
		[[nodiscard]] float BoostDashRange() const noexcept { return _boostDashRange; }
		[[nodiscard]] float BoostWakeRadius() const noexcept { return _boostWakeRadius; }
		[[nodiscard]] float BoostBeamRange() const noexcept { return _boostBeamRange; }
		[[nodiscard]] float BoostBeamRadius() const noexcept { return _boostBeamRadius; }
		[[nodiscard]] float BoostTickInterval() const noexcept { return _boostTickInterval; }
		[[nodiscard]] float BoostPower() const noexcept { return _boostPower; }
		[[nodiscard]] float BoostEnergyToDamage() const noexcept { return _boostEnergyToDamage; }
		[[nodiscard]] float BoostMaxDamage() const noexcept { return _boostMaxDamage; }
		[[nodiscard]] float BoostEssencePerSecond() const noexcept { return _boostEssence; }
		[[nodiscard]] bool  BoostHoldOnIronSights() const noexcept { return _boostHoldOnSights; }
		[[nodiscard]] float BoostHoldEssencePerSecond() const noexcept { return _boostHoldEssence; }
		[[nodiscard]] float BoostFuelPerSecond() const noexcept { return _boostFuelPerSecond; }
		[[nodiscard]] float BoostHighGDamp() const noexcept { return _boostHighGDamp; }
		[[nodiscard]] float BoostLowGDamp() const noexcept { return _boostLowGDamp; }
		[[nodiscard]] float BoostSlamHeight() const noexcept { return _boostSlamHeight; }
		[[nodiscard]] float BoostSlamRadius() const noexcept { return _boostSlamRadius; }

		// --- flora (ResetFlora 51 / DropResources 52) ---------------------
		//
		// Field.cpp only walks Actors. This module walks FLOR. Regrow is
		// Eternal Harvest's engine verb; extract is Elemental Blast's (the
		// only vanilla archetype-52 MGEF). Radius/range also take
		// PlanetContext::FloraScale().
		[[nodiscard]] bool         FloraEnabled() const noexcept { return _floraEnabled; }
		[[nodiscard]] float        FloraFieldRadius() const noexcept { return _floraFieldRadius; }
		[[nodiscard]] float        FloraFieldDuration() const noexcept { return _floraFieldDuration; }
		[[nodiscard]] float        FloraTickInterval() const noexcept { return _floraTickInterval; }
		[[nodiscard]] float        FloraBeamRange() const noexcept { return _floraBeamRange; }
		[[nodiscard]] float        FloraBeamRadius() const noexcept { return _floraBeamRadius; }
		[[nodiscard]] float        FloraBeamDuration() const noexcept { return _floraBeamDuration; }
		[[nodiscard]] float        FloraBeamMinDuration() const noexcept { return _floraBeamMinDuration; }
		[[nodiscard]] bool         FloraHoldToChannel() const noexcept { return _floraHoldToChannel; }
		[[nodiscard]] float        FloraCooldown() const noexcept { return _floraCooldown; }
		[[nodiscard]] std::uint32_t FloraMaxPerTick() const noexcept { return _floraMaxPerTick; }
		[[nodiscard]] std::size_t  FloraMaxZones() const noexcept { return _floraMaxZones; }
		[[nodiscard]] float        FloraAbundanceWeight() const noexcept { return _floraAbundanceWeight; }
		[[nodiscard]] float        FloraResourceSpeedRef() const noexcept { return _floraResourceSpeedRef; }

		// --- slow time (TES SlowTimeEffect leftover) ----------------------
		//
		// A bubble that rides the caster and scales plugin dt. TES
		// SlowTimeEffect writes the calendar clock; wrapping it would desync
		// Havok. Hostiles in the radius walk slow; Flight rounds and Motion
		// carries crawl. Iron sights hold it open (concentration leftover).
		[[nodiscard]] bool  SlowTimeEnabled() const noexcept { return _slowTimeEnabled; }
		[[nodiscard]] float SlowTimeRadius() const noexcept { return _slowTimeRadius; }
		[[nodiscard]] float SlowTimeDuration() const noexcept { return _slowTimeDuration; }
		[[nodiscard]] float SlowTimeTickInterval() const noexcept { return _slowTimeTickInterval; }
		[[nodiscard]] float SlowTimeScale() const noexcept { return _slowTimeScale; }
		[[nodiscard]] float SlowTimeMinScale() const noexcept { return _slowTimeMinScale; }
		[[nodiscard]] float SlowTimePower() const noexcept { return _slowTimePower; }
		[[nodiscard]] float SlowTimeEssencePerSecond() const noexcept { return _slowTimeEssence; }
		[[nodiscard]] bool  SlowTimeHoldOnIronSights() const noexcept { return _slowTimeHoldOnSights; }
		[[nodiscard]] float SlowTimeHoldEssencePerSecond() const noexcept { return _slowTimeHoldEssence; }

		// --- hex library --------------------------------------------------
		//
		// Combat is two hexes (live + stored). uSlots is how many library
		// banks exist so the editor can park extra grids. Saved layouts are
		// not bound to keys -- 1-8 / F-keys would hot-swap a packed fuse pair
		// in combat. Apply from the OSF list or a JSON file.
		[[nodiscard]] std::uint32_t LoadoutSlots() const noexcept { return _loadoutSlots; }
		[[nodiscard]] bool          FavoriteHotkeys() const noexcept { return false; }
		[[nodiscard]] bool          StealFavoriteKeys() const noexcept { return false; }

		// Leftover [TemplateHotkeys] INI slots. Never stolen; ApplyTemplate
		// from the list/file is the only combat-legal dump.
		static constexpr std::size_t kTemplateHotkeySlots = 4;

		[[nodiscard]] bool TemplateHotkeysEnabled() const noexcept { return false; }
		[[nodiscard]] bool TemplateHotkeysSteal() const noexcept { return false; }
		[[nodiscard]] bool TemplateHotkeysRequireEquipped() const noexcept
		{
			return _templateHotkeysRequireEquipped;
		}
		[[nodiscard]] std::uint32_t TemplateHotkeyCode(std::size_t a_slot) const noexcept
		{
			return a_slot < kTemplateHotkeySlots ? _templateHotkeyCodes[a_slot] : 0;
		}
		[[nodiscard]] const std::string& TemplateHotkeyId(std::size_t a_slot) const noexcept
		{
			static const std::string empty;
			return a_slot < kTemplateHotkeySlots ? _templateHotkeyIds[a_slot] : empty;
		}
		[[nodiscard]] bool TemplateHotkeyPersonal(std::size_t a_slot) const noexcept
		{
			return a_slot < kTemplateHotkeySlots && _templateHotkeyPersonal[a_slot];
		}

		// --- contextual template auto-load --------------------------------
		//
		// Distinct from F8 suggestions, which generate layouts from the live
		// grid. This applies an existing tagged template when the world
		// context changes: location / ship, equipped suit, or (on drawing the
		// Conduit, if the grid is not dirty) dominant school affinity.
		// Optional v1 field `autoload` { zones, suits, schools }.
		[[nodiscard]] bool  AutoLoadEnabled() const noexcept { return _autoLoadEnabled; }
		[[nodiscard]] bool  AutoLoadOnZone() const noexcept { return _autoLoadOnZone; }
		[[nodiscard]] bool  AutoLoadOnSuit() const noexcept { return _autoLoadOnSuit; }
		[[nodiscard]] bool  AutoLoadOnSchoolAffinity() const noexcept { return _autoLoadOnSchool; }
		[[nodiscard]] bool  AutoLoadRequireEquipped() const noexcept { return _autoLoadRequireEquipped; }
		[[nodiscard]] float AutoLoadCooldown() const noexcept { return _autoLoadCooldown; }

		// --- construct integrity ------------------------------------------
		//
		// Durability of a live spell instance, and the conversion of leftover
		// essence + stored physics energy into a blast when it snaps or when
		// the loadout is swapped out from under it. Matter is not deleted.
		[[nodiscard]] bool  ConstructEnabled() const noexcept { return _constructEnabled; }
		[[nodiscard]] bool  ConstructSwapReleases() const noexcept { return _constructSwapReleases; }
		[[nodiscard]] float ConstructDurabilityPerEssence() const noexcept { return _constructDurPerEssence; }
		[[nodiscard]] float ConstructDurabilityPerMass() const noexcept { return _constructDurPerMass; }
		[[nodiscard]] float ConstructTriggerStress() const noexcept { return _constructTriggerStress; }
		[[nodiscard]] float ConstructTensionStress() const noexcept { return _constructTensionStress; }
		[[nodiscard]] float ConstructArcaneToDamage() const noexcept { return _constructArcaneToDamage; }
		[[nodiscard]] float ConstructPotentialToDamage() const noexcept { return _constructPotentialToDamage; }
		[[nodiscard]] float ConstructSetDamageShare() const noexcept { return _constructSetDamageShare; }
		[[nodiscard]] float ConstructMinBlast() const noexcept { return _constructMinBlast; }
		[[nodiscard]] float ConstructBlastRadius() const noexcept { return _constructBlastRadius; }
		[[nodiscard]] float ConstructRadiusPerDamage() const noexcept { return _constructRadiusPerDamage; }
		[[nodiscard]] float ConstructBlastRadiusMax() const noexcept { return _constructBlastRadiusMax; }
		[[nodiscard]] float ConstructShovePerDamage() const noexcept { return _constructShovePerDamage; }
		[[nodiscard]] bool  ConstructHurtsCaster() const noexcept { return _constructHurtsCaster; }
		[[nodiscard]] float ConstructArcaneCap() const noexcept { return _constructArcaneCap; }
		[[nodiscard]] float ConstructPotentialCap() const noexcept { return _constructPotentialCap; }
		[[nodiscard]] const std::string& ConstructObject() const noexcept { return _constructObject; }

		// Claim a nearby world prop as the spell instance instead of always
		// PlaceAtMe'ing Arc_ACTI_Construct. DEST is still the break API;
		// ownership is the plugin's — claimed refs are never Delete()'d.
		[[nodiscard]] bool  ConstructAdoptWorld() const noexcept { return _constructAdoptWorld; }
		[[nodiscard]] float ConstructAdoptRange() const noexcept { return _constructAdoptRange; }
		[[nodiscard]] float ConstructAdoptMinRadius() const noexcept { return _constructAdoptMinRadius; }
		[[nodiscard]] float ConstructAdoptMaxRadius() const noexcept { return _constructAdoptMaxRadius; }
		[[nodiscard]] bool  ConstructAdoptPreferDest() const noexcept { return _constructAdoptPreferDest; }
		[[nodiscard]] bool  ConstructAdoptRequireDest() const noexcept { return _constructAdoptRequireDest; }
		[[nodiscard]] const std::string& ConstructAdoptShader() const noexcept { return _constructAdoptShader; }

		// --- native motion --------------------------------------------------
		//
		// How a push is delivered. bNative carries the body in the plugin,
		// integrating the velocity an impulse implies and placing the actor
		// each frame; off, every push goes back to the Papyrus Havok call.
		//
		// The rest are the integrator's terms. Drag and gravity make a long
		// throw genuinely weaker; fMinSpeed is when the push is spent and the
		// body goes back to the engine; fMaxStep caps a single frame so a
		// dropped frame cannot fling anyone through the level.
		[[nodiscard]] bool  MotionNative() const noexcept { return _motionNative; }
		[[nodiscard]] bool  MotionAffectsPlayer() const noexcept { return _motionAffectsPlayer; }
		[[nodiscard]] float MotionDrag() const noexcept { return _motionDrag; }
		[[nodiscard]] float MotionGravity() const noexcept { return _motionGravity; }
		[[nodiscard]] float MotionMaxSeconds() const noexcept { return _motionMaxSeconds; }
		[[nodiscard]] float MotionMinSpeed() const noexcept { return _motionMinSpeed; }
		[[nodiscard]] float MotionMaxSpeed() const noexcept { return _motionMaxSpeed; }
		[[nodiscard]] float MotionMaxStep() const noexcept { return _motionMaxStep; }

		// Collision test. The integrator asks for a position and reads back
		// where the body actually got to; a shortfall past the larger of these
		// two means something was in the way. The fraction matters because the
		// tolerable shortfall scales with how far the frame was trying to move.
		[[nodiscard]] float MotionStopTolerance() const noexcept { return _motionStopTolerance; }
		[[nodiscard]] float MotionStopFraction() const noexcept { return _motionStopFraction; }

		// Speed one point of PushActorAway force stood for, so callers that
		// already compute that number keep meaning what they meant.
		[[nodiscard]] float MotionShoveSpeed() const noexcept { return _motionShoveSpeed; }

		[[nodiscard]] std::size_t MotionMaxBodies() const noexcept { return _motionMaxBodies; }

		// --- planet context -------------------------------------------------
		//
		// Same SPEL, magnitude scaled by local g / atmosphere / pressure /
		// temperature. Gravity is TESObjectREFR::GetGravityScale. Climate is
		// a Papyrus sample of Planet natives. Off, every scale is 1.
		[[nodiscard]] bool  PlanetEnabled() const noexcept { return _planetEnabled; }
		[[nodiscard]] float PlanetGravityRef() const noexcept { return _planetGravityRef; }
		[[nodiscard]] float PlanetPressureRef() const noexcept { return _planetPressureRef; }
		[[nodiscard]] float PlanetTempRef() const noexcept { return _planetTempRef; }
		[[nodiscard]] float PlanetScaleMin() const noexcept { return _planetScaleMin; }
		[[nodiscard]] float PlanetScaleMax() const noexcept { return _planetScaleMax; }
		[[nodiscard]] float PlanetWellGravityWeight() const noexcept { return _planetWellWeight; }
		[[nodiscard]] float PlanetBlastVacuum() const noexcept { return _planetBlastVacuum; }
		[[nodiscard]] float PlanetBlastHigh() const noexcept { return _planetBlastHigh; }
		[[nodiscard]] float PlanetBeamVacuum() const noexcept { return _planetBeamVacuum; }
		[[nodiscard]] float PlanetBeamHigh() const noexcept { return _planetBeamHigh; }
		[[nodiscard]] float PlanetDragVacuum() const noexcept { return _planetDragVacuum; }
		[[nodiscard]] float PlanetDragHigh() const noexcept { return _planetDragHigh; }
		[[nodiscard]] float PlanetHeatO2() const noexcept { return _planetHeatO2; }
		[[nodiscard]] float PlanetHeatHot() const noexcept { return _planetHeatHot; }
		[[nodiscard]] float PlanetHeatCold() const noexcept { return _planetHeatCold; }
		[[nodiscard]] float PlanetHeatVacuum() const noexcept { return _planetHeatVacuum; }
		[[nodiscard]] float PlanetFrostCold() const noexcept { return _planetFrostCold; }
		[[nodiscard]] float PlanetFrostHot() const noexcept { return _planetFrostHot; }
		[[nodiscard]] float PlanetShockVacuum() const noexcept { return _planetShockVacuum; }
		[[nodiscard]] float PlanetShockThick() const noexcept { return _planetShockThick; }
		[[nodiscard]] float PlanetTempHotC() const noexcept { return _planetTempHotC; }
		[[nodiscard]] float PlanetTempColdC() const noexcept { return _planetTempColdC; }

		// --- record tuning --------------------------------------------------
		//
		// Runtime writes onto PROJ and HAZD records, so a projectile's speed or
		// a hazard's radius can be retuned without rebuilding the ESM.
		//
		// sPrefix is a safety rail, not a convenience. These writes land on the
		// *loaded form*, which every consumer in the running game shares, so a
		// stray entry naming a vanilla record would silently retune the base
		// game for the session. Only Editor IDs starting with the prefix are
		// touched, which keeps the blast radius inside this mod's own records.
		[[nodiscard]] bool               RecordsEnabled() const noexcept { return _recordsEnabled; }
		[[nodiscard]] const std::string& RecordsPrefix() const noexcept { return _recordsPrefix; }

		[[nodiscard]] const std::vector<RecordTweak>& ProjectileTweaks() const noexcept { return _projTweaks; }
		[[nodiscard]] const std::vector<RecordTweak>& HazardTweaks() const noexcept { return _hazardTweaks; }

		// Per-instance projectile patches, keyed by modifier/trigger name.
		[[nodiscard]] bool LiveProjectileEnabled() const noexcept { return _liveProjectileEnabled; }
		[[nodiscard]] const std::vector<ShotPatchDef>& ShotPatches() const noexcept { return _shotPatches; }
		[[nodiscard]] const ShotPatchDef*              FindShotPatch(std::string_view a_name) const;

		// Workbench OMODs reused as spell-gun parts. Caps live here; the
		// adapter (Parts.cpp) maps live instance stats + these rows.
		[[nodiscard]] bool          PartsEnabled() const noexcept { return _partsEnabled; }
		[[nodiscard]] bool          PartsRefuseOverComplex() const noexcept { return _partsRefuseOverComplex; }
		[[nodiscard]] float         PartsMaxConeDegrees() const noexcept { return _partsMaxCone; }
		[[nodiscard]] float         PartsMaxThroughput() const noexcept { return _partsMaxThroughput; }
		[[nodiscard]] std::uint32_t PartsMaxCompiledMods() const noexcept { return _partsMaxCompiledMods; }
		[[nodiscard]] float         PartsMaxTransfer() const noexcept { return _partsMaxTransfer; }
		[[nodiscard]] float         PartsMaxHeatMult() const noexcept { return _partsMaxHeatMult; }
		[[nodiscard]] float         PartsMinOxygenFactor() const noexcept { return _partsMinOxygen; }
		[[nodiscard]] float         PartsMaxRecoil() const noexcept { return _partsMaxRecoil; }
		[[nodiscard]] std::uint32_t PartsMaxProjectiles() const noexcept { return _partsMaxProjectiles; }
		[[nodiscard]] std::uint32_t PartsMaxLiveProjectiles() const noexcept { return _partsMaxLiveProjectiles; }
		[[nodiscard]] float         PartsMaxVent() const noexcept { return _partsMaxVent; }
		[[nodiscard]] float         PartsFeedbackCap() const noexcept { return _partsFeedbackCap; }
		[[nodiscard]] float         PartsMaxOvercharge() const noexcept { return _partsMaxOvercharge; }
		[[nodiscard]] float         PartsRangeRef() const noexcept { return _partsRangeRef; }
		[[nodiscard]] float         PartsRoFRef() const noexcept { return _partsRoFRef; }
		[[nodiscard]] float         PartsMagRef() const noexcept { return _partsMagRef; }
		[[nodiscard]] float         PartsDamageRef() const noexcept { return _partsDamageRef; }
		[[nodiscard]] float         PartsOxygenRef() const noexcept { return _partsOxygenRef; }
		[[nodiscard]] float         PartsReloadRef() const noexcept { return _partsReloadRef; }
		[[nodiscard]] const std::vector<PartModDef>& PartMods() const noexcept { return _partMods; }
		[[nodiscard]] const PartModDef*              FindPartMod(std::string_view a_editorID) const;

		// Gun-projectile bounce via the grenade impact path. Independent of
		// Flight's actor-hop bounce; restitution is clamped to 1.0.
		[[nodiscard]] bool          RicochetEnabled() const noexcept { return _ricochetEnabled; }
		[[nodiscard]] std::uint32_t RicochetBounces() const noexcept { return _ricochetBounces; }
		[[nodiscard]] float         RicochetRestitution() const noexcept { return _ricochetRestitution; }

		// Barrel chamber: multi / wide shots stay packed in the bore, then
		// grow to full size and spread as they leave. Visual and contact
		// radius both follow the same ramp.
		[[nodiscard]] bool  ChamberEnabled() const noexcept { return _chamberEnabled; }
		[[nodiscard]] float ChamberBoreRadius() const noexcept { return _chamberBoreRadius; }
		[[nodiscard]] float ChamberGrowDistance() const noexcept { return _chamberGrowDistance; }
		[[nodiscard]] float ChamberMinScale() const noexcept { return _chamberMinScale; }
		[[nodiscard]] float ChamberWallClearance() const noexcept { return _chamberWallClearance; }
		[[nodiscard]] float ChamberGap() const noexcept { return _chamberGap; }
		[[nodiscard]] float ChamberWideThreshold() const noexcept { return _chamberWideThreshold; }
		[[nodiscard]] float ChamberProxyRadius() const noexcept { return _chamberProxyRadius; }

		// Bolts allowed in the air at once, so a held trigger cannot fill the
		// tracking list.
		[[nodiscard]] std::size_t BloomMaxInFlight() const noexcept { return _bloomMaxInFlight; }

		// Detonation visuals, picked by blast radius. Audiovisual only -- the
		// records carry no damage or force, because the plugin applies both.
		[[nodiscard]] float              BloomMediumRadius() const noexcept { return _bloomMediumRadius; }
		[[nodiscard]] float              BloomLargeRadius() const noexcept { return _bloomLargeRadius; }
		[[nodiscard]] const std::string& BloomExplosionSmall() const noexcept { return _bloomExplSmall; }
		[[nodiscard]] const std::string& BloomExplosionMedium() const noexcept { return _bloomExplMedium; }
		[[nodiscard]] const std::string& BloomExplosionLarge() const noexcept { return _bloomExplLarge; }

		// Impact damage: what a body in flight does when it stops.
		[[nodiscard]] bool  ImpactEnabled() const noexcept { return _impactEnabled; }
		[[nodiscard]] float ImpactTrackSeconds() const noexcept { return _impactTrackSeconds; }
		[[nodiscard]] float ImpactMinSpeed() const noexcept { return _impactMinSpeed; }
		[[nodiscard]] float ImpactDecelFraction() const noexcept { return _impactDecelFraction; }
		[[nodiscard]] float ImpactMaxDamage() const noexcept { return _impactMaxDamage; }
		[[nodiscard]] float ImpactRadius() const noexcept { return _impactRadius; }
		[[nodiscard]] float ImpactTransferShare() const noexcept { return _impactTransferShare; }
		[[nodiscard]] float ImpactFallShare() const noexcept { return _impactFallShare; }
		[[nodiscard]] float ImpactTeleportDistance() const noexcept { return _impactTeleportDistance; }
		[[nodiscard]] bool  ImpactHurtsCaster() const noexcept { return _impactHurtsCaster; }

		// True when this Editor ID is already a form, element payload, or
		// modifier add/override, so discovery does not double-register it.
		[[nodiscard]] bool KnowsSpell(std::string_view a_editorID) const;

		void AppendForm(FormDef a_def);
		void AppendElement(ElementDef a_def);
		void AppendModifier(ModifierDef a_def);

	private:
		Config() = default;

		void LoadForms();
		void LoadElements();
		void LoadModifiers();
		void LoadTriggers();
		void LoadShotPatches();
		void LoadPartMods();
		void LoadEssenceSources();
		void LoadRecordTweaks();
		// Legacy-unit keys (70 u/m) -> metres. Runs once, at the end of Load.
		void ConvertLegacyUnits();
		bool _legacyUnitsConverted{ false };

		std::vector<FormDef>     _forms;
		std::vector<ElementDef>  _elements;
		std::vector<ModifierDef> _modifiers;
		std::vector<TriggerDef>  _triggers;
		std::uint32_t            _modifierSlots{ 2 };
		float                    _defaultFormLife{ 4.0f };
		float                    _staticMarkLife{ 6.0f };

		std::string                 _rankAV{ "Arc_AV_ConduitRank" };
		std::uint32_t               _playerRankOverride{ 0 };
		std::vector<float>          _rankCapacities{ 250.0f, 420.0f, 750.0f, 1250.0f, 2100.0f };
		std::vector<std::uint32_t>  _rankMaxNodes{ 4, 5, 6, 8, 10 };
		bool                        _enforceCapacity{ true };
		bool                        _enforceNodeCap{ true };
		std::uint32_t               _nodeCeiling{ 12 };

		bool          _dualEnabled{ true };
		std::uint32_t _modifierKey{ 258 };   // middle mouse button
		std::uint32_t _switchKey{ 0x2C };    // Z
		bool          _suppressSwitchKey{ true };
		float         _fusionHold{ 0.35f };
		float         _tapSeconds{ 0.30f };
		float         _fusionCapacityBonus{ 1.5f };
		std::uint32_t _minFusionRank{ 3 };
		float         _fusionEssencePerCapacity{ 0.15f };
		std::uint32_t _fusionAmmoCost{ 2 };

		bool          _spellPagesEnabled{ true };
		bool          _suppressPageKeys{ true };
		std::uint32_t _pageKeyUp{ 0x11 };    // W
		std::uint32_t _pageKeyLeft{ 0x1E };  // A
		std::uint32_t _pageKeyDown{ 0x1F };  // S
		std::uint32_t _pageKeyRight{ 0x20 }; // D
		std::size_t   _pageBankOffense{ 0 };
		std::size_t   _pageBankUtility{ 1 };
		std::size_t   _pageBankChaos{ 2 };
		bool          _pageOxygenTax{ true };
		float         _pageSwapO2{ 0.008f };
		float         _pageRapidSwapO2{ 0.015f };
		float         _pageMidCastSwapO2{ 0.022f };
		float         _pageInstabilitySwapO2{ 0.010f };
		float         _pageChaosSwapO2{ 0.035f };
		float         _pageLoadSwapO2{ 0.006f };
		float         _pageHydraSwapO2{ 0.004f };
		float         _pageClusterSwapO2{ 0.004f };
		float         _pageSeekingSwapO2{ 0.003f };
		float         _pageGrenadeSwapO2{ 0.004f };
		float         _pageSplitterSwapO2{ 0.005f };
		float         _pageMagmaSwapO2{ 0.004f };
		float         _pageGravityMatrixSwapO2{ 0.012f };
		float         _pageSpirallySwapO2{ 0.004f };
		float         _pageTwiningSwapO2{ 0.004f };
		float         _pageEnergyLeachSwapO2{ 0.006f };
		float         _pageShadowphaseSwapO2{ 0.008f };
		float         _pageRapidWindow{ 0.05f };
		float         _pageStrainedO2{ 0.70f };
		float         _pageHypoxicO2{ 0.40f };
		float         _pageCriticalO2{ 0.15f };
		float         _pageLockoutRelease{ 0.22f };
		float         _pageStrainedDelay{ 0.033f };
		float         _pageHypoxicDelay{ 0.050f };
		float         _pageStrainedInstability{ 0.06f };
		float         _pageHypoxicInstability{ 0.18f };
		float         _pageCriticalInstability{ 0.32f };
		float         _pageHypoxicEssenceMul{ 1.25f };
		float         _pageCriticalEssenceMul{ 1.45f };
		float         _pageCriticalSpeed{ 0.72f };
		float         _pageCueSeconds{ 2.2f };
		float         _pageBlackoutSeconds{ 0.55f };

		bool  _overheatEnabled{ true };
		float _heatPerCapacity{ 0.22f };
		float _normalHeatFraction{ 0.0f };
		float _maxHeat{ 100.0f };
		float _heatDecay{ 7.0f };
		float _heatDecayDelay{ 1.5f };
		float _searFraction{ 0.75f };
		float _searDamage{ 4.0f };
		float _overheatDamage{ 25.0f };
		float _restartFraction{ 0.35f };
		float _instabilityThreshold{ 0.70f };
		float _instabilityAtCapacity{ 0.30f };
		float _misfireHeat{ 15.0f };

		bool        _discoverEnabled{ true };
		std::string _discoverPrefix{ "Arc_Spell_" };
		std::string _elementPrefix{ "Arc_Elem_" };
		std::string _modifierPrefix{ "Arc_Mod_" };
		std::string _runeKeyword{ "Arc_Rune" };
		std::string _elementKeyword{ "Arc_Element" };
		std::string _modifierKeyword{ "Arc_Modifier" };
		float         _discoverCost{ 12.0f };
		float         _discoverModCostMult{ 1.35f };

		float         _hostileRange{ 2500.0f };
		float         _minCastInterval{ 0.25f };
		float         _chainHookRange{ 1800.0f };
		float         _chainJumpRange{ 900.0f };
		std::uint32_t _chainMaxLinks{ 4 };

		float _chainStiffness{ 0.9f };
		float _chainMaxSpeed{ 900.0f };
		// Calibrated so one chain at its rated speed is a solid hit rather than
		// a kill: 1/2 * 80 * 900^2 * 2.5e-6 is about 81 health. Stacking is then
		// free to be dramatic, since it grows as the square and runs into
		// fMaxDamage rather than into absurdity.
		float _chainEnergyToDamage{ 0.0000025f };
		float _chainDefaultMass{ 80.0f };
		bool  _chainNewtonReaction{ true };
		float _chainStackEfficiency{ 1.0f };
		float _chainLaunchShare{ 0.25f };

		bool  _tetherEnabled{ true };
		float _tetherDuration{ 10.0f };
		float _tetherBreakRange{ 2600.0f };
		bool  _reelOnIronSights{ true };
		float _reelInterval{ 0.1f };
		float _reelStiffness{ 1.6f };
		// The same rated speed as the chain -- it is the same chain. Reeling is
		// harsher because it accelerates faster and keeps pulling, not because
		// the tether suddenly holds more.
		float _reelMaxSpeed{ 900.0f };
		float _reelStopRange{ 180.0f };
		float _reelEssencePerSecond{ 4.0f };
		bool  _reelRagdoll{ true };

		bool        _tetherShaders{ true };
		std::string _hookedShader{ "Arc_EFSH_Hooked" };
		std::string _reelShader{ "Arc_EFSH_Reel" };

		bool        _bloomEnabled{ true };
		float       _bloomEnergy{ 240.0f };
		float       _bloomRadius{ 180.0f };
		float       _bloomMaxRadius{ 900.0f };
		float       _bloomExpandRate{ 220.0f };
		float       _bloomDecayTime{ 0.85f };
		float       _bloomSpeed{ 1900.0f };
		float       _bloomMaxRange{ 4000.0f };
		float       _bloomLaunchHeight{ 100.0f };
		float       _bloomEnergyToDamage{ 0.55f };
		float       _bloomEnergyToShove{ 0.02f };
		float       _bloomMaxDamage{ 300.0f };
		bool        _bloomHurtsCaster{ false };
		float       _bloomFizzleFraction{ 0.12f };
		std::size_t _bloomMaxInFlight{ 8 };

		bool        _liquidEnabled{ true };
		float       _liquidSpeed{ 1600.0f };
		float       _liquidGravity{ 980.0f };
		float       _liquidMaxRange{ 3200.0f };
		float       _liquidHitRadius{ 90.0f };
		float       _liquidMergeRadius{ 70.0f };
		float       _liquidEnergyToDamage{ 0.45f };
		float       _liquidEnergyToShove{ 0.018f };
		float       _liquidMaxDamage{ 220.0f };
		bool        _liquidHurtsCaster{ false };
		float       _liquidStreamDuration{ 0.85f };
		float       _liquidStreamInterval{ 0.12f };
		float       _liquidStreamRange{ 1400.0f };
		std::size_t _liquidMaxGlobs{ 16 };
		std::size_t _liquidMaxStreams{ 4 };

		bool          _hydroEnabled{ true };
		float         _hydroJetSpeed{ 4.8f };
		std::uint32_t _hydroJetCount{ 64 };
		std::uint32_t _hydroWaveCount{ 96 };
		float         _hydroVortexTime{ 2.4f };
		float         _hydroHitRadius{ 160.0f };
		float         _hydroSoak{ 0.45f };
		float         _hydroMaxDamage{ 180.0f };
		bool          _hydroHurtsCaster{ false };
		float         _hydroMassPerParticle{ 0.08f };
		float         _hydroCutSpeed{ 180.0f };
		float         _hydroCutEnergyToDamage{ 0.0018f };
		float         _hydroBleedPerDamage{ 0.15f };
		float         _hydroBleedDuration{ 3.0f };
		float         _hydroLeftoverLife{ 6.0f };
		float         _hydroLeftoverRadius{ 220.0f };
		float         _hydroLeftoverIngest{ 0.40f };
		std::uint32_t _hydroMaxPuddles{ 10 };

		bool          _mortarEnabled{ true };
		bool          _mortarPreview{ true };
		float         _mortarMinRange{ 490.0f };
		float         _mortarMaxRange{ 3500.0f };
		float         _mortarBaseApex{ 700.0f };
		float         _mortarDistanceFactor{ 0.28f };
		float         _mortarMaxApex{ 2100.0f };
		float         _mortarObstacleStep{ 140.0f };
		float         _mortarColumnHeight{ 700.0f };
		float         _mortarSplashRadius{ 420.0f };
		float         _mortarClearRadius{ 70.0f };
		float         _mortarFallbackShare{ 0.55f };
		std::size_t   _mortarMaxRounds{ 6 };

		float       _fieldRadius{ 320.0f };
		float       _fieldDuration{ 8.0f };
		float       _fieldTickInterval{ 1.0f };
		float       _fieldPull{ 45.0f };
		bool        _fieldHurtsCaster{ false };
		std::size_t _fieldMaxZones{ 4 };

		float       _vortexInnerRadius{ 210.0f };
		float       _vortexOuterRadius{ 700.0f };
		float       _vortexStrength{ 90.0f };
		float       _vortexAlpha{ 1.6f };
		float       _vortexOmegaMax{ 6.0f };
		float       _vortexLifetime{ 3.0f };
		float       _vortexRampUp{ 0.30f };
		float       _vortexDecay{ 0.70f };
		float       _vortexMaxImpulse{ 180.0f };
		float       _vortexTravelSpeed{ 80.0f };
		float       _vortexCaptureSpeed{ 220.0f };
		float       _vortexMassRef{ 80.0f };
		bool        _vortexHurtsCaster{ false };
		std::size_t _vortexMaxLive{ 3 };
		std::size_t _vortexMaxObjects{ 12 };
		std::size_t _vortexMaxCaught{ 6 };

		bool          _repairEnabled{ true };
		std::size_t   _repairMaxOrbs{ 3 };
		float         _repairRadius{ 280.0f };
		float         _repairDuration{ 10.0f };
		float         _repairSustain{ 10.0f };
		float         _repairEta{ 1.0f };
		float         _repairReserveMax{ 200.0f };
		float         _repairPulseRate{ 24.0f };
		float         _repairPulseInterval{ 0.50f };
		float         _repairHealEff{ 1.0f };
		float         _repairStructEff{ 0.65f };
		float         _repairConversion{ 2.0f };
		float         _repairActivate{ 50.0f };
		float         _repairMaxPool{ 400.0f };
		float         _repairDecay{ 1.0f };
		float         _repairDotDuration{ 10.0f };
		std::uint32_t _repairDotMode{ 0 };
		std::uint32_t _repairPulseCount{ 5 };
		float         _repairRampPower{ 2.0f };
		float         _repairRepeatDecay{ 0.70f };
		float         _repairOverflowEssence{ 0.15f };
		float         _repairOverflowHeat{ 0.08f };
		float         _repairDroneSpeed{ 900.0f };
		float         _repairSeekRange{ 1800.0f };
		bool          _repairSafeHeal{ true };
		bool          _repairRiskyAllies{ false };
		bool          _repairWeaponize{ true };
		bool          _repairImmuneEssential{ true };

		bool        _portalEnabled{ true };
		std::size_t _portalMaxLive{ 3 };
		float       _portalDuration{ 10.0f };
		float       _portalTickInterval{ 0.80f };
		float       _portalRadius{ 280.0f };
		float       _portalPull{ 55.0f };
		float       _portalEssence{ 10.0f };
		float       _portalEnergyToDamage{ 0.55f };
		float       _portalMaxDamage{ 320.0f };
		float       _portalInstability{ 0.12f };
		float       _portalFluxThreshold{ 1.0f };
		float       _portalEjectMass{ 180.0f };
		float       _portalEjectInterval{ 1.40f };
		float       _portalEjectSpeed{ 420.0f };
		float       _portalLaunchHeight{ 180.0f };
		bool        _portalHurtsCaster{ false };
		float       _portalSnapEnergy{ 800.0f };
		float       _portalEchoDelay{ 2.20f };
		float       _portalDurability{ 100.0f };
		float       _portalTriggerDrain{ 14.0f };

		bool          _dimRiftEnabled{ true };
		std::size_t   _dimRiftMaxLive{ 4 };
		float         _dimRiftRadius{ 300.0f };
		float         _dimRiftDepth{ 200.0f };
		float         _dimRiftDuration{ 6.0f };
		float         _dimRiftPulseDuration{ 0.50f };
		float         _dimRiftLaunchHeight{ 120.0f };
		float         _dimRiftGravity{ 1.6f };
		float         _dimRiftTime{ 0.70f };
		float         _dimRiftDrag{ 0.18f };
		float         _dimRiftPull{ 28.0f };
		float         _dimRiftBandwidth{ 40.0f };
		float         _dimRiftTick{ 0.55f };
		float         _dimRiftLeach{ 0.12f };
		float         _dimRiftLeachDim{ 0.15f };
		float         _dimRiftEntropyCap{ 120.0f };
		float         _dimRiftWarn{ 0.60f };
		float         _dimRiftWellGrav{ 1.7f };
		float         _dimRiftEject{ 420.0f };
		float         _dimRiftEssence{ 8.0f };
		float         _dimRiftEnergyToDamage{ 0.55f };
		float         _dimRiftMaxDamage{ 220.0f };
		float         _dimRiftHitCooldown{ 0.40f };
		std::uint32_t _dimRiftShards{ 5 };
		float         _dimRiftShardSpeed{ 1100.0f };
		float         _dimRiftShardLife{ 1.6f };
		float         _dimRiftCrater{ 2.8f };
		bool          _dimRiftHurtsCaster{ false };
		bool          _dimRiftTransfersCaster{ false };
		bool          _dimRiftTriggersOnFriendly{ false };
		float         _dimRiftFriendlyDamage{ 0.25f };
		float         _dimRiftCasterDamage{ 0.05f };
		float         _dimRiftNeutralDamage{ 0.50f };

		bool        _deviceEnabled{ true };
		bool        _deviceHurtsCaster{ false };
		float       _devicePlaceRange{ 1400.0f };
		float       _deviceSpawnOffset{ 120.0f };
		float       _deviceLaunchHeight{ 90.0f };
		float       _deviceSpread{ 0.18f };
		float       _deviceBlastFloor{ 160.0f };
		float       _deviceMineRadius{ 180.0f };
		float       _deviceMineArm{ 0.70f };
		float       _deviceMineDuration{ 12.0f };
		float       _deviceMineEnergy{ 90.0f };
		float       _deviceMineThrowSpeed{ 420.0f };
		float       _deviceMineRestitution{ 0.35f };
		float       _deviceMineSettleSpeed{ 48.0f };
		float       _deviceMineTriggerMul{ 1.15f };
		float       _deviceMineImpulse{ 55.0f };
		std::uint32_t _deviceMineShrapnel{ 8 };
		std::size_t _deviceMaxMines{ 6 };
		float         _deviceTurretRange{ 900.0f };
		float         _deviceTurretArm{ 8.0f };
		float         _deviceTurretDuration{ 0.0f };
		float         _deviceTurretTick{ 1.10f };
		float         _deviceTurretEnergy{ 40.0f };
		float         _deviceTurretDegen{ 2.50f };
		float         _deviceTurretHull{ 40.0f };
		float         _deviceTurretIntra{ 0.08f };
		float         _deviceTurretFollow{ 220.0f };
		float         _deviceTurretCrawl{ 80.0f };
		std::uint32_t _deviceTurretVolley{ 4 };
		std::uint32_t _deviceTurretHits{ 3 };
		std::size_t   _deviceMaxTurrets{ 3 };
		float       _deviceDroneMass{ 28.0f };
		float       _deviceDroneSpeed{ 1600.0f };
		float       _deviceDroneRadius{ 50.0f };
		float       _deviceDroneTurn{ 3.5f };
		float       _deviceDroneSeek{ 2200.0f };
		float       _deviceDroneLife{ 8.0f };
		float       _deviceDroneEnergy{ 80.0f };
		std::size_t _deviceMaxDrones{ 8 };
		float         _deviceRecallLife{ 4.0f };
		float         _deviceRecallSpeed{ 1120.0f };
		float         _deviceRecallRadius{ 210.0f }; // ~3 m shell
		std::uint32_t _deviceRecallHits{ 3 };
		float         _deviceRecallWarhead{ 120.0f };
		float         _deviceRecallHold{ 280.0f };
		float       _deviceAllyArm{ 1.10f };
		float       _deviceAllyDuration{ 22.0f };
		float       _deviceAllySpeed{ 720.0f };
		float       _deviceAllyRadius{ 520.0f };
		float       _deviceAllyTick{ 0.55f };
		float       _deviceAllyEnergy{ 70.0f };
		float       _deviceAllyHold{ 220.0f };
		std::size_t _deviceMaxAllies{ 2 };
		float       _deviceBoltSpeed{ 2400.0f };
		float       _deviceBoltLife{ 1.40f };
		float       _deviceBoltHitR{ 56.0f };
		float         _deviceBroodArm{ 5.0f };
		float         _deviceBroodDuration{ 0.0f };
		float         _deviceBroodSpeed{ 640.0f };
		float         _deviceBroodRadius{ 480.0f };
		float         _deviceBroodTick{ 0.50f };
		float         _deviceBroodEnergy{ 30.0f };
		float         _deviceBroodOrbit{ 280.0f };
		std::uint32_t _deviceBroodHits{ 3 };
		float         _deviceSphereArm{ 10.0f };
		float         _deviceSphereRadius{ 280.0f };
		float         _deviceSphereEnergy{ 80.0f };
		float         _deviceSphereTrigger{ 0.25f };
		float         _deviceSphereCrashMul{ 0.60f };
		float         _deviceSphereSpeedScale{ 800.0f };
		float         _deviceSphereSpeedMul{ 0.80f };
		float         _deviceSphereCrashSpeed{ 80.0f };
		float         _deviceSphereCrashPad{ 140.0f };
		std::uint32_t _deviceSphereHits{ 8 };
		std::uint32_t _deviceSphereMaxCharges{ 6 };

		bool  _warpStrikeEnabled{ true };
		float _warpStrikeTrigger{ 280.0f };
		float _warpStrikeMaxTravel{ 2400.0f };
		float _warpStrikeClearance{ 90.0f };
		float _warpStrikeForward{ 1600.0f };
		bool  _phantomStrikeEnabled{ true };
		float _phantomStrikeClearance{ 90.0f };
		float _phantomStrikeCooldown{ 8.0f };
		float _phantomStrikeEmpowered{ 1.60f };
		float _phantomStrikeAimLock{ 0.12f };
		float _phantomStrikeDash{ 320.0f };
		float _phantomStrikeDealtMul{ 1.25f };
		float _phantomStrikeResist{ 0.25f };
		float _phantomStrikeMinSpeed{ 80.0f };
		float _phantomStrikeCrashMul{ 0.08f };
		float _phantomStrikeCrashMax{ 80.0f };
		float _phantomStrikeCrashPad{ 120.0f };
		bool          _apotheosisEnabled{ true };
		std::uint32_t _apotheosisKey{ 0x22 };
		std::uint32_t _apotheosisGamepad{ 0 };
		float         _apotheosisActivation{ 14.0f };
		float         _apotheosisSustain{ 6.0f };
		float         _apotheosisDuration{ 12.0f };
		float         _apotheosisFree{ 0.40f };
		float         _apotheosisCooldown{ 10.0f };
		float         _apotheosisDefense{ 0.20f };
		float         _apotheosisOverlap{ 140.0f };
		float         _apotheosisHazardMax{ 900.0f };
		float         _apotheosisShimmer{ 0.40f };
		bool          _voidSliceEnabled{ true };
		float         _voidSliceBase{ 60.0f };
		float         _voidSlicePercent{ 0.12f };
		std::uint32_t _voidSliceCharges{ 2 };
		float         _voidSliceCooldown{ 8.0f };
		float         _voidSliceForward{ 1260.0f };
		float         _voidSliceLateral{ 560.0f };
		float         _voidSliceBackward{ 560.0f };
		float         _voidSliceSweep{ 90.0f };
		float         _voidSliceDash{ 480.0f };
		std::uint32_t _voidSliceHitCap{ 12 };
		bool          _strafingStrikesEnabled{ true };
		float         _strafingStrikesRofAuto{ 0.35f };
		float         _strafingStrikesRofCharged{ 0.25f };
		float         _strafingStrikesAutoPeriod{ 0.55f };
		float         _strafingStrikesChargedPeriod{ 1.15f };
		std::uint32_t _strafingStrikesAdded{ 2 };
		float         _strafingStrikesBroadside{ 2.5f };
		float         _strafingStrikesSpread{ 0.08f };
		std::uint32_t _strafingStrikesMaxProjectiles{ 12 };
		float         _strafingStrikesRange{ 0.0f };

		bool  _imbueEnabled{ true };
		float _imbueDuration{ 8.0f };
		float _imbueMeleeRange{ 240.0f };
		float _imbueMinDrop{ 1.0f };
		float _imbueHitCooldown{ 0.35f };

		bool          _sawEnabled{ true };
		bool          _sawHurtsCaster{ false };
		std::size_t   _sawMaxLive{ 12 };
		float         _sawMass{ 24.0f };
		float         _sawSpeed{ 1600.0f };
		float         _sawOmega{ 180.0f };
		float         _sawRadius{ 48.0f };
		float         _sawInertia{ 1.0f };
		float         _sawLife{ 6.0f };
		float         _sawLaunchHeight{ 90.0f };
		float         _sawSpread{ 0.22f };
		float         _sawDrag{ 0.18f };
		float         _sawSpinDrag{ 0.12f };
		float         _sawEnergyToDamage{ 0.55f };
		float         _sawEnergyToShove{ 0.03f };
		float         _sawMaxDamage{ 240.0f };
		float         _sawHitCooldown{ 0.35f };
		float         _sawImpactStress{ 12.0f };
		float         _sawGrindRate{ 0.35f };
		float         _sawGrindStress{ 8.0f };
		float         _sawRestitution{ 0.82f };
		float         _sawPierceLoss{ 0.22f };
		std::uint32_t _sawBounces{ 3 };
		std::uint32_t _sawPierces{ 3 };
		std::uint32_t _sawClusterCount{ 4 };
		float         _sawClusterSpread{ 0.35f };
		float         _sawClusterLife{ 1.8f };
		float         _sawBounceRange{ 1400.0f };
		float         _sawHomingRange{ 2200.0f };
		float         _sawHomingTurn{ 3.2f };
		float         _sawOrbitRadius{ 280.0f };
		float         _sawOrbitRate{ 4.5f };
		float         _sawSpiralRadius{ 90.0f };
		float         _sawSpiralRate{ 8.0f };
		float         _sawPullRange{ 420.0f };
		float         _sawPullForce{ 55.0f };
		float         _sawPullDrain{ 0.06f };
		float         _sawOverspinOmega{ 320.0f };
		float         _sawOverspinFraction{ 0.45f };
		float         _sawOverspinRadius{ 220.0f };
		float         _sawPhaseDamage{ 1.35f };
		float         _sawPhaseArcane{ 0.12f };
		float         _sawEntropyDurability{ 0.30f };
		float         _sawEntropyDrain{ 0.55f };
		float         _sawEntropyFieldLife{ 4.0f };
		float         _sawRendPotential{ 0.35f };
		float         _sawRendDamage{ 0.000004f };
		float         _sawBounceDamageStep{ 0.18f };
		float         _sawEchoDelay{ 1.5f };
		float         _sawEchoEnergy{ 0.55f };
		float         _sawSpinSoundOmega{ 120.0f };

		float       _flailMass{ 160.0f };
		float       _flailLength{ 520.0f };
		float       _flailRadius{ 70.0f };
		float       _flailPull{ 28.0f };
		float       _flailDuration{ 10.0f };
		float       _flailLaunchSpeed{ 900.0f };
		float       _flailMaxSpeed{ 1800.0f };
		float       _flailSpawnOffset{ 80.0f };
		float       _flailLaunchHeight{ 100.0f };
		float       _flailGravity{ 280.0f };
		float       _flailDamping{ 0.35f };
		float       _flailSpinAccel{ 2200.0f };
		bool        _flailSpinOnSights{ true };
		float       _flailRestitution{ 0.45f };
		float       _flailHitCooldown{ 0.40f };
		float       _flailMaxDamage{ 280.0f };
		float       _flailJumpRange{ 420.0f };
		float       _flailTrailRadius{ 90.0f };
		float       _flailTrailInterval{ 0.45f };
		float       _flailWrapPull{ 55.0f };
		float       _flailSingularityBonus{ 2.4f };
		bool        _flailHurtsCaster{ false };
		std::string _flailImpactExpl{ "Arc_Expl_Bloom_Sm" };

		bool          _flightEnabled{ true };
		float         _flightMass{ 40.0f };
		float         _flightSpeed{ 2200.0f };
		float         _flightRadius{ 45.0f };
		float         _flightDrag{ 0.28f };
		float         _flightMinSpeed{ 260.0f };
		float         _flightMaxRange{ 4200.0f };
		float         _flightLifetime{ 6.0f };
		float         _flightLaunchHeight{ 100.0f };
		float         _flightEnergyToDamage{ 0.0009f };
		float         _flightEnergyToShove{ 0.00012f };
		float         _flightMaxDamage{ 260.0f };
		float         _flightHitCooldown{ 0.35f };
		bool          _flightHurtsCaster{ false };
		float         _flightBurstSpread{ 0.10f };
		std::size_t   _flightMaxInFlight{ 24 };
		float         _flightSpiralRadius{ 130.0f };
		float         _flightSpiralRate{ 11.0f };
		float         _flightHomingTurnRate{ 3.2f };
		float         _flightHomingRange{ 3000.0f };
		float         _flightOrbitRadius{ 260.0f };
		float         _flightOrbitRate{ 4.2f };
		std::uint32_t _flightPierces{ 4 };
		float         _flightPierceLoss{ 0.22f };
		std::uint32_t _flightBounces{ 3 };
		float         _flightRestitution{ 0.82f };
		float         _flightBounceRange{ 1400.0f };
		std::uint32_t _flightClusterCount{ 5 };
		float         _flightClusterSpread{ 0.55f };
		float         _flightClusterLifetime{ 1.6f };
		std::uint32_t _flightShatterFragments{ 12 };
		float         _flightShatterStress{ 4.0e-7f };
		float         _flightShatterSnap{ 1.0f };
		float         _flightShatterPen{ 1.4f };

		bool          _vineOrbEnabled{ true };
		bool          _vineOrbHoldToCharge{ true };
		float         _vineOrbChargeGrace{ 0.35f };
		float         _vineOrbMaxCharge{ 1.8f };
		float         _vineOrbEssencePerSecond{ 12.0f };
		float         _vineOrbPotentialPerSecond{ 80.0f };
		float         _vineOrbFragileDurability{ 140.0f };
		float         _vineOrbPressureStress{ 0.35f };
		std::uint32_t _vineOrbVineCount{ 6 };
		std::uint32_t _vineOrbShellCount{ 6 };
		float         _vineOrbVineSeek{ 900.0f };
		float         _vineOrbVineLatch{ 120.0f };
		float         _vineOrbVineBind{ 0.7f };
		float         _vineOrbReleaseSpeed{ 1400.0f };
		float         _vineOrbHitRadius{ 80.0f };
		float         _vineOrbSprayMass{ 2.8f };
		float         _vineOrbSpraySpeedMul{ 1.35f };
		float         _vineOrbForwardBias{ 0.88f };
		float         _vineOrbPuddleMass{ 1.4f };
		float         _vineOrbConstrictImpulse{ 260.0f };
		float         _vineOrbConstrictDuration{ 1.4f };
		float         _vineOrbMaxDamage{ 200.0f };
		float         _vineOrbFriendlySprayMul{ 0.25f };
		std::string   _vineOrbPayloadMaterial{ "caustic_vapor" };
		std::string   _vineOrbGasMaterial{ "mist" };
		float         _vineOrbGasMass{ 0.32f };
		bool          _vineOrbHurtsCaster{ false };
		std::size_t   _vineOrbMaxLive{ 2 };

		bool          _dragonBreathEnabled{ true };
		bool          _dragonBreathHoldToCharge{ true };
		float         _dragonBreathChargeGrace{ 0.35f };
		float         _dragonBreathMaxCharge{ 1.8f };
		float         _dragonBreathEssencePerSecond{ 8.0f };
		float         _dragonBreathSustainEssence{ 6.0f };
		float         _dragonBreathPotentialPerSecond{ 70.0f };
		float         _dragonBreathDurability{ 180.0f };
		float         _dragonBreathPressureStress{ 0.22f };
		float         _dragonBreathEmitStress{ 6.0f };
		float         _dragonBreathImpactStress{ 4.0f };
		float         _dragonBreathLaunchHeight{ 90.0f };
		float         _dragonBreathConeSpread{ 0.38f };
		float         _dragonBreathRange{ 2000.0f };
		float         _dragonBreathMass{ 2.4f };
		float         _dragonBreathSpeed{ 1400.0f };
		float         _dragonBreathRadius{ 26.0f };
		float         _dragonBreathDrag{ 0.08f };
		float         _dragonBreathEmitInterval{ 0.05f };
		std::uint32_t _dragonBreathParticlesPerTick{ 6 };
		std::size_t   _dragonBreathMaxParticles{ 96 };
		float         _dragonBreathBurstDuration{ 0.40f };
		float         _dragonBreathBurstRateMul{ 2.4f };
		float         _dragonBreathBurstSpeedMul{ 1.25f };
		float         _dragonBreathEnergyToDamage{ 0.55f };
		float         _dragonBreathEnergyToShove{ 0.03f };
		float         _dragonBreathMaxDamage{ 48.0f };
		float         _dragonBreathKnockdownImpulse{ 380.0f };
		float         _dragonBreathHitCooldown{ 0.18f };
		float         _dragonBreathSafeEnergyCap{ 4.0e5f };
		float         _dragonBreathLingerRadius{ 220.0f };
		float         _dragonBreathPuddleMass{ 0.8f };
		std::string   _dragonBreathPayloadMaterial{ "ember" };
		bool          _dragonBreathHurtsCaster{ false };
		bool          _dragonBreathSafeMode{ true };
		bool          _dragonBreathTriggersOnFriendly{ false };
		float         _dragonBreathFriendlyDamage{ 0.25f };
		float         _dragonBreathCasterDamage{ 0.05f };
		float         _dragonBreathNeutralDamage{ 0.40f };
		float         _dragonBreathFriendlyShove{ 0.40f };
		float         _dragonBreathCasterShove{ 0.10f };
		float         _dragonBreathNeutralShove{ 0.50f };
		std::size_t   _dragonBreathMaxLive{ 2 };
		float         _dragonBreathCoreDps{ 32.0f };
		float         _dragonBreathShearDps{ 14.0f };
		float         _dragonBreathIgniteChance{ 0.55f };
		float         _dragonBreathHeatPerSecond{ 8.0f };
		float         _dragonBreathChargeHeatMul{ 0.35f };
		float         _dragonBreathStreamHeatCap{ 48.0f };
		float         _dragonBreathCoreSpreadMul{ 0.38f };
		float         _dragonBreathSweepImpulse{ 9.0f };
		bool          _dragonBreathPlantHazard{ false };
		float         _dragonBreathVacuumPressure{ 0.08f };
		float         _dragonBreathVacuumRangeMul{ 0.55f };
		float         _dragonBreathVacuumPersistMul{ 0.45f };

		bool          _flameLanceEnabled{ true };
		bool          _flameLanceHoldToCharge{ true };
		float         _flameLanceLaunchHeight{ 90.0f };
		float         _flameLanceMaxCharge{ 1.0f };
		float         _flameLanceMinCharge{ 0.25f };
		float         _flameLanceChargeGrace{ 0.20f };
		float         _flameLancePotentialPerSecond{ 55.0f };
		float         _flameLanceEssencePerSecond{ 5.0f };
		float         _flameLanceThrowSpeed{ 2800.0f };
		float         _flameLanceMinSpeed{ 200.0f };
		float         _flameLanceMass{ 28.0f };
		float         _flameLanceHitRadius{ 48.0f };
		float         _flameLanceRange{ 3200.0f };
		float         _flameLanceGroundDrop{ 220.0f };
		float         _flameLanceGravity{ 2.2f };
		float         _flameLanceEnergyToDamage{ 0.00012f };
		float         _flameLanceEnergyToShove{ 0.00000008f };
		float         _flameLanceMaxDamage{ 95.0f };
		float         _flameLanceImpactRadius{ 220.0f };
		float         _flameLanceTrailInterval{ 0.06f };
		std::uint32_t _flameLanceTrailCount{ 4 };
		float         _flameLanceConvectionLift{ 0.35f };
		float         _flameLanceTurbulence{ 0.45f };
		float         _flameLanceSmokeChance{ 0.12f };
		float         _flameLanceResidueMass{ 0.45f };
		float         _flameLanceCoreSpeed{ 2.8f };
		float         _flameLanceBodySpeed{ 1.4f };
		float         _flameLanceInstabilityGain{ 4.0f };
		float         _flameLanceWorldEnergyScale{ 0.40f };
		float         _flameLanceDurability{ 40.0f };
		std::string   _flameLancePayloadMaterial{ "ember" };
		bool          _flameLanceHurtsCaster{ false };
		bool          _flameLanceSafeMode{ true };
		bool          _flameLanceTriggersOnFriendly{ false };
		float         _flameLanceFriendlyDamage{ 0.25f };
		float         _flameLanceCasterDamage{ 0.05f };
		float         _flameLanceNeutralDamage{ 0.40f };
		float         _flameLanceFriendlyShove{ 0.40f };
		float         _flameLanceCasterShove{ 0.10f };
		float         _flameLanceNeutralShove{ 0.50f };
		std::size_t   _flameLanceMaxLive{ 2 };

		bool          _fluxEnabled{ true };
		float         _fluxEnergyToDamage{ 0.00010f };
		float         _fluxEnergyToShove{ 0.00000006f };
		float         _fluxMaxDamage{ 80.0f };
		std::size_t   _fluxMaxLive{ 24 };
		std::string   _fluxProfilesFile{ "ImportedSpellProfiles.json" };

		std::string   _magitechModifiersFile{ "MagiTechModifiers.json" };
		float         _magitechManaPerShot{ 15.0f };
		float         _magitechMinEssence{ 20.0f };
		float         _magitechHeatPerShot{ 10.0f };
		float         _magitechMk2HeatMul{ 0.85f };
		float         _magitechMk3HeatMul{ 0.70f };
		float         _magitechFlamelordHeatMul{ 1.25f };

		bool        _waveEnabled{ true };
		float       _waveLaunchHeight{ 100.0f };
		float       _waveEnergyToDamage{ 0.55f };
		float       _waveEnergyToShove{ 0.02f };
		float       _waveMaxDamage{ 300.0f };
		bool        _waveHurtsCaster{ false };
		std::size_t _waveMaxLive{ 6 };
		float       _waveBeamPower{ 95.0f };
		float       _waveBeamLength{ 2600.0f };
		float       _waveBeamRadius{ 70.0f };
		float       _waveBeamDuration{ 8.0f };
		bool        _waveHoldToChannel{ true };
		float       _waveBeamMinDuration{ 0.40f };
		float       _waveBeamReleaseGrace{ 0.35f };
		float       _waveBeamTickInterval{ 0.25f };
		float       _waveBeamEssence{ 12.0f };
		float       _waveBeamPull{ 80.0f };
		float       _waveBeamPush{ 90.0f };
		float       _waveBeamStop{ 160.0f };
		float       _wavePulseEnergy{ 260.0f };
		float       _wavePulseSpeed{ 900.0f };
		float       _wavePulseStartRadius{ 140.0f };
		float       _wavePulseMaxRadius{ 900.0f };

		bool          _conductorEnabled{ true };
		std::string   _conductorEditorID{ "Arc_Spell_ConductorStream" };
		float         _conductorLaunchHeight{ 100.0f };
		float         _conductorPower{ 110.0f };
		float         _conductorLength{ 2400.0f };
		float         _conductorRadius{ 90.0f };
		float         _conductorEnergyToDamage{ 0.60f };
		float         _conductorMaxDamage{ 220.0f };
		bool          _conductorHurtsCaster{ false };
		std::size_t   _conductorMaxLive{ 2 };
		bool          _conductorHoldToChannel{ true };
		float         _conductorDuration{ 10.0f };
		float         _conductorMinDuration{ 0.35f };
		float         _conductorReleaseGrace{ 0.30f };
		float         _conductorTickInterval{ 0.09f };
		float         _conductorEssence{ 14.0f };
		std::uint32_t _conductorMaxHops{ 4 };
		float         _conductorHopReach{ 520.0f };
		float         _conductorHopDamage{ 0.70f };
		float         _conductorHopFalloff{ 0.72f };
		std::uint32_t _conductorForkSegments{ 10 };
		float         _conductorEnergyToShove{ 0.028f };
		float         _conductorNovaThreshold{ 0.92f };
		float         _conductorNovaRadius{ 420.0f };
		float         _conductorNovaDamage{ 0.55f };

		std::uint32_t _arcPathSegments{ 12 };
		float         _arcPathNoiseAmp{ 42.0f };
		std::uint32_t _arcPathMaxBranches{ 3 };
		std::uint32_t _arcPathMaxArcsPerFrame{ 8 };
		float         _arcPathAfterglow{ 0.08f };
		float         _arcPathConductivityGate{ 0.12f };
		float         _arcPathLiquidReach{ 0.90f };
		float         _arcPathPoolShare{ 0.40f };
		float         _arcPathPoolRadius{ 280.0f };
		float         _arcPathInstabilityNoise{ 1.15f };
		float         _arcPathInstabilityBranch{ 0.85f };

		bool          _voltspikeEnabled{ true };
		std::string   _voltspikeEditorID{ "Arc_Spell_Voltspike" };
		float         _voltspikeLaunchHeight{ 100.0f };
		float         _voltspikeMass{ 8.0f };
		float         _voltspikeSpeed{ 2800.0f };
		float         _voltspikeRadius{ 22.0f };
		float         _voltspikeDrag{ 0.08f };
		float         _voltspikeEnergyToDamage{ 0.55f };
		float         _voltspikeEnergyToShove{ 0.03f };
		float         _voltspikeMaxDamage{ 200.0f };
		bool          _voltspikeHurtsCaster{ false };
		std::size_t   _voltspikeMaxLive{ 24 };
		std::uint32_t _voltspikePierces{ 2 };
		float         _voltspikePierceSpeedMul{ 0.72f };
		float         _voltspikeHitCooldown{ 0.20f };
		std::uint32_t _voltspikeMaxHops{ 2 };
		float         _voltspikeHopReach{ 480.0f };
		float         _voltspikeHopDamage{ 0.55f };
		float         _voltspikeHopFalloff{ 0.65f };

		std::string   _arcingBoltEditorID{ "Arc_Spell_ArcingBolt" };
		std::vector<std::string> _arcingBoltInsulated{ "Arc_Insulated" };
		bool          _arcingBoltEnabled{ true };
		float         _arcingBoltLaunchHeight{ 100.0f };
		float         _arcingBoltSpeed{ 2800.0f };
		float         _arcingBoltRadius{ 22.0f };
		float         _arcingBoltConeAngle{ 18.0f };
		float         _arcingBoltConeRange{ 700.0f };
		float         _arcingBoltInitialQ{ 30.0f };
		float         _arcingBoltCapacitance{ 1.0f };
		float         _arcingBoltQcap{ 40.0f };
		float         _arcingBoltTransferFraction{ 0.28f };
		float         _arcingBoltPostArcDrain{ 3.0f };
		float         _arcingBoltBaseDamage{ 6.0f };
		float         _arcingBoltDamageAlpha{ 1.4f };
		float         _arcingBoltDamageMul{ 1.0f };
		float         _arcingBoltP0{ 0.9f };
		float         _arcingBoltBeta{ 0.6f };
		float         _arcingBoltGamma{ 1.3f };
		float         _arcingBoltVth{ 0.0f };
		float         _arcingBoltLeakRate{ 0.06f };
		float         _arcingBoltMaxLifetime{ 6.0f };
		float         _arcingBoltMinQ{ 1.0f };
		float         _arcingBoltHitCooldown{ 0.35f };
		float         _arcingBoltActorAcceptQ{ 12.0f };
		std::uint32_t _arcingBoltMaxArcsPerTick{ 1 };
		std::uint32_t _arcingBoltMaxArcsPerFrame{ 6 };
		std::size_t   _arcingBoltMaxLive{ 16 };
		bool          _arcingBoltHurtsCaster{ false };
		float         _arcingBoltResidueShare{ 0.35f };
		float         _arcingBoltResidueDecay{ 0.25f };
		float         _arcingBoltResidueLife{ 8.0f };
		std::size_t   _arcingBoltMaxResidues{ 32 };
		float         _arcingBoltHarvestRadius{ 120.0f };
		float         _arcingBoltHarvestRate{ 1.5f };
		float         _arcingBoltOverloadRadius{ 420.0f };
		float         _arcingBoltOverloadMul{ 1.6f };
		float         _arcingBoltDeviceBurstQ{ 6.0f };
		float         _arcingBoltDeviceEmMul{ 1.5f };
		float         _arcingBoltDeviceCooldown{ 4.0f };
		float         _arcingBoltLodDistance{ 6000.0f };

		bool          _horrorEnabled{ true };
		std::size_t   _horrorMaxLive{ 4 };
		float         _horrorDuration{ 8.0f };
		float         _horrorTickInterval{ 0.30f };
		float         _horrorLaunchHeight{ 100.0f };
		float         _horrorEnergyToDamage{ 0.55f };
		float         _horrorEnergyToShove{ 0.03f };
		float         _horrorMaxDamage{ 280.0f };
		bool          _horrorHurtsCaster{ false };
		float         _horrorEssence{ 8.0f };
		float         _horrorDrain{ 18.0f };
		float         _horrorTransfer{ 0.35f };
		std::uint32_t _horrorTendrilCount{ 10 };
		float         _horrorTendrilLength{ 620.0f };
		float         _horrorTendrilWrithe{ 90.0f };
		float         _horrorTendrilSeek{ 900.0f };
		float         _horrorTendrilLatch{ 110.0f };
		float         _horrorMawRadius{ 380.0f };
		float         _horrorMawPull{ 55.0f };
		float         _horrorEyeSpeed{ 1600.0f };
		float         _horrorEyeBeamLength{ 1800.0f };
		float         _horrorEyeBeamRadius{ 55.0f };
		float         _horrorMassSpeed{ 280.0f };
		float         _horrorMassRadius{ 240.0f };
		float         _horrorWeaveRange{ 1600.0f };
		std::uint32_t _horrorWeaveThreads{ 6 };
		float         _horrorWraithRadius{ 220.0f };
		float         _horrorWraithFlicker{ 0.55f };
		float         _horrorWraithHop{ 420.0f };
		float         _horrorSeedSpeed{ 1700.0f };
		float         _horrorSeedRange{ 2800.0f };
		std::uint32_t _horrorSeedArms{ 6 };
		float         _horrorFleshLength{ 560.0f };
		float         _horrorFleshBite{ 22.0f };
		float         _horrorRiftRadius{ 300.0f };
		float         _horrorRiftSpawn{ 0.80f };
		float         _horrorRiftLife{ 2.2f };
		std::uint32_t _horrorParasiteCount{ 8 };
		float         _horrorParasiteSpeed{ 1400.0f };
		std::uint32_t _horrorFlytrapVines{ 12 };
		float         _horrorFlytrapTrail{ 1400.0f };
		float         _horrorFlytrapVineRadius{ 90.0f };
		float         _horrorFlytrapCharge{ 1.2f };
		float         _horrorFlytrapOpen{ 0.9f };
		float         _horrorFlytrapSnap{ 380.0f };
		float         _horrorFlytrapGasRadius{ 140.0f };
		float         _horrorFlytrapBind{ 0.65f };
		float         _horrorFlytrapDigest{ 2.2f };

		bool          _angelEnabled{ true };
		std::size_t   _angelMaxLive{ 3 };
		float         _angelDuration{ 12.0f };
		float         _angelTickInterval{ 0.35f };
		float         _angelLaunchHeight{ 120.0f };
		float         _angelMass{ 42.0f };
		float         _angelEssence{ 10.0f };
		float         _angelSeekRange{ 2600.0f };
		float         _angelTurnRate{ 4.0f };
		float         _angelSeraphSpeed{ 1400.0f };
		float         _angelEnergyToDamage{ 0.65f };
		float         _angelEnergyToShove{ 0.035f };
		float         _angelMaxDamage{ 320.0f };
		float         _angelBlastRadius{ 280.0f };
		bool          _angelHurtsCaster{ false };
		float         _angelBeamLength{ 2000.0f };
		float         _angelBeamRadius{ 48.0f };
		float         _angelBeamBaseDamage{ 18.0f };
		float         _angelBeamPotentialShare{ 0.12f };
		float         _angelDiveCooldown{ 1.4f };
		float         _angelDiveRange{ 520.0f };
		float         _angelDiveSpeed{ 680.0f };
		float         _angelDiveRadius{ 140.0f };
		float         _angelDiveShove{ 14.0f };
		float         _angelDivePotentialShare{ 0.35f };
		float         _angelDiveDurabilityDrain{ 8.0f };
		float         _angelShardRange{ 900.0f };
		float         _angelShardPotentialShare{ 0.18f };
		std::uint32_t _angelShardCount{ 4 };
		float         _angelChainRange{ 1800.0f };
		std::uint32_t _angelChainCount{ 3 };
		float         _angelChainTension{ 1.1f };
		float         _angelChainPotentialGain{ 0.55f };
		float         _angelChainDamage{ 12.0f };
		float         _angelSanctifyDuration{ 4.0f };
		float         _angelSanctifyRadius{ 260.0f };
		float         _angelSanctifyTick{ 1.0f };
		float         _angelSanctifyDamage{ 14.0f };
		float         _angelSanctifyHeal{ 10.0f };
		float         _angelSanctifyDurabilityDrain{ 2.5f };
		float         _angelCherubOrbit{ 320.0f };
		float         _angelCherubOrbitRate{ 0.9f };
		float         _angelCherubDurabilityMult{ 1.35f };
		std::uint32_t _angelWheelCount{ 4 };
		float         _angelWheelOrbit{ 280.0f };
		float         _angelWheelOrbitRate{ 1.4f };
		float         _angelWheelSeek{ 1400.0f };
		float         _angelWheelSeekSpeed{ 420.0f };
		float         _angelWheelCrushRadius{ 90.0f };
		float         _angelWheelDamage{ 16.0f };
		float         _angelWheelPotentialGain{ 22.0f };
		float         _angelWheelShieldRadius{ 420.0f };
		float         _angelWheelShieldPush{ 6.0f };
		float         _angelOphanimDurabilityMult{ 1.75f };
		float         _angelWrathThreshold{ 0.22f };
		float         _angelWrathEssenceShare{ 0.25f };

		bool          _chaosBallEnabled{ true };
		std::uint32_t _chaosBallPerEmitter{ 12 };
		std::size_t   _chaosBallMaxLive{ 128 };
		float         _chaosBallMass{ 12.0f };
		float         _chaosBallSpeed{ 1500.0f };
		float         _chaosBallRadius{ 28.0f };
		float         _chaosBallLifetime{ 3.5f };
		float         _chaosBallLaunchHeight{ 80.0f };
		float         _chaosBallConeSpread{ 0.42f };
		float         _chaosBallDrag{ 0.10f };
		float         _chaosBallRestitution{ 0.72f };
		std::uint32_t _chaosBallRicochets{ 4 };
		float         _chaosBallEnergyToDamage{ 0.55f };
		float         _chaosBallEnergyToShove{ 0.035f };
		float         _chaosBallMaxDamage{ 160.0f };
		float         _chaosBallKnockdownImpulse{ 420.0f };
		float         _chaosBallHitCooldown{ 0.22f };
		float         _chaosBallImpactStress{ 7.0f };
		float         _chaosBallBreakArcaneShare{ 0.35f };
		float         _chaosBallBounceRange{ 1200.0f };
		float         _chaosBallHomingTurn{ 0.0f };
		float         _chaosBallHomingRange{ 1800.0f };
		bool          _chaosBallHurtsCaster{ false };
		bool          _chaosBallShatterOnFriendly{ false };
		bool          _chaosBallTriggersOnFriendly{ false };
		float         _chaosBallFriendlyDamage{ 0.25f };
		float         _chaosBallCasterDamage{ 0.05f };
		float         _chaosBallNeutralDamage{ 0.50f };
		float         _chaosBallFriendlyShove{ 0.40f };
		float         _chaosBallCasterShove{ 0.10f };
		float         _chaosBallNeutralShove{ 0.60f };

		bool          _lightningEnabled{ true };
		std::size_t   _lightningMaxLive{ 4 };
		float         _lightningMass{ 8.0f };
		float         _lightningDriftSpeed{ 220.0f };
		float         _lightningStaticSpeed{ 60.0f };
		float         _lightningKineticSpeed{ 1600.0f };
		float         _lightningRadius{ 72.0f };
		float         _lightningLifetime{ 14.0f };
		float         _lightningLaunchHeight{ 110.0f };
		float         _lightningDrag{ 0.04f };
		float         _lightningStaticDrag{ 0.35f };
		float         _lightningRestitution{ 0.70f };
		std::uint32_t _lightningRicochets{ 2 };
		float         _lightningWanderRate{ 1.6f };
		float         _lightningWanderAmp{ 0.55f };
		float         _lightningDriftTurn{ 1.1f };
		float         _lightningBobRate{ 2.4f };
		float         _lightningBobAmp{ 28.0f };
		float         _lightningBaseCharge{ 180.0f };
		float         _lightningChargeCap{ 600.0f };
		float         _lightningStability{ 0.92f };
		float         _lightningMotionCharge{ 0.04f };
		float         _lightningConductorCharge{ 16.0f };
		float         _lightningArcRange{ 800.0f };
		float         _lightningArcCooldown{ 0.50f };
		float         _lightningArcDamage{ 1.1f };
		float         _lightningArcTransfer{ 0.18f };
		float         _lightningArcStress{ 4.0f };
		float         _lightningEnergyToDamage{ 0.50f };
		float         _lightningChargeToDamage{ 0.35f };
		float         _lightningEnergyToShove{ 0.03f };
		float         _lightningMaxDamage{ 220.0f };
		float         _lightningKnockdownImpulse{ 380.0f };
		float         _lightningHitCooldown{ 0.28f };
		float         _lightningImpactStress{ 10.0f };
		float         _lightningImpactChargeShare{ 0.40f };
		float         _lightningBreakArcaneShare{ 0.40f };
		float         _lightningSustainEssence{ 3.0f };
		float         _lightningSustainCharge{ 40.0f };
		float         _lightningPullRange{ 700.0f };
		float         _lightningPullForce{ 28.0f };
		float         _lightningPullPotential{ 12.0f };
		float         _lightningOrbitRadius{ 260.0f };
		float         _lightningOrbitRate{ 2.2f };
		float         _lightningEmpTime{ 4.0f };
		float         _lightningEmpRadius{ 600.0f };
		float         _lightningEmpDurability{ 18.0f };
		float         _lightningOverloadRadius{ 480.0f };
		float         _lightningShatterRadius{ 520.0f };
		float         _lightningShatterShare{ 0.25f };
		float         _lightningLingeringField{ 2.5f };
		float         _lightningChainShare{ 0.45f };
		bool          _lightningHurtsCaster{ false };
		bool          _lightningArcsOnFriendly{ false };
		bool          _lightningTriggersOnFriendly{ false };
		float         _lightningFriendlyDamage{ 0.25f };
		float         _lightningCasterDamage{ 0.05f };
		float         _lightningNeutralDamage{ 0.50f };
		float         _lightningFriendlyShove{ 0.40f };
		float         _lightningCasterShove{ 0.10f };
		float         _lightningNeutralShove{ 0.60f };

		bool          _meteorEnabled{ true };
		std::uint32_t _meteorPerEmitter{ 8 };
		std::size_t   _meteorMaxLive{ 96 };
		float         _meteorMass{ 28.0f };
		float         _meteorSpeed{ 1800.0f };
		float         _meteorRadius{ 36.0f };
		float         _meteorLifetime{ 4.5f };
		float         _meteorLaunchHeight{ 90.0f };
		float         _meteorConeSpread{ 0.28f };
		float         _meteorDrag{ 0.08f };
		float         _meteorGravity{ 720.0f };
		float         _meteorGroundDrop{ 520.0f };
		float         _meteorRestitution{ 0.45f };
		std::uint32_t _meteorRicochets{ 2 };
		float         _meteorEnergyToDamage{ 0.70f };
		float         _meteorThermal{ 18.0f };
		float         _meteorEnergyToShove{ 0.04f };
		float         _meteorMaxDamage{ 220.0f };
		float         _meteorKnockdownImpulse{ 500.0f };
		float         _meteorHitCooldown{ 0.20f };
		float         _meteorImpactStress{ 9.0f };
		float         _meteorBreakArcaneShare{ 0.40f };
		std::uint32_t _meteorShards{ 4 };
		float         _meteorShardShare{ 0.22f };
		float         _meteorShardSpeed{ 0.65f };
		float         _meteorCraterDuration{ 3.5f };
		float         _meteorEntropyThreshold{ 0.35f };
		float         _meteorRicochetBonus{ 0.18f };
		float         _meteorPullRange{ 420.0f };
		float         _meteorPullForce{ 8.0f };
		float         _meteorPullMassGain{ 4.0f };
		std::uint32_t _meteorPullDensity{ 6 };
		float         _meteorSustainEssence{ 6.0f };
		float         _meteorOverheatMult{ 1.45f };
		float         _meteorHomingTurn{ 0.0f };
		float         _meteorSeekerTurn{ 0.95f };
		float         _meteorHomingRange{ 2000.0f };
		float         _meteorRainHeight{ 520.0f };
		float         _meteorHailCountMult{ 2.5f };
		float         _meteorHailMassMult{ 0.35f };
		float         _meteorHailSpeedMult{ 1.45f };
		float         _meteorHailKnockdownMult{ 0.32f };
		float         _meteorHailDurabilityMult{ 0.40f };
		float         _meteorIronCountMult{ 0.4f };
		float         _meteorIronMassMult{ 2.4f };
		float         _meteorIronSpeedMult{ 0.8f };
		float         _meteorIronShardMult{ 2.5f };
		float         _meteorIronShoveMult{ 1.4f };
		float         _meteorRainSpreadMult{ 1.85f };
		float         _meteorRainCraterMult{ 2.2f };
		float         _meteorSeekerSpreadMult{ 0.40f };
		bool          _meteorHurtsCaster{ false };
		bool          _meteorShatterOnFriendly{ false };
		bool          _meteorTriggersOnFriendly{ false };
		float         _meteorFriendlyDamage{ 0.25f };
		float         _meteorCasterDamage{ 0.05f };
		float         _meteorNeutralDamage{ 0.50f };
		float         _meteorFriendlyShove{ 0.40f };
		float         _meteorCasterShove{ 0.10f };
		float         _meteorNeutralShove{ 0.60f };

		bool          _magmaEnabled{ true };
		std::size_t   _magmaMaxLive{ 8 };
		float         _magmaMass{ 96.0f };
		float         _magmaSpeed{ 1260.0f };
		float         _magmaRadius{ 48.0f };
		float         _magmaLifetime{ 6.5f };
		float         _magmaLaunchHeight{ 90.0f };
		float         _magmaDrag{ 0.12f };
		float         _magmaGravity{ 180.0f };
		float         _magmaGroundDrop{ 220.0f };
		float         _magmaHeatFieldRadius{ 140.0f };
		float         _magmaHeatDOT{ 16.0f };
		float         _magmaHeatCrackedMul{ 1.55f };
		float         _magmaCrackSpeedMul{ 0.82f };
		float         _magmaPressureRate{ 28.0f };
		float         _magmaDurability{ 160.0f };
		float         _magmaCrackFraction{ 0.66f };
		float         _magmaRuptureFraction{ 0.33f };
		float         _magmaImpactStress{ 12.0f };
		float         _magmaEnergyToDamage{ 0.0000020f };
		float         _magmaEnergyToShove{ 0.05f };
		float         _magmaMaxDamage{ 280.0f };
		float         _magmaKnockdownImpulse{ 520.0f };
		float         _magmaHitCooldown{ 0.22f };
		float         _magmaBreakArcaneShare{ 0.45f };
		std::uint32_t _magmaSlag{ 6 };
		float         _magmaSlagShare{ 0.22f };
		float         _magmaSlagSpeed{ 0.70f };
		float         _magmaLavaDuration{ 5.5f };
		float         _magmaNovaRadius{ 420.0f };
		float         _magmaNovaDamageScale{ 0.85f };
		float         _magmaInstability{ 0.08f };
		float         _magmaBasaltMassMul{ 1.7f };
		float         _magmaBasaltDOTMul{ 0.45f };
		float         _magmaPyroSlagMul{ 2.2f };
		float         _magmaPyroNovaMul{ 1.35f };
		float         _magmaSulfurDOTMul{ 1.4f };
		float         _magmaVolcanicHeatMul{ 1.35f };
		float         _magmaVolcanicPoolMul{ 1.5f };
		bool          _magmaHurtsCaster{ false };
		bool          _magmaTriggersOnFriendly{ false };
		bool          _magmaSlagHitsFriendly{ false };
		float         _magmaFriendlyDamage{ 0.25f };
		float         _magmaFriendlyLava{ 0.22f };
		float         _magmaCasterDamage{ 0.05f };
		float         _magmaNeutralDamage{ 0.50f };
		float         _magmaFriendlyShove{ 0.40f };
		float         _magmaCasterShove{ 0.10f };
		float         _magmaNeutralShove{ 0.60f };
		float         _magmaIntactScale{ 1.00f };
		float         _magmaCrackedScale{ 1.18f };
		float         _magmaRuptureScale{ 1.42f };
		float         _magmaShellHeat{ 52.0f };
		float         _magmaCoreFill{ 2.80f };

		bool          _electricEnabled{ true };
		std::size_t   _electricMaxLive{ 6 };
		float         _electricMass{ 6.0f };
		float         _electricSpeed{ 280.0f };
		float         _electricRadius{ 56.0f };
		float         _electricLifetime{ 8.0f };
		float         _electricLaunchHeight{ 40.0f };
		float         _electricChargeCapacity{ 80.0f };
		float         _electricLeakRate{ 1.2f };
		float         _electricArcRange{ 840.0f };
		float         _electricArcDamage{ 18.0f };
		float         _electricArcTransfer{ 0.22f };
		float         _electricArcCooldown{ 0.35f };
		std::uint32_t _electricChainCount{ 4 };
		float         _electricChainShare{ 0.55f };
		float         _electricPulsePeriod{ 1.4f };
		float         _electricNovaRadius{ 420.0f };
		float         _electricEmpRadius{ 520.0f };
		float         _electricEmpTime{ 3.0f };
		float         _electricInstabilityGain{ 0.08f };
		float         _electricMaxDamage{ 160.0f };
		float         _electricHitCooldown{ 0.22f };
		float         _electricEnergyToDamage{ 0.00020f };
		float         _electricEnergyToShove{ 0.00002f };
		float         _electricContactElectric{ 22.0f };
		float         _electricImpactStress{ 4.0f };
		bool          _electricTrackMesh{ true };
		std::uint32_t _electricShellCount{ 6 };
		std::uint32_t _electricArcCount{ 8 };
		std::uint32_t _electricFragments{ 5 };
		float         _electricFragmentShare{ 0.18f };
		float         _electricFragmentSpeed{ 0.75f };
		float         _electricFragmentLife{ 2.5f };
		bool          _electricFragmentHitsFriendly{ false };
		float         _electricBreakArcaneShare{ 0.40f };
		float         _electricLingeringField{ 1.8f };
		bool          _electricHurtsCaster{ false };
		bool          _electricArcsOnFriendly{ false };
		float         _electricFriendlyDamage{ 0.25f };
		float         _electricCasterDamage{ 0.05f };
		float         _electricNeutralDamage{ 0.50f };

		bool          _miniTwisterEnabled{ true };
		std::size_t   _miniTwisterMaxLive{ 4 };
		float         _miniTwisterRadius{ 2.2f };
		float         _miniTwisterSpinRate{ 9.0f };
		float         _miniTwisterLift{ 14.0f };
		float         _miniTwisterPull{ 16.0f };
		float         _miniTwisterShearDps{ 18.0f };
		float         _miniTwisterTime{ 1.4f };
		float         _miniTwisterScatterImpulse{ 1.2f };
		float         _miniTwisterChargeRef{ 16.0f };
		float         _miniTwisterMaxDamage{ 80.0f };
		float         _miniTwisterHitCooldown{ 0.18f };
		bool          _miniTwisterHurtsCaster{ false };
		bool          _miniTwisterHurtsFriendly{ false };
		bool          _miniTwisterIngestFluids{ true };
		float         _miniTwisterIngestDpsMul{ 1.35f };
		float         _miniTwisterTurbulence{ 0.10f };
		std::size_t   _miniTwisterTrailMax{ 4 };
		float         _miniTwisterTrailSpacing{ 1.4f };
		float         _miniTwisterTrailRadiusMul{ 0.55f };
		float         _miniTwisterTrailLifeMul{ 0.50f };

		bool          _burgeoningEnabled{ true };
		std::size_t   _burgeoningMaxLive{ 3 };
		float         _burgeoningRadius{ 4.0f };
		float         _burgeoningRate{ 3.5f };
		float         _burgeoningBind{ 80.0f };
		float         _burgeoningBloomDamage{ 16.0f };
		float         _burgeoningTime{ 3.0f };
		float         _burgeoningNutrient{ 1.0f };
		float         _burgeoningChargeRef{ 18.0f };
		float         _burgeoningMaxDamage{ 80.0f };
		float         _burgeoningHitCooldown{ 0.18f };
		bool          _burgeoningHurtsCaster{ false };
		bool          _burgeoningHurtsFriendly{ false };

		bool          _hostOfChainsEnabled{ true };
		std::size_t   _hostOfChainsMaxLive{ 3 };
		std::uint32_t _hostOfChainsMaxLinks{ 4 };
		float         _hostOfChainsRadius{ 6.0f };
		float         _hostOfChainsPropRate{ 0.80f };
		float         _hostOfChainsTension{ 400.0f };
		float         _hostOfChainsEnergyPerLink{ 8.0f };
		float         _hostOfChainsCollapse{ 48.0f };
		float         _hostOfChainsTime{ 4.0f };
		float         _hostOfChainsCrush{ 12.0f };
		float         _hostOfChainsPulse{ 10.0f };
		float         _hostOfChainsChargeRef{ 22.0f };
		float         _hostOfChainsMaxDamage{ 80.0f };
		float         _hostOfChainsHitCooldown{ 0.20f };
		bool          _hostOfChainsHurtsCaster{ false };
		bool          _hostOfChainsHurtsFriendly{ false };

		bool          _shadowVortexEnabled{ true };
		std::size_t   _shadowVortexMaxLive{ 3 };
		float         _shadowVortexRadius{ 6.0f };
		float         _shadowVortexPull{ 18.0f };
		float         _shadowVortexShearDps{ 45.0f };
		float         _shadowVortexInstabilityAmp{ 4.0f };
		float         _shadowVortexVisibility{ 0.40f };
		float         _shadowVortexTime{ 8.0f };
		float         _shadowVortexGrowth{ 0.40f };
		std::string   _shadowVortexAnchor{ "field" };
		float         _shadowVortexOrbSpeed{ 4.0f };
		float         _shadowVortexMaxDamage{ 120.0f };
		float         _shadowVortexHitCooldown{ 0.20f };
		float         _shadowVortexOxygenCost{ 0.010f };
		float         _shadowVortexInstabilityGain{ 0.15f };
		bool          _shadowVortexHurtsCaster{ false };
		bool          _shadowVortexHurtsFriendly{ false };

		bool          _electricChargeEnabled{ true };
		std::size_t   _electricChargeMaxLive{ 3 };
		float         _electricChargeLevel{ 1.0f };
		float         _electricChargeMax{ 3.0f };
		float         _electricChargeMinCast{ 0.35f };
		float         _electricChargeBaseDamage{ 60.0f };
		std::uint32_t _electricChargeChainCount{ 3 };
		float         _electricChargeChainRange{ 8.0f };
		float         _electricChargeBoltReach{ 18.0f };
		float         _electricChargeFieldRadius{ 4.0f };
		float         _electricChargeTime{ 1.8f };
		float         _electricChargeTimeMin{ 0.5f };
		float         _electricChargeTimeMax{ 3.0f };
		float         _electricChargeDischargeDelay{ 0.2f };
		float         _electricChargeOvercharge{ 1.5f };
		float         _electricChargeOverchargePenalty{ 4.0f };
		float         _electricChargeInstabilityPerSecond{ 2.0f };
		float         _electricChargeInstabilityGain{ 0.12f };
		float         _electricChargeOxygenCost{ 0.008f };
		float         _electricChargeDuration{ 8.0f };
		float         _electricChargeDurationMin{ 4.0f };
		float         _electricChargeDurationMax{ 12.0f };
		std::string   _electricChargeMode{ "bolt" };
		float         _electricChargeLaunchHeight{ 100.0f };
		float         _electricChargeEnergyToShove{ 0.030f };
		float         _electricChargeMaxDamage{ 180.0f };
		float         _electricChargeHitCooldown{ 0.18f };
		float         _electricChargeHopFalloff{ 0.72f };
		float         _electricChargeTickInterval{ 0.22f };
		float         _electricChargeNoiseAmp{ 28.0f };
		float         _electricChargeOrbitSpeed{ 2.4f };
		float         _electricChargeGrowth{ 0.40f };
		float         _electricChargeCapacitorLife{ 1.35f };
		float         _electricChargeCapacitorDamage{ 1.25f };
		bool          _electricChargeHurtsCaster{ false };
		bool          _electricChargeHurtsFriendly{ false };

		bool          _horologyEnabled{ true };
		std::size_t   _horologyMaxLive{ 6 };
		float         _horologyDuration{ 6.0f };
		float         _horologyRadius{ 2.4f };
		float         _horologyDamage{ 18.0f };
		float         _horologySpeed{ 0.0f };
		float         _horologyLaunchHeight{ 1.0f };
		float         _horologyPlaceRange{ 8.0f };
		float         _horologyArmTime{ 0.35f };
		float         _horologyTickInterval{ 0.45f };
		bool          _horologyFlying{ false };
		bool          _horologyPayloadOnly{ false };

		bool          _steamconeEnabled{ true };
		std::size_t   _steamconeMaxLive{ 6 };
		float         _steamconeDuration{ 6.0f };
		float         _steamconeRadius{ 2.4f };
		float         _steamconeDamage{ 18.0f };
		float         _steamconeSpeed{ 0.0f };
		float         _steamconeLaunchHeight{ 1.0f };
		float         _steamconePlaceRange{ 8.0f };
		float         _steamconeArmTime{ 0.35f };
		float         _steamconeTickInterval{ 0.45f };
		bool          _steamconeFlying{ false };
		bool          _steamconePayloadOnly{ false };

		bool          _ratchetEnabled{ true };
		std::size_t   _ratchetMaxLive{ 6 };
		float         _ratchetDuration{ 6.0f };
		float         _ratchetRadius{ 2.4f };
		float         _ratchetDamage{ 18.0f };
		float         _ratchetSpeed{ 0.0f };
		float         _ratchetLaunchHeight{ 1.0f };
		float         _ratchetPlaceRange{ 8.0f };
		float         _ratchetArmTime{ 0.35f };
		float         _ratchetTickInterval{ 0.45f };
		bool          _ratchetFlying{ false };
		bool          _ratchetPayloadOnly{ false };

		bool          _cograilEnabled{ true };
		std::size_t   _cograilMaxLive{ 6 };
		float         _cograilDuration{ 6.0f };
		float         _cograilRadius{ 2.4f };
		float         _cograilDamage{ 18.0f };
		float         _cograilSpeed{ 28.0f };
		float         _cograilLaunchHeight{ 1.0f };
		float         _cograilPlaceRange{ 8.0f };
		float         _cograilArmTime{ 0.35f };
		float         _cograilTickInterval{ 0.45f };
		bool          _cograilFlying{ true };
		bool          _cograilPayloadOnly{ false };

		bool          _glyphEnabled{ true };
		std::size_t   _glyphMaxLive{ 6 };
		float         _glyphDuration{ 6.0f };
		float         _glyphRadius{ 2.4f };
		float         _glyphDamage{ 18.0f };
		float         _glyphSpeed{ 0.0f };
		float         _glyphLaunchHeight{ 1.0f };
		float         _glyphPlaceRange{ 8.0f };
		float         _glyphArmTime{ 0.35f };
		float         _glyphTickInterval{ 0.45f };
		bool          _glyphFlying{ false };
		bool          _glyphPayloadOnly{ false };

		bool          _watchruneEnabled{ true };
		std::size_t   _watchruneMaxLive{ 6 };
		float         _watchruneDuration{ 6.0f };
		float         _watchruneRadius{ 2.4f };
		float         _watchruneDamage{ 18.0f };
		float         _watchruneSpeed{ 0.0f };
		float         _watchruneLaunchHeight{ 1.0f };
		float         _watchrunePlaceRange{ 8.0f };
		float         _watchruneArmTime{ 0.35f };
		float         _watchruneTickInterval{ 0.45f };
		bool          _watchruneFlying{ false };
		bool          _watchrunePayloadOnly{ false };

		bool          _laneEnabled{ true };
		std::size_t   _laneMaxLive{ 6 };
		float         _laneDuration{ 6.0f };
		float         _laneRadius{ 2.4f };
		float         _laneDamage{ 18.0f };
		float         _laneSpeed{ 0.0f };
		float         _laneLaunchHeight{ 1.0f };
		float         _lanePlaceRange{ 8.0f };
		float         _laneArmTime{ 0.35f };
		float         _laneTickInterval{ 0.45f };
		bool          _laneFlying{ false };
		bool          _lanePayloadOnly{ false };

		bool          _starspikeEnabled{ true };
		std::size_t   _starspikeMaxLive{ 6 };
		float         _starspikeDuration{ 6.0f };
		float         _starspikeRadius{ 2.4f };
		float         _starspikeDamage{ 18.0f };
		float         _starspikeSpeed{ 28.0f };
		float         _starspikeLaunchHeight{ 1.0f };
		float         _starspikePlaceRange{ 8.0f };
		float         _starspikeArmTime{ 0.35f };
		float         _starspikeTickInterval{ 0.45f };
		bool          _starspikeFlying{ true };
		bool          _starspikePayloadOnly{ false };

		bool          _umbraEnabled{ true };
		std::size_t   _umbraMaxLive{ 6 };
		float         _umbraDuration{ 6.0f };
		float         _umbraRadius{ 2.4f };
		float         _umbraDamage{ 18.0f };
		float         _umbraSpeed{ 0.0f };
		float         _umbraLaunchHeight{ 1.0f };
		float         _umbraPlaceRange{ 8.0f };
		float         _umbraArmTime{ 0.35f };
		float         _umbraTickInterval{ 0.45f };
		bool          _umbraFlying{ false };
		bool          _umbraPayloadOnly{ false };

		bool          _stakeEnabled{ true };
		std::size_t   _stakeMaxLive{ 6 };
		float         _stakeDuration{ 6.0f };
		float         _stakeRadius{ 2.4f };
		float         _stakeDamage{ 18.0f };
		float         _stakeSpeed{ 0.0f };
		float         _stakeLaunchHeight{ 1.0f };
		float         _stakePlaceRange{ 8.0f };
		float         _stakeArmTime{ 0.35f };
		float         _stakeTickInterval{ 0.45f };
		bool          _stakeFlying{ false };
		bool          _stakePayloadOnly{ false };

		bool          _prismEnabled{ true };
		std::size_t   _prismMaxLive{ 6 };
		float         _prismDuration{ 6.0f };
		float         _prismRadius{ 2.4f };
		float         _prismDamage{ 18.0f };
		float         _prismSpeed{ 0.0f };
		float         _prismLaunchHeight{ 1.0f };
		float         _prismPlaceRange{ 8.0f };
		float         _prismArmTime{ 0.35f };
		float         _prismTickInterval{ 0.45f };
		bool          _prismFlying{ false };
		bool          _prismPayloadOnly{ false };

		bool          _cryocrustEnabled{ true };
		std::size_t   _cryocrustMaxLive{ 6 };
		float         _cryocrustDuration{ 6.0f };
		float         _cryocrustRadius{ 2.4f };
		float         _cryocrustDamage{ 18.0f };
		float         _cryocrustSpeed{ 0.0f };
		float         _cryocrustLaunchHeight{ 1.0f };
		float         _cryocrustPlaceRange{ 8.0f };
		float         _cryocrustArmTime{ 0.35f };
		float         _cryocrustTickInterval{ 0.45f };
		bool          _cryocrustFlying{ false };
		bool          _cryocrustPayloadOnly{ true };

		bool          _tacticsdashEnabled{ true };
		std::size_t   _tacticsdashMaxLive{ 6 };
		float         _tacticsdashDuration{ 6.0f };
		float         _tacticsdashRadius{ 2.4f };
		float         _tacticsdashDamage{ 18.0f };
		float         _tacticsdashSpeed{ 0.0f };
		float         _tacticsdashLaunchHeight{ 1.0f };
		float         _tacticsdashPlaceRange{ 8.0f };
		float         _tacticsdashArmTime{ 0.35f };
		float         _tacticsdashTickInterval{ 0.45f };
		bool          _tacticsdashFlying{ false };
		bool          _tacticsdashPayloadOnly{ false };

		bool          _breachmarkEnabled{ true };
		std::size_t   _breachmarkMaxLive{ 6 };
		float         _breachmarkDuration{ 6.0f };
		float         _breachmarkRadius{ 2.4f };
		float         _breachmarkDamage{ 18.0f };
		float         _breachmarkSpeed{ 0.0f };
		float         _breachmarkLaunchHeight{ 1.0f };
		float         _breachmarkPlaceRange{ 8.0f };
		float         _breachmarkArmTime{ 0.35f };
		float         _breachmarkTickInterval{ 0.45f };
		bool          _breachmarkFlying{ false };
		bool          _breachmarkPayloadOnly{ true };

		bool          _tracernetEnabled{ true };
		std::size_t   _tracernetMaxLive{ 6 };
		float         _tracernetDuration{ 6.0f };
		float         _tracernetRadius{ 2.4f };
		float         _tracernetDamage{ 18.0f };
		float         _tracernetSpeed{ 0.0f };
		float         _tracernetLaunchHeight{ 1.0f };
		float         _tracernetPlaceRange{ 8.0f };
		float         _tracernetArmTime{ 0.35f };
		float         _tracernetTickInterval{ 0.45f };
		bool          _tracernetFlying{ false };
		bool          _tracernetPayloadOnly{ true };

		bool          _pilotsealEnabled{ true };
		std::size_t   _pilotsealMaxLive{ 6 };
		float         _pilotsealDuration{ 6.0f };
		float         _pilotsealRadius{ 2.4f };
		float         _pilotsealDamage{ 18.0f };
		float         _pilotsealSpeed{ 0.0f };
		float         _pilotsealLaunchHeight{ 1.0f };
		float         _pilotsealPlaceRange{ 8.0f };
		float         _pilotsealArmTime{ 0.35f };
		float         _pilotsealTickInterval{ 0.45f };
		bool          _pilotsealFlying{ false };
		bool          _pilotsealPayloadOnly{ false };

		bool          _gravtetherEnabled{ true };
		std::size_t   _gravtetherMaxLive{ 6 };
		float         _gravtetherDuration{ 6.0f };
		float         _gravtetherRadius{ 2.4f };
		float         _gravtetherDamage{ 18.0f };
		float         _gravtetherSpeed{ 0.0f };
		float         _gravtetherLaunchHeight{ 1.0f };
		float         _gravtetherPlaceRange{ 8.0f };
		float         _gravtetherArmTime{ 0.35f };
		float         _gravtetherTickInterval{ 0.45f };
		bool          _gravtetherFlying{ false };
		bool          _gravtetherPayloadOnly{ false };

		bool          _latticeEnabled{ true };
		std::size_t   _latticeMaxLive{ 6 };
		float         _latticeDuration{ 6.0f };
		float         _latticeRadius{ 2.4f };
		float         _latticeDamage{ 18.0f };
		float         _latticeSpeed{ 0.0f };
		float         _latticeLaunchHeight{ 1.0f };
		float         _latticePlaceRange{ 8.0f };
		float         _latticeArmTime{ 0.35f };
		float         _latticeTickInterval{ 0.45f };
		bool          _latticeFlying{ false };
		bool          _latticePayloadOnly{ false };

		bool          _needleShowerEnabled{ true };
		std::size_t   _needleShowerMaxLive{ 2 };
		std::size_t   _needleShowerMaxNeedles{ 32 };
		std::uint32_t _needleShowerMaxGas{ 10 };
		bool          _needleShowerHoldToChannel{ true };
		float         _needleShowerChannelTime{ 6.0f };
		float         _needleShowerMinDuration{ 0.35f };
		float         _needleShowerShardRate{ 6.0f };
		float         _needleShowerShardSpeed{ 45.0f };
		float         _needleShowerShardDamage{ 18.0f };
		float         _needleShowerShardRadius{ 0.18f };
		float         _needleShowerGasDuration{ 0.6f };
		float         _needleShowerGasRadius{ 1.2f };
		float         _needleShowerPhaseChance{ 0.30f };
		float         _needleShowerChillPerHit{ 1.0f };
		float         _needleShowerStacksToFreeze{ 6.0f };
		float         _needleShowerFreezeVuln{ 2.5f };
		float         _needleShowerFreezeDuration{ 2.5f };
		float         _needleShowerChillDecay{ 0.40f };
		float         _needleShowerChillSoak{ 8.0f };
		float         _needleShowerBleedChance{ 0.12f };
		float         _needleShowerBleedDps{ 6.0f };
		float         _needleShowerBleedDuration{ 3.0f };
		float         _needleShowerFractureThreshold{ 28.0f };
		float         _needleShowerFractureChance{ 0.22f };
		float         _needleShowerFractureCooldown{ 0.80f };
		float         _needleShowerFractureMul{ 2.2f };
		float         _needleShowerEssencePerSecond{ 22.0f };
		float         _needleShowerInstabilityPerSecond{ 4.0f };
		float         _needleShowerInstabilityGain{ 0.10f };
		float         _needleShowerLaunchHeight{ 100.0f };
		float         _needleShowerEnergyToShove{ 0.022f };
		float         _needleShowerMaxDamage{ 90.0f };
		float         _needleShowerHitCooldown{ 0.12f };
		float         _needleShowerConeSpread{ 0.12f };
		float         _needleShowerNeedleLife{ 1.6f };
		float         _needleShowerTickInterval{ 0.35f };
		float         _needleShowerFieldRadius{ 2.4f };
		float         _needleShowerFieldRange{ 12.0f };
		float         _needleShowerSeedLife{ 4.0f };
		std::uint32_t _needleShowerInterruptBurst{ 8 };
		float         _needleShowerOrbitSpeed{ 2.6f };
		float         _needleShowerGasChillPerSecond{ 1.2f };
		float         _needleShowerGasSlow{ 0.35f };
		float         _needleShowerCapacitorGain{ 12.0f };
		float         _needleShowerCapacitorDamage{ 0.08f };
		std::string   _needleShowerMode{ "shower" };
		bool          _needleShowerHurtsCaster{ false };
		bool          _needleShowerHurtsFriendly{ false };

		bool          _magneticTwisterEnabled{ true };
		std::size_t   _magneticTwisterMaxLive{ 3 };
		std::size_t   _magneticTwisterMaxMagnetized{ 12 };
		std::uint32_t _magneticTwisterMaxLooseMetal{ 16 };
		float         _magneticTwisterRadius{ 6.0f };
		float         _magneticTwisterCoreRadius{ 1.5f };
		float         _magneticTwisterRotation{ 120.0f };
		float         _magneticTwisterPull{ 1.5f };
		float         _magneticTwisterTorque{ 18.0f };
		float         _magneticTwisterLift{ 4.0f };
		float         _magneticTwisterDuration{ 8.0f };
		float         _magneticTwisterEssencePerSecond{ 8.0f };
		float         _magneticTwisterInstabilityPerSecond{ 4.0f };
		float         _magneticTwisterAffinity{ 1.25f };
		float         _magneticTwisterMagnetizeDuration{ 4.0f };
		float         _magneticTwisterHarvestRate{ 6.0f };
		float         _magneticTwisterHarvestInstability{ 0.35f };
		float         _magneticTwisterShear{ 22.0f };
		float         _magneticTwisterPulse{ 1.4f };
		float         _magneticTwisterMaxDamage{ 80.0f };
		float         _magneticTwisterHitCooldown{ 0.20f };
		float         _magneticTwisterOxygenCost{ 0.010f };
		float         _magneticTwisterInstabilityGain{ 0.12f };
		std::string   _magneticTwisterMode{ "sweep" };
		bool          _magneticTwisterUniversal{ false };
		bool          _magneticTwisterHurtsCaster{ false };
		bool          _magneticTwisterHurtsFriendly{ false };

		bool          _shrinkwarpEnabled{ true };
		std::size_t   _shrinkwarpMaxLive{ 1 };
		bool          _shrinkwarpHoldToChannel{ true };
		float         _shrinkwarpChannelMax{ 6.0f };
		float         _shrinkwarpMinDuration{ 0.20f };
		float         _shrinkwarpShrinkFactor{ 0.35f };
		float         _shrinkwarpWarpLength{ 10.0f };
		float         _shrinkwarpWarpSpeed{ 22.0f };
		float         _shrinkwarpTunnelRadius{ 1.2f };
		float         _shrinkwarpProjectileScale{ 0.50f };
		float         _shrinkwarpMomentumScale{ 0.60f };
		float         _shrinkwarpDualCastSpeed{ 1.30f };
		float         _shrinkwarpDualCastEssence{ 1.50f };
		float         _shrinkwarpDualCastInstability{ 1.60f };
		float         _shrinkwarpEssencePerSecond{ 18.0f };
		float         _shrinkwarpInstabilityPerSecond{ 3.0f };
		float         _shrinkwarpInstabilityGain{ 0.10f };
		float         _shrinkwarpExitBurstChance{ 0.20f };
		float         _shrinkwarpExitBurstRadius{ 2.5f };
		float         _shrinkwarpExitBurstDamage{ 18.0f };
		float         _shrinkwarpCapacitorDamage{ 0.35f };
		float         _shrinkwarpHeavyDamage{ 40.0f };
		float         _shrinkwarpMaxWarpPerWindow{ 24.0f };
		float         _shrinkwarpWarpWindow{ 8.0f };
		float         _shrinkwarpSteer{ 0.12f };
		float         _shrinkwarpOxygenCost{ 0.008f };
		float         _shrinkwarpMaxDamage{ 48.0f };
		float         _shrinkwarpTickInterval{ 0.22f };
		float         _shrinkwarpBurstCooldown{ 0.80f };
		std::string   _shrinkwarpMode{ "tunnel" };

		bool          _spiralEnabled{ true };
		std::size_t   _spiralMaxLive{ 3 };
		std::size_t   _spiralMaxIcicles{ 64 };
		std::uint32_t _spiralSegments{ 10 };
		float         _spiralSegmentMass{ 18.0f };
		float         _spiralOmega{ 2.2f };
		float         _spiralRadius{ 420.0f };
		float         _spiralHeight{ 280.0f };
		float         _spiralBuild{ 1.2f };
		float         _spiralLifetime{ 8.0f };
		float         _spiralSustainEssence{ 8.0f };
		float         _spiralSustainPullMult{ 1.55f };
		float         _spiralIcicleRate{ 6.0f };
		float         _spiralIcicleMass{ 12.0f };
		float         _spiralIcicleSpeed{ 1600.0f };
		float         _spiralIcicleLifetime{ 1.8f };
		float         _spiralIcicleRadius{ 28.0f };
		float         _spiralIcicleDrag{ 0.12f };
		float         _spiralEnergyToDamage{ 0.70f };
		float         _spiralEnergyToShove{ 0.04f };
		float         _spiralMaxDamage{ 180.0f };
		float         _spiralKnockdownImpulse{ 450.0f };
		float         _spiralHitCooldown{ 0.18f };
		float         _spiralImpactStress{ 6.0f };
		float         _spiralBreakArcaneShare{ 0.40f };
		std::uint32_t _spiralShards{ 5 };
		float         _spiralShardShare{ 0.20f };
		float         _spiralShardSpeed{ 0.70f };
		float         _spiralCraterDuration{ 3.0f };
		std::uint32_t _spiralBindStacks{ 3 };
		float         _spiralBindEssence{ 4.0f };
		float         _spiralVortexRadius{ 380.0f };
		float         _spiralVortexPull{ 10.0f };
		float         _spiralSlowMax{ 0.65f };
		float         _spiralHomingTurn{ 1.8f };
		float         _spiralHomingRange{ 900.0f };
		float         _spiralNeedlesRateMult{ 2.4f };
		float         _spiralNeedlesMassMult{ 0.35f };
		float         _spiralNeedlesSpeedMult{ 1.4f };
		float         _spiralNeedlesDurMult{ 0.40f };
		float         _spiralCycloneOmegaMult{ 1.8f };
		float         _spiralCycloneMassMult{ 2.2f };
		float         _spiralCycloneRateMult{ 0.45f };
		float         _spiralAnchorOmegaMult{ 0.45f };
		float         _spiralAnchorVortexMult{ 1.7f };
		float         _spiralAnchorLifeMult{ 1.5f };
		float         _spiralMagnetPullMult{ 1.6f };
		bool          _spiralHurtsCaster{ false };
		bool          _spiralTriggersOnFriendly{ false };
		float         _spiralFriendlyDamage{ 0.25f };
		float         _spiralCasterDamage{ 0.05f };
		float         _spiralNeutralDamage{ 0.50f };
		float         _spiralFriendlyShove{ 0.40f };
		float         _spiralCasterShove{ 0.10f };
		float         _spiralNeutralShove{ 0.60f };
		bool          _frostshardEnabled{ true };
		float         _frostshardChargeSeconds{ 1.40f };
		float         _frostshardDmgLo{ 0.80f };
		float         _frostshardDmgHi{ 1.50f };
		float         _frostshardRangeLo{ 0.75f };
		float         _frostshardRangeHi{ 1.40f };
		float         _frostshardChill{ 25.0f };

		bool          _frostwallEnabled{ true };
		std::string   _frostwallEditorID{ "Arc_Spell_Frostwall" };
		float         _frostwallLaunchHeight{ 100.0f };
		float         _frostwallSeedSpeed{ 2100.0f };
		float         _frostwallSeedRadius{ 28.0f };
		float         _frostwallSeedLife{ 2.8f };
		float         _frostwallGravity{ 980.0f };
		float         _frostwallGroundDrop{ 420.0f };
		float         _frostwallHeight{ 3.0f };
		float         _frostwallWidth{ 4.0f };
		float         _frostwallThickness{ 0.4f };
		float         _frostwallDuration{ 9.0f };
		float         _frostwallHpBase{ 200.0f };
		float         _frostwallHpPerThickness{ 50.0f };
		float         _frostwallFreezeRadius{ 2.5f };
		float         _frostwallFreezeChill{ 28.0f };
		float         _frostwallFreezeDamage{ 22.0f };
		float         _frostwallContactInterval{ 0.20f };
		float         _frostwallContactChill{ 10.0f };
		float         _frostwallContactDamage{ 6.0f };
		float         _frostwallContactShove{ 0.55f };
		float         _frostwallContactHpDrain{ 4.0f };
		std::uint32_t _frostwallShardMin{ 6 };
		std::uint32_t _frostwallShardMax{ 12 };
		float         _frostwallShardDamage{ 15.0f };
		float         _frostwallShardSpeed{ 1700.0f };
		float         _frostwallShardRadius{ 18.0f };
		float         _frostwallShardLife{ 1.2f };
		float         _frostwallShardChill{ 16.0f };
		float         _frostwallShardShove{ 4.0f };
		float         _frostwallMaxDamage{ 180.0f };
		float         _frostwallChargeRef{ 20.0f };
		std::size_t   _frostwallMaxLive{ 3 };
		std::size_t   _frostwallMaxSeeds{ 6 };
		bool          _frostwallHurtsCaster{ false };
		std::string   _frostwallCollisionObject{ "Arc_STAT_Frostwall" };

		bool          _orbitEnabled{ true };
		std::size_t   _orbitMaxLive{ 16 };
		float         _orbitRadius{ 260.0f };
		float         _orbitOmega{ 4.2f };
		float         _orbitPlaneTilt{ 0.0f };
		float         _orbitMaxMass{ 80.0f };
		float         _orbitCentripetal{ 1.0f };
		float         _orbitChargePerPass{ 0.0f };
		std::uint32_t _orbitPassesToBurst{ 0 };
		float         _orbitDecayTime{ 8.0f };
		std::uint32_t _orbitCollision{ 0 };
		float         _orbitCraterDuration{ 2.4f };
		float         _orbitEnergyToDamage{ 0.70f };
		float         _orbitEnergyToShove{ 0.04f };
		float         _orbitMaxDamage{ 160.0f };
		float         _orbitHitCooldown{ 0.28f };
		float         _orbitAttractRate{ 0.35f };
		float         _orbitRepelRate{ 0.25f };
		bool          _orbitHurtsCaster{ false };
		float         _orbitFriendlyDamage{ 0.25f };
		float         _orbitCasterDamage{ 0.05f };
		float         _orbitNeutralDamage{ 0.50f };
		float         _orbitFriendlyShove{ 0.40f };
		float         _orbitCasterShove{ 0.10f };
		float         _orbitNeutralShove{ 0.60f };

		bool          _tkEnabled{ true };
		std::size_t   _tkMaxLive{ 2 };
		float         _tkDuration{ 6.0f };
		float         _tkTickInterval{ 0.30f };
		float         _tkRange{ 1400.0f };
		float         _tkHoldDistance{ 280.0f };
		float         _tkLiftHeight{ 120.0f };
		float         _tkEssence{ 10.0f };
		float         _tkEnergyToDamage{ 0.55f };
		float         _tkEnergyToShove{ 0.03f };
		float         _tkMaxDamage{ 260.0f };
		bool          _tkHurtsCaster{ false };
		std::uint32_t _tkMaxHeld{ 4 };
		float         _tkStiffness{ 0.85f };
		float         _tkCrush{ 22.0f };
		float         _tkThrowForce{ 16.0f };
		float         _tkSlamForce{ 18.0f };
		float         _tkOrbitRadius{ 320.0f };
		float         _tkOrbitRate{ 2.2f };
		float         _tkShieldDistance{ 160.0f };
		float         _tkScatterForce{ 14.0f };
		float         _tkRestrainDrain{ 16.0f };
		float         _tkMassToPotential{ 8.0f };

		bool          _chargedRunesEnabled{ true };
		float         _chargedRunesChargeRate{ 6.0f };
		float         _chargedRunesMaxCharge{ 100.0f };
		std::string   _chargedRunesDischargeType{ "Burst" };
		float         _chargedRunesBurstRadius{ 300.0f }; // legacy units (~4.3 m); metres after load
		float         _chargedRunesBurstDamageScale{ 12.0f };
		float         _chargedRunesChainChance{ 0.18f };
		std::uint32_t _chargedRunesChainCap{ 6 };
		float         _chargedRunesAutoFailThreshold{ 0.95f };
		float         _chargedRunesUpkeepPerSecond{ 0.8f };
		std::size_t   _chargedRunesMaxLive{ 8 };
		bool          _hollowBurstEnabled{ true };
		float         _hollowBurstDamageFrac{ 0.40f };
		float         _hollowBurstRadius{ 140.0f }; // ~2 m micro-void
		float         _hollowBurstMaxDamage{ 180.0f };
		bool          _hollowBurstHurtsFriendly{ false };
		bool          _magitechMechEnabled{ true };
		std::string   _magitechMechFile{ "MagiTechMechs.json" };
		std::uint32_t _magitechMechCycleKey{ 0x21 };    // F
		std::uint32_t _magitechMechAbility1Key{ 0x10 }; // Q
		std::uint32_t _magitechMechAbility2Key{ 0x13 }; // R
		std::uint32_t _magitechMechAbility3Key{ 0x14 }; // T
		float         _magitechMechBleedThrough{ 0.20f };
		bool          _magitechMechCockpitSeal{ true };
		float         _magitechMechO2ToHull{ 0.40f };
		float         _magitechMechEnvToHull{ 0.50f };
		float         _magitechMechCo2ToHull{ 0.25f };
		bool          _patternEchoEnabled{ true };
		std::uint32_t _patternEchoExtraCap{ 1 };
		float         _chargedRunesConductivityMul{ 1.6f };

		bool  _wildmagicEnabled{ true };
		float _wildmagicInstabilityGain{ 0.35f };
		float _wildmagicTriggerChaos{ 0.08f };
		float _wildmagicMutationChance{ 0.25f };
		float _wildmagicElementalDriftRate{ 0.10f };
		float _wildmagicEnergyLeakRadius{ 500.0f };
		float _wildmagicFriendlyDamage{ 0.25f };
		bool  _wildmagicRiskMode{ false };
		float _wildmagicChaosBurstScale{ 0.35f };
		float _wildmagicPulseRadius{ 400.0f };
		float _wildmagicPulseDamageScale{ 10.0f };

		bool        _magitechEnabled{ true };
		std::string _magitechModifiers{ "MagiTechModifiers.json" };
		bool        _magitechConsumeSockets{ true };
		std::uint32_t _magitechSocketKey{ 0x22 };
		std::uint32_t _magitechSphereKey{ 0x2F };
		std::uint32_t _magitechFuseKey{ 0x30 };

		bool          _hydraEnabled{ true };
		std::uint32_t _hydraHeadCount{ 3 };
		float         _hydraHeadStrength{ 0.45f };
		float         _hydraArcaneCostMul{ 0.35f };
		float         _hydraInstabilityGain{ 0.20f };
		float         _hydraSpreadAngle{ 35.0f };
		std::uint32_t _hydraMaxGeneration{ 2 };
		std::size_t   _hydraMaxLiveHeads{ 12 };
		std::string   _hydraPattern{ "Fork" };
		float         _hydraFriendlyDamage{ 0.25f };
		float         _hydraCascadeDelay{ 0.35f };
		float         _hydraSeekRange{ 1800.0f };
		float         _hydraThresholdPotential{ 500.0f };
		bool          _hydraMutate{ true };
		float         _hydraElementalDrift{ 0.55f };
		float         _hydraVelocityDrift{ 0.18f };

		bool          _clusterBombEnabled{ true };
		std::uint32_t _clusterBombSubCount{ 5 };
		float         _clusterBombSubStrength{ 0.40f };
		float         _clusterBombScatterImpulse{ 600.0f };
		float         _clusterBombInstabilityGain{ 0.12f };
		float         _clusterBombSpreadAngle{ 40.0f };
		std::uint32_t _clusterBombMaxGeneration{ 3 };
		std::size_t   _clusterBombMaxLiveSubs{ 16 };
		std::string   _clusterBombPattern{ "ForwardCone" };
		float         _clusterBombFriendlyDamage{ 0.25f };
		float         _clusterBombSeekRange{ 1800.0f };
		float         _clusterBombChainChance{ 0.12f };
		float         _clusterBombCascadeDelay{ 0.35f };
		float         _clusterBombThresholdPotential{ 500.0f };
		// Optional tax on a split, paid as heat: 0 = a pure divide (canvas default).
		float         _clusterBombArcaneCostMul{ 0.0f };

		bool          _piercingEnabled{ true };
		bool          _piercingRiskMode{ false };
		float         _piercingPenetrationDepth{ 1.2f };
		float         _piercingArmorIgnore{ 0.40f };
		float         _piercingEnergyRetention{ 0.65f };
		std::uint32_t _piercingMultiHitCap{ 4 };
		float         _piercingRicochetChance{ 0.12f };
		float         _piercingFriendlyDamage{ 0.25f };
		float         _piercingInstabilityGain{ 0.10f };
		bool          _piercingExitBurst{ true };

		bool          _forkingEnabled{ true };
		bool          _forkingRiskMode{ false };
		std::uint32_t _forkingHeadCount{ 4 };
		float         _forkingHeadStrength{ 0.45f };
		float         _forkingEnergyRetention{ 0.65f };
		float         _forkingArcaneCostMul{ 0.12f };
		float         _forkingInstabilityGain{ 0.15f };
		float         _forkingSpreadAngle{ 32.0f };
		std::uint32_t _forkingMaxGeneration{ 2 };
		std::size_t   _forkingMaxLiveHeads{ 14 };
		std::string   _forkingPattern{ "cone" };
		std::string   _forkingSplitCondition{ "timer;impact" };
		float         _forkingSplitDelay{ 0.28f };
		float         _forkingProximityRange{ 900.0f };
		float         _forkingFriendlyDamage{ 0.25f };
		float         _forkingSeekRange{ 1800.0f };
		float         _forkingThresholdPotential{ 500.0f };

		bool          _splitterEnabled{ true };
		bool          _splitterRiskMode{ false };
		bool          _splitterCascade{ false };
		bool          _splitterChildPierce{ false };
		bool          _splitterChildSeek{ false };
		bool          _splitterBurst{ true };
		std::uint32_t _splitterSplitCount{ 2 };
		float         _splitterEnergyShare{ 0.50f };
		float         _splitterVelocityRetention{ 0.75f };
		float         _splitterArcaneCostMul{ 0.12f };
		float         _splitterInstabilityGain{ 0.15f };
		float         _splitterSpreadAngle{ 42.0f };
		std::uint32_t _splitterMaxGeneration{ 3 };
		std::size_t   _splitterMaxLiveChildren{ 14 };
		std::string   _splitterPattern{ "mirrored" };
		std::string   _splitterSplitCondition{ "distance" };
		float         _splitterSplitDelay{ 0.32f };
		float         _splitterSplitDistance{ 720.0f };
		float         _splitterProximityRange{ 900.0f };
		float         _splitterFriendlyDamage{ 0.25f };
		float         _splitterSeekRange{ 1800.0f };

		bool          _devouringChaosEnabled{ true };
		bool          _devouringChaosRiskMode{ false };
		float         _devouringChaosRadius{ 450.0f };
		float         _devouringChaosPullStrength{ 400.0f };
		float         _devouringChaosChargeGain{ 15.0f };
		float         _devouringChaosMutationThreshold{ 90.0f };
		float         _devouringChaosCollapseThreshold{ 280.0f };
		float         _devouringChaosDuration{ 8.0f };
		float         _devouringChaosArcaneCostMul{ 0.18f };
		float         _devouringChaosInstabilityGain{ 0.22f };
		float         _devouringChaosFriendlyDamage{ 0.15f };
		std::size_t   _devouringChaosMaxLive{ 2 };
		std::string   _devouringChaosConditions{ "impact;break;overcharge;kill" };

		bool          _seekingEnabled{ true };
		std::string   _seekingMode{ "soft" };
		std::string   _seekingPriority{ "closest" };
		float         _seekingLockConeAngle{ 28.0f };
		float         _seekingLockRadius{ 2200.0f };
		float         _seekingTurnRate{ 55.0f };
		float         _seekingEnergyCostPerTurn{ 0.6f };
		float         _seekingLockPersistence{ 2.0f };
		float         _seekingInstabilityGain{ 0.08f };
		std::uint32_t _seekingMaxHops{ 3 };
		float         _seekingLeadTime{ 0.18f };
		bool          _seekingLockPulse{ true };

		bool          _lobbingGrenadeEnabled{ true };
		float         _lobbingGrenadeLaunchAngle{ 48.0f };
		float         _lobbingGrenadeThrowForce{ 16.0f };
		std::string   _lobbingGrenadeDetonationMode{ "impact;timer" };
		float         _lobbingGrenadePayloadStrength{ 1.00f };
		float         _lobbingGrenadeFuseTime{ 1.40f };
		float         _lobbingGrenadeGravityFactor{ 1.00f };
		float         _lobbingGrenadeProximityRange{ 280.0f };
		bool          _lobbingGrenadeBounce{ false };
		std::uint32_t _lobbingGrenadeBounces{ 1 };
		float         _lobbingGrenadeRestitution{ 0.55f };
		float         _lobbingGrenadeInstabilityGain{ 0.10f };
		float         _lobbingGrenadeRuptureInstability{ 0.82f };
		float         _lobbingGrenadeWaterDamp{ 0.70f };
		float         _lobbingGrenadeMetalAmp{ 1.25f };
		float         _lobbingGrenadeCorpseAmp{ 0.08f };
		std::size_t   _lobbingGrenadeMaxLive{ 6 };
		std::uint32_t _lobbingGrenadeLinks{ 6 };
		std::uint32_t _lobbingGrenadeMinLinksHold{ 2 };
		float         _lobbingGrenadeLinkHitCooldown{ 0.18f };

		bool          _gravityMatrixEnabled{ true };
		bool          _gravityMatrixRiskMode{ false };
		bool          _gravityMatrixHurtsCaster{ false };
		std::string   _gravityMatrixMode{ "attract" };
		std::string   _gravityMatrixPattern{ "sustained" };
		float         _gravityMatrixRadius{ 450.0f };
		float         _gravityMatrixStrength{ 400.0f };
		float         _gravityMatrixDuration{ 6.0f };
		float         _gravityMatrixEnergyCostMul{ 0.15f };
		float         _gravityMatrixInstabilityGain{ 0.12f };
		float         _gravityMatrixOverloadThreshold{ 220.0f };
		float         _gravityMatrixMassRef{ 80.0f };
		std::size_t   _gravityMatrixMaxLive{ 2 };
		std::string   _gravityMatrixConditions{ "impact;break" };

		bool          _spirallyEnabled{ true };
		std::string   _spirallyMode{ "constant" };
		float         _spirallySpinRate{ 2.5f };
		float         _spirallyRadius{ 84.0f };
		float         _spirallyForwardMul{ 1.0f };
		float         _spirallyEnergyPerMeter{ 8.0f };
		float         _spirallyEnergyCostMul{ 0.08f };
		float         _spirallyInstabilityGain{ 0.10f };
		float         _spirallyLifeAdd{ 0.50f };
		float         _spirallyLifeScale{ 1.20f };

		bool          _twiningEnabled{ true };
		std::string   _twiningMode{ "symmetric" };
		float         _twiningRadius{ 0.85f };
		float         _twiningRate{ 5.0f };
		float         _twiningShare{ 0.50f };
		float         _twiningPhaseDeg{ 180.0f };
		float         _twiningResonance{ 1.20f };
		float         _twiningWidow{ 0.22f };
		float         _twiningInstabilityGain{ 0.10f };

		bool          _energyLeachEnabled{ true };
		bool          _energyLeachRiskMode{ false };
		bool          _energyLeachHurtsCaster{ false };
		float         _energyLeachHarvestKinetic{ 0.20f };
		float         _energyLeachHarvestArcane{ 0.35f };
		float         _energyLeachSlowRadius{ 2.50f };
		float         _energyLeachSlowStrength{ 0.45f };
		float         _energyLeachFeedbackCap{ 40.0f };
		float         _energyLeachDecayTime{ 1.20f };
		float         _energyLeachKineticToPE{ 0.0000025f };
		float         _energyLeachMinSpeed{ 8.0f };
		float         _energyLeachCooldown{ 0.35f };
		float         _energyLeachDiminish{ 0.45f };
		float         _energyLeachInstabilityGain{ 0.10f };
		float         _energyLeachOxygenCost{ 0.006f };
		std::size_t   _energyLeachMaxLive{ 6 };
		std::uint32_t _energyLeachMaxHits{ 12 };

		bool          _stormEnabled{ true };
		bool          _stormRiskMode{ false };
		bool          _stormHurtsCaster{ false };
		float         _stormRadius{ 6.0f };
		float         _stormDuration{ 6.0f };
		float         _stormPulseInterval{ 0.6f };
		float         _stormPulseDamage{ 12.0f };
		std::uint32_t _stormStrikeCount{ 3 };
		float         _stormWindForce{ 1.2f };
		float         _stormDebuffSlow{ 0.18f };
		float         _stormDebuffDuration{ 2.4f };
		float         _stormAetherCostMod{ 1.25f };
		float         _stormInstabilityPerSecond{ 2.0f };
		float         _stormInstabilityGain{ 0.12f };
		float         _stormChaosVariance{ 0.20f };
		float         _stormHitCooldown{ 0.25f };
		float         _stormEnergyCostMul{ 0.12f };
		std::size_t   _stormMaxLive{ 2 };
		std::string   _stormCastMode{ "field" };

		bool          _groundburstEnabled{ true };
		bool          _groundburstRiskMode{ false };
		bool          _groundburstHurtsCaster{ false };
		float         _groundburstRadius{ 3.5f };
		float         _groundburstDamageMul{ 1.0f };
		float         _groundburstInstabilityGain{ 0.12f };
		float         _groundburstResidueSeconds{ 4.0f };
		std::size_t   _groundburstMaxLive{ 4 };
		std::string   _groundburstFalloff{ "linear" };

		bool          _ratSwarmEnabled{ true };
		bool          _ratSwarmHurtsCaster{ false };
		bool          _ratSwarmDeathBurst{ true };
		float         _ratSwarmMass{ 4.0f };
		float         _ratSwarmSpeed{ 6.0f };
		float         _ratSwarmRadius{ 0.15f };
		float         _ratSwarmTurn{ 4.0f };
		float         _ratSwarmSeek{ 25.0f };
		float         _ratSwarmLife{ 6.0f };
		float         _ratSwarmBiteDamage{ 3.0f };
		float         _ratSwarmBiteCd{ 0.35f };
		float         _ratSwarmLaunchHeight{ 0.40f };
		float         _ratSwarmSeparation{ 0.80f };
		float         _ratSwarmConeSpread{ 0.55f };
		float         _ratSwarmStreamSpread{ 0.12f };
		float         _ratSwarmSpraySpread{ 0.35f };
		std::uint32_t _ratSwarmConeCount{ 24 };
		std::uint32_t _ratSwarmStreamCount{ 12 };
		std::uint32_t _ratSwarmSprayCount{ 8 };
		std::size_t   _ratSwarmMaxLive{ 120 };
		std::string   _ratSwarmCastMode{ "cone" };

		bool          _shadowphaseEnabled{ true };
		bool          _shadowphaseRiskMode{ false };
		bool          _shadowphaseHurtsCaster{ false };
		bool          _shadowphasePhaseInPulse{ true };
		float         _shadowphasePeriod{ 0.18f };
		float         _shadowphaseDuty{ 0.35f };
		float         _shadowphaseJitter{ 0.10f };
		float         _shadowphaseFade{ 0.03f };
		float         _shadowphaseAetherCost{ 1.40f };
		float         _shadowphaseInstabilityPerSecond{ 3.0f };
		float         _shadowphaseInstabilityGain{ 0.14f };
		float         _shadowphaseOxygenCost{ 0.008f };
		float         _shadowphaseMaxOutDistance{ 12.0f };
		float         _shadowphaseHitCooldown{ 0.28f };
		float         _shadowphaseArmorIgnore{ 0.20f };
		float         _shadowphaseRefund{ 0.15f };
		float         _shadowphaseRiftSeed{ 0.18f };
		std::uint32_t _shadowphaseMaxCount{ 8 };
		std::size_t   _shadowphaseMaxLive{ 12 };
		std::string   _shadowphaseWall{ "detonate" };

		bool          _catchProjectileEnabled{ true };
		float         _catchProjectileRadius{ 2.50f };
		float         _catchProjectileMaxMass{ 40.0f };
		float         _catchProjectileMomentumLimit{ 28000.0f };
		float         _catchProjectileConversion{ 0.35f };
		float         _catchProjectileHoldDuration{ 1.50f };
		float         _catchProjectileOxygenCost{ 0.008f };
		float         _catchProjectileInstabilityGain{ 0.10f };
		std::string   _catchProjectileRelease{ "absorb" };
		std::string   _catchProjectileOverload{ "breakthrough" };
		std::size_t   _catchProjectileMaxLive{ 3 };
		std::uint32_t _catchProjectileMaxCaught{ 4 };

		bool          _reflectEnergyEnabled{ true };
		float         _reflectEnergyRadius{ 2.00f };
		float         _reflectEnergyMaxMass{ 40.0f };
		float         _reflectEnergyMomentumThreshold{ 800.0f };
		float         _reflectEnergyConversion{ 0.45f };
		float         _reflectEnergyPotentialReturn{ 40.0f };
		float         _reflectEnergyDelay{ 0.05f };
		float         _reflectEnergyOxygenCost{ 0.007f };
		float         _reflectEnergyInstabilityGain{ 0.12f };
		std::string   _reflectEnergyMode{ "reflect" };
		std::string   _reflectEnergyVectorMode{ "incoming" };
		std::size_t   _reflectEnergyMaxLive{ 3 };
		std::uint32_t _reflectEnergyMaxPending{ 6 };

		bool          _novaEnabled{ true };
		float         _novaRadius{ 700.0f };
		float         _novaStartRadius{ 80.0f };
		float         _novaSpeed{ 1100.0f };
		float         _novaDamageScale{ 0.85f };
		float         _novaMaxDamage{ 320.0f };
		float         _novaImpulseForce{ 800.0f };
		std::string   _novaFalloff{ "exponential" };
		std::string   _novaShape{ "sphere" };
		float         _novaConeAngle{ 50.0f };
		float         _novaRingInner{ 0.45f };
		std::uint32_t _novaPulseRings{ 3 };
		float         _novaCascadeDecay{ 0.55f };
		std::uint32_t _novaMaxChain{ 2 };
		float         _novaFriendlyDamage{ 0.25f };
		float         _novaFriendlyImpulse{ 0.30f };
		bool          _novaHurtsCaster{ false };
		std::size_t   _novaMaxLive{ 6 };
		float         _novaInstability{ 0.06f };

		bool                                     _castersEnabled{ true };
		std::string                              _casterKeyword{ "Arc_Caster" };
		std::string                              _xenoKeyword{ "Arc_XenoCaster" };
		std::vector<std::string>                 _xenoKeywords{
			"KW_MyconidraSpecies",
			"KW_HydromeycelSpecies",
			"KW_IronShellSpecies",
			"KW_SporeFlierSpecies",
			"KW_MycohydraSpecies",
			"KW_BurrowbackSpecies",
			"KW_FogWispSpecies",
			"KW_BoneGardenSpecies"
		};
		std::string                              _defaultCasterTemplate{ "npc" };
		std::string                              _defaultXenoTemplate{ "xeno_predatrix" };
		float                                    _xenoInterval{ 2.4f };
		std::uint32_t                            _maxLiveCasters{ 12 };
		float                                    _casterRegen{ 8.0f };
		std::unordered_map<std::string, std::string> _casterTemplates;

		bool                     _nlEnabled{ true };
		bool                     _nlRequireFramework{ false };
		bool                     _nlRestrainStuns{ false };
		bool                     _nlZeroOverflow{ true };
		float                    _nlEMScale{ 1.0f };
		float                    _nlKnockoutFloor{ 0.5f };
		std::vector<std::string> _nlStunSpells{ "WeaponEffect_EMShock_Spell" };

		bool  _radEnabled{ true };
		float _radScale{ 1.0f };

		bool        _wardEnabled{ true };
		float       _wardWindow{ 0.85f };
		float       _wardWindowMin{ 0.35f };
		float       _wardWindowMax{ 2.0f };
		float       _wardAbsorb{ 120.0f };
		float       _wardMagnitudeRef{ 50.0f };
		float       _wardRedirect{ 1.0f };
		float       _wardMaxReturn{ 400.0f };
		float       _wardShovePerDamage{ 0.04f };
		float       _wardReturnRange{ 1800.0f };
		float       _wardPayloadCooldown{ 0.25f };
		bool        _wardHoldOnSights{ true };
		float       _wardHoldEssence{ 10.0f };
		std::string _wardShader{ "Arc_EFSH_Hooked" };

		bool  _cloakEnabled{ true };
		float _cloakRadius{ 280.0f };
		float _cloakDuration{ 8.0f };
		float _cloakTickInterval{ 0.35f };
		float _cloakPower{ 55.0f };
		float _cloakEnergyToDamage{ 0.55f };
		float _cloakMaxDamage{ 180.0f };
		float _cloakEssence{ 8.0f };
		bool  _cloakHoldOnSights{ true };
		float _cloakHoldEssence{ 8.0f };

		bool  _boostEnabled{ true };
		float _boostDuration{ 1.4f };
		float _boostThrust{ 1400.0f };
		float _boostDashRange{ 720.0f };
		float _boostWakeRadius{ 180.0f };
		float _boostBeamRange{ 900.0f };
		float _boostBeamRadius{ 80.0f };
		float _boostTickInterval{ 0.28f };
		float _boostPower{ 40.0f };
		float _boostEnergyToDamage{ 0.45f };
		float _boostMaxDamage{ 120.0f };
		float _boostEssence{ 6.0f };
		bool  _boostHoldOnSights{ true };
		float _boostHoldEssence{ 10.0f };
		float _boostFuelPerSecond{ 8.0f };
		float _boostHighGDamp{ 0.55f };
		float _boostLowGDamp{ 0.75f };
		float _boostSlamHeight{ 220.0f };
		float _boostSlamRadius{ 260.0f };

		bool          _floraEnabled{ true };
		float         _floraFieldRadius{ 420.0f };
		float         _floraFieldDuration{ 10.0f };
		float         _floraTickInterval{ 0.45f };
		float         _floraBeamRange{ 900.0f };
		float         _floraBeamRadius{ 90.0f };
		float         _floraBeamDuration{ 6.0f };
		float         _floraBeamMinDuration{ 0.35f };
		bool          _floraHoldToChannel{ true };
		float         _floraCooldown{ 2.5f };
		std::uint32_t _floraMaxPerTick{ 8 };
		std::size_t   _floraMaxZones{ 4 };
		float         _floraAbundanceWeight{ 0.08f };
		float         _floraResourceSpeedRef{ 100.0f };

		bool  _slowTimeEnabled{ true };
		float _slowTimeRadius{ 320.0f };
		float _slowTimeDuration{ 8.0f };
		float _slowTimeTickInterval{ 0.35f };
		float _slowTimeScale{ 0.35f };
		float _slowTimeMinScale{ 0.08f };
		float _slowTimePower{ 40.0f };
		float _slowTimeEssence{ 10.0f };
		bool  _slowTimeHoldOnSights{ true };
		float _slowTimeHoldEssence{ 10.0f };

		std::uint32_t _loadoutSlots{ 8 };
		bool          _favoriteHotkeys{ false };
		bool          _stealFavoriteKeys{ false };

		bool                                 _templateHotkeysEnabled{ false };
		bool                                 _templateHotkeysSteal{ false };
		bool                                 _templateHotkeysRequireEquipped{ true };
		std::array<std::uint32_t, 4>         _templateHotkeyCodes{ 0x3C, 0x3D, 0x3E, 0x40 };
		std::array<std::string, 4>           _templateHotkeyIds{
			"chaos_spray",
			"razorstorm",
			"seraphim",
			"ember_amplify"
		};
		std::array<bool, 4> _templateHotkeyPersonal{ false, false, false, false };

		bool  _autoLoadEnabled{ true };
		bool  _autoLoadOnZone{ true };
		bool  _autoLoadOnSuit{ true };
		bool  _autoLoadOnSchool{ false };
		bool  _autoLoadRequireEquipped{ true };
		float _autoLoadCooldown{ 4.0f };

		bool  _constructEnabled{ true };
		bool  _constructSwapReleases{ true };
		float _constructDurPerEssence{ 4.0f };
		float _constructDurPerMass{ 0.35f };
		float _constructTriggerStress{ 8.0f };
		float _constructTensionStress{ 0.00002f };
		float _constructArcaneToDamage{ 2.2f };
		float _constructPotentialToDamage{ 0.0000025f };
		float _constructSetDamageShare{ 1.0f };
		float _constructMinBlast{ 8.0f };
		float _constructBlastRadius{ 180.0f };
		float _constructRadiusPerDamage{ 1.1f };
		float _constructBlastRadiusMax{ 900.0f };
		float _constructShovePerDamage{ 0.05f };
		bool        _constructHurtsCaster{ false };
		float       _constructArcaneCap{ 2000.0f };
		float       _constructPotentialCap{ 5.0e8f };
		std::string _constructObject{ "Arc_ACTI_Construct" };
		bool        _constructAdoptWorld{ true };
		float       _constructAdoptRange{ 320.0f };
		float       _constructAdoptMinRadius{ 18.0f };
		float       _constructAdoptMaxRadius{ 260.0f };
		bool        _constructAdoptPreferDest{ true };
		bool        _constructAdoptRequireDest{ false };
		std::string _constructAdoptShader{ "Arc_EFSH_Hooked" };

		bool  _motionNative{ true };
		bool  _motionAffectsPlayer{ false };
		float _motionDrag{ 2.4f };
		float _motionGravity{ 800.0f };
		float _motionMaxSeconds{ 2.0f };
		float _motionMinSpeed{ 140.0f };
		float _motionMaxSpeed{ 3000.0f };
		float _motionMaxStep{ 260.0f };
		float _motionStopTolerance{ 24.0f };
		float _motionStopFraction{ 0.5f };
		// Kinetics::ShoveForce is speed/100 clamped to 1-20, so 100 units per
		// point is that mapping read backwards.
		float       _motionShoveSpeed{ 100.0f };
		std::size_t _motionMaxBodies{ 32 };

		bool  _planetEnabled{ true };
		float _planetGravityRef{ 1.0f };
		float _planetPressureRef{ 1.0f };
		float _planetTempRef{ 15.0f };
		float _planetScaleMin{ 0.55f };
		float _planetScaleMax{ 1.55f };
		float _planetWellWeight{ 0.45f };
		float _planetBlastVacuum{ 0.62f };
		float _planetBlastHigh{ 1.28f };
		float _planetBeamVacuum{ 1.40f };
		float _planetBeamHigh{ 0.72f };
		float _planetDragVacuum{ 0.25f };
		float _planetDragHigh{ 1.45f };
		float _planetHeatO2{ 1.22f };
		float _planetHeatHot{ 1.18f };
		float _planetHeatCold{ 0.78f };
		float _planetHeatVacuum{ 0.82f };
		float _planetFrostCold{ 1.28f };
		float _planetFrostHot{ 0.70f };
		float _planetShockVacuum{ 1.25f };
		float _planetShockThick{ 0.80f };
		float _planetTempHotC{ 40.0f };
		float _planetTempColdC{ -20.0f };

		bool                    _recordsEnabled{ true };
		std::string             _recordsPrefix{ "Arc_" };
		std::vector<RecordTweak> _projTweaks;
		std::vector<RecordTweak> _hazardTweaks;

		bool                     _liveProjectileEnabled{ true };
		std::vector<ShotPatchDef> _shotPatches;
		bool                      _partsEnabled{ true };
		bool                      _partsRefuseOverComplex{ false };
		float                     _partsMaxCone{ 18.0f };
		float                     _partsMaxThroughput{ 2.5f };
		std::uint32_t             _partsMaxCompiledMods{ 8 };
		float                     _partsMaxTransfer{ 2.0f };
		float                     _partsMaxHeatMult{ 2.0f };
		float                     _partsMinOxygen{ 0.15f };
		float                     _partsMaxRecoil{ 1.5f };
		std::uint32_t             _partsMaxProjectiles{ 8 };
		std::uint32_t             _partsMaxLiveProjectiles{ 24 };
		float                     _partsMaxVent{ 2.5f };
		float                     _partsFeedbackCap{ 2.0f };
		float                     _partsMaxOvercharge{ 1.8f };
		float                     _partsRangeRef{ 40.0f };
		float                     _partsRoFRef{ 8.0f };
		float                     _partsMagRef{ 8.0f };
		float                     _partsDamageRef{ 20.0f };
		float                     _partsOxygenRef{ 8.0f };
		float                     _partsReloadRef{ 1.0f };
		std::vector<PartModDef>   _partMods;

		bool          _ricochetEnabled{ true };
		std::uint32_t _ricochetBounces{ 3 };
		float         _ricochetRestitution{ 0.82f };

		bool  _chamberEnabled{ true };
		float _chamberBoreRadius{ 32.0f };
		float _chamberGrowDistance{ 220.0f };
		float _chamberMinScale{ 0.22f };
		float _chamberWallClearance{ 4.0f };
		float _chamberGap{ 3.0f };
		float _chamberWideThreshold{ 1.12f };
		float _chamberProxyRadius{ 40.0f };

		float       _bloomMediumRadius{ 260.0f };
		float       _bloomLargeRadius{ 400.0f };
		std::string _bloomExplSmall{ "Arc_Expl_Bloom_Sm" };
		std::string _bloomExplMedium{ "Arc_Expl_Bloom_Md" };
		std::string _bloomExplLarge{ "Arc_Expl_Bloom_Lg" };

		bool  _impactEnabled{ true };
		float _impactTrackSeconds{ 4.0f };
		float _impactMinSpeed{ 320.0f };
		float _impactDecelFraction{ 0.45f };
		float _impactMaxDamage{ 400.0f };
		float _impactRadius{ 140.0f };
		float _impactTransferShare{ 0.65f };
		float _impactFallShare{ 0.35f };
		float _impactTeleportDistance{ 900.0f };
		bool  _impactHurtsCaster{ false };

		bool        _enabled{ true };
		std::string _essenceAV{ "Arc_AV_Essence" };
		std::string _conduitWeapon{ "Arc_Weap_Conduit" };
		bool        _chargeModeEnabled{ true };
		float       _chargeFullSeconds{ 0.85f };
		float       _chargeMinPower{ 0.3f };
		float       _chargeCritBonus{ 1.0f };
		float       _chargeReleaseWindow{ 0.5f };
		float       _channelEssencePerSecond{ 4.0f };
		bool        _selfCastAnimation{ true };
		bool        _placeAimEnabled{ true };
		float       _placeAimRange{ 25.0f };
		float       _placeAimTimeout{ 15.0f };
		float       _placeAimMarkerInterval{ 0.2f };
		float       _placeAimMarkerScale{ 0.35f };
		bool        _conduitVisualsEnabled{ true };
		float       _conduitVisualRefresh{ 4.0f };
		std::string _conduitVisualDefaultShader{ "Arc_EFSH_MatMist" };
		// Material name (lowercase) -> EFSH editor ID.
		std::unordered_map<std::string, std::string> _conduitVisualShaders;
		std::string _essenceAmmo{ "AmmoParticleFuseLight" };
		std::uint32_t _cellShotsPerConsume{ 4 };
		float       _maxEssence{ 100.0f };
		float       _regenPerSecond{ 0.0f };
		float       _castStrain{ 6.0f };
		float       _gridRecharge{ 0.8f };
		float       _gridRechargePerRank{ 0.25f };
		float       _gridSynergy{ 0.15f };
		float       _gridMinStability{ 0.15f };
		float       _gridCostLoad{ 0.008f };
		float       _maxPerGrid{ 0.0f };
		bool        _rechargeNeedsConsumable{ false };
		OxygenFactorMode _oxygenFactorMode{ OxygenFactorMode::kSoft };
		float       _oxygenGate{ 0.25f };
		float       _oxygenLow{ 0.10f };
		float       _oxygenHigh{ 0.50f };
		float       _oxygenRateRef{ 0.0f };
		float       _oxygenProdMax{ 2.0f };
		float       _oxygenDrainPerEssence{ 0.35f };
		float       _oxygenMinRefill{ 0.08f };
		bool        _manaModel{ true };
		float       _regenPctOfMax{ 0.03f };
		float       _regenDelay{ 1.5f };
		float       _combatRegenMult{ 0.4f };
		float       _gridRegenShare{ 0.5f };
		float       _maxPerRank{ 10.0f };
		bool        _overcast{ true };
		float       _overcastO2PerEssence{ 0.01f };
		float       _overcastMinO2{ 0.15f };
		float       _passiveCap{ 0.50f };
		float       _exhaustionSeconds{ 3.0f };
		float       _exhaustionMult{ 0.5f };
		float       _rechargeDiminish{ 0.35f };
		float       _envRange{ 1200.0f };
		float       _activeSiphonShare{ 0.15f };
		float       _cellCastAssist{ 0.30f };
		std::vector<RechargeSourceDef> _essenceConsumables;
		std::vector<RechargeSourceDef> _essenceReactors;
		bool        _verbose{ false };
		bool        _audioEnabled{ true };
		float       _audioVolume{ 0.55f };
		float       _audioMaxDistance{ 3500.0f };
		bool        _audioSpellModFilter{ true };
		bool        _audioImpactEnabled{ true };
		bool        _audioImpactDebug{ false };
		std::uint32_t _audioImpactMaxLayers{ 4 };
		float       _audioImpactEnergyToGain{ 1.0f };
		float       _audioImpactEnergyToPitch{ 0.18f };
		float       _audioImpactWetLowpass{ 720.0f };
		float       _audioImpactHeightDelay{ 0.00004f };
		float       _audioImpactOcclusion{ 0.55f };
		float       _audioImpactDistanceLod{ 0.62f };
		float       _audioImpactDoppler{ 0.08f };
		bool        _visualSpellModFilter{ true };
	};
}
