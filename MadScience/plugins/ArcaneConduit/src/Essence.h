#pragma once

namespace RE
{
	class Actor;
	class ActorValueInfo;
}

namespace ARC::Essence
{
	// Arcane resource: one stamina-style pool that sets casting tempo.
	//
	// Three independent stores, not one bar with three names:
	//   Arcane     (this module)  -- the reservoir. Spent on the trigger pull.
	//   Potential  (Construct)    -- physics energy inside a live instance.
	//   Durability (Construct)    -- DEST body health. Break converts leftover.
	//
	// Mana model ([Essence] bManaModel=1, the default): Skyrim-style magicka.
	//   rate = (fRegenPctOfMax * Max + fRegenPerSecond
	//           + diminish(fGridRegenShare * R_grid, R_consumable, R_env))
	//          * anchorage bonus * (fCombatRegenMult in combat) * exhaustion
	// Refill pauses for fRegenDelay after any player spend and never touches
	// oxygen. Max grows by fMaxPerRank per actor-owned rank. Oxygen is only the
	// overcast fallback (SpendOrOvercast). bManaModel=0 restores the reactor
	// model below.
	//
	// Reactor model -- passive refill is not a flat timer:
	//
	//   ArcaneRechargeRate = R_grid + R_consumable + R_env
	//   EffectiveRecharge  = ArcaneRechargeRate * f(O2) * exhaustion
	//
	// R_grid is now one intrinsic rate from the actor's progression; the legacy
	// config key names are retained. R_consumable is an optional bonus while fuse cells are in
	// inventory -- not required for refill. R_env is nearby reactor refs.
	// f(O2) gates recharge; passive fill also drains the oxygen bar. Loaded
	// fuse cells reduce essence cost per shot (fCellCastAssist); the plugin
	// rebates most engine ammo spends (uCellShotsPerConsume).
	// Passive fill stops at fPassiveCap * ArcaneMax; siphon/harvest can go
	// to the ceiling. Hitting zero starts a short exhaustion window.

	bool Resolve();

	[[nodiscard]] RE::ActorValueInfo* Info();

	[[nodiscard]] float Get(RE::Actor* a_actor);
	[[nodiscard]] float Percent(RE::Actor* a_actor);

	// Character-owned ceiling; the no-arg form is the player's HUD ceiling.
	// Weapon capacity, equipped rune layouts and backup guns cannot increase it.
	[[nodiscard]] float Max();
	[[nodiscard]] float Max(RE::Actor* a_actor);

	void Set(RE::Actor* a_actor, float a_value);

	// Passive refill for a_seconds. Honours the consumable gate, oxygen
	// factor, diminishing returns, exhaustion, and the passive cap.
	float Tick(RE::Actor* a_actor, float a_seconds);

	bool Spend(RE::Actor* a_actor, float a_amount);

    // Apply worn spell-efficiency only to casting charges, before payment.
    // Generic Spend/Drain and construct upkeep retain their original price.
    [[nodiscard]] float SpellCost(RE::Actor* a_actor, float a_nominal);
    bool SpendSpell(RE::Actor* a_actor, float a_nominal);

	// Mana model, player trigger-pull casts only: like Spend, but if the pool
	// is short and bOvercast is on, empties it and pays the shortfall from the
	// oxygen bar (fOvercastO2PerEssence of max O2 per point). Refused when that
	// would leave O2 below fOvercastMinO2. Channelled spells keep using Spend,
	// so they stop when the pool runs dry.
	bool SpendOrOvercast(RE::Actor* a_actor, float a_amount);

	// True when SpendOrOvercast(a_actor, a_amount) would succeed.
	[[nodiscard]] bool CanAfford(RE::Actor* a_actor, float a_amount);
	void Drain(RE::Actor* a_actor, float a_amount);
	void ApplyCastStrain(RE::Actor* a_actor);

	// Debug / new-game seeding: fills to the ceiling, ignoring the passive cap.
	void Refill(RE::Actor* a_actor);

	// Immediate add from siphon, harvest, or channel. Ignores the passive cap
	// and the consumable/oxygen gate; still clamped to Max().
	void RefillActive(RE::Actor* a_actor, float a_amount);

	// The engine spends one fuse cell per shot. That cell covers this
	// fraction of the essence bill so the reservoir is the real limiter.
	[[nodiscard]] float ApplyCellAssist(float a_cost);

	// After the engine spends one fuse cell on a shot, refund all but one of
	// every uCellShotsPerConsume trigger pulls so cells are a small assist.
	void RebateEnergyCell(RE::Actor* a_actor);

	// Fuse cells (sEssenceAmmo) held by a_actor.
	[[nodiscard]] std::uint32_t CellCount(RE::Actor* a_actor);

	// Removes a_count fuse cells, all or nothing. Returns false and removes
	// nothing when a_actor holds fewer. a_count == 0 always succeeds.
	bool SpendCells(RE::Actor* a_actor, std::uint32_t a_count);

	[[nodiscard]] float RechargeRate();
    [[nodiscard]] float RegenMultiplier(RE::Actor* a_actor);
	[[nodiscard]] float OxygenFactor();
	[[nodiscard]] bool  Exhausted();

	// Player oxygen bar, 0..1. Same AV the HUD ring and essence refill use.
	[[nodiscard]] float OxygenFraction(RE::Actor* a_actor);
	[[nodiscard]] float OxygenFraction();

	// Spends a fraction of max O2 (0.008 = 0.8%). Spell-page swap tax.
	void DrainOxygen(RE::Actor* a_actor, float a_fracOfMax);

	[[nodiscard]] RE::Actor* PlayerActor();

	void SetSelfTicking(bool a_self);
	[[nodiscard]] bool SelfTicking();
}
