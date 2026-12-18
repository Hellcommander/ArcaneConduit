#include "Overheat.h"

#include "Config.h"
#include "Essence.h"
#include "Kinetics.h"

#include "RE/A/Actor.h"

#include "REX/LOG.h"

#include <algorithm>
#include <random>

namespace ARC::Overheat
{
	namespace
	{
		float g_heat{ 0.0f };
		// Time since the last cast, which gates decay. Without it heat bleeds
		// off between shots at any realistic rate of fire and the ceiling is
		// never reached.
		float g_sinceCast{ 1000.0f };
		bool  g_locked{ false };
		// Sear damage is fractional per frame; applied once it amounts to
		// something rather than as a stream of rounding errors.
		float g_searDebt{ 0.0f };

		[[nodiscard]] std::mt19937& Rng()
		{
			static std::mt19937 rng{ std::random_device{}() };
			return rng;
		}
	}

	void Update(float a_seconds)
	{
		const auto& cfg = Config::Get();
		if (!cfg.OverheatEnabled() || a_seconds <= 0.0f) {
			return;
		}

		g_sinceCast += a_seconds;

		if (g_sinceCast >= cfg.HeatDecayDelay() && g_heat > 0.0f) {
			g_heat = std::max(0.0f, g_heat - (cfg.HeatDecayPerSecond() * a_seconds));
		}

		// Cooled enough to come back. Checked before the burn, so the frame it
		// unlocks is not also a frame it damages the player.
		if (g_locked && g_heat <= cfg.MaxHeat() * cfg.RestartFraction()) {
			g_locked = false;
			g_searDebt = 0.0f;
			REX::INFO("[Overheat] Conduit back online at {:.0f} heat.", g_heat);
			return;
		}

		if (cfg.SearDamagePerSecond() <= 0.0f || !Searing()) {
			g_searDebt = 0.0f;
			return;
		}

		// A casing this hot burns whoever is holding it. Scaled by how far past
		// the sear line it is, so it stings before it hurts.
		const float over = (Fraction() - cfg.SearFraction()) / std::max(0.001f, 1.0f - cfg.SearFraction());
		g_searDebt += cfg.SearDamagePerSecond() * std::clamp(over, 0.0f, 1.0f) * a_seconds;
		if (g_searDebt >= 1.0f) {
			if (auto* player = Essence::PlayerActor()) {
				Kinetics::ApplyDamage(player, g_searDebt);
			}
			g_searDebt = 0.0f;
		}
	}

	bool Add(float a_capacity, float a_multiplier, bool a_fused)
	{
		const auto& cfg = Config::Get();
		if (!cfg.OverheatEnabled()) {
			return false;
		}

		g_sinceCast = 0.0f;

		// Unfused casts pay only a share, zero by default: the weapon is meant
		// to be usable indefinitely in its ordinary mode, and heat is the price
		// of overclocking it rather than of firing it.
		const float share = a_fused ? 1.0f : cfg.NormalHeatFraction();
		if (share <= 0.0f) {
			return false;
		}

		// Capacity, not a flat per-cast figure, so the cost tracks how much
		// spell was forced through the array. Clamped at zero because a loadout
		// stuffed with drawback runes can compute a negative capacity, and
		// that should mean "free", not "refrigerated".
		const float load = std::max(0.0f, a_capacity);
		g_heat += load * cfg.HeatPerCapacity() * std::max(0.0f, a_multiplier) * share;

		if (g_heat < cfg.MaxHeat()) {
			return false;
		}

		// Tripped. Pinned at the ceiling rather than left to overshoot, so the
		// cooldown is the same length however far over the last cast went.
		g_heat = cfg.MaxHeat();
		if (g_locked) {
			return false;  // already down; do not bill the player twice
		}
		g_locked = true;

		if (cfg.OverheatDamage() > 0.0f) {
			if (auto* player = Essence::PlayerActor()) {
				Kinetics::ApplyDamage(player, cfg.OverheatDamage());
			}
		}

		REX::INFO(
			"[Overheat] Conduit tripped at {:.0f} heat; offline until {:.0f}.",
			g_heat,
			cfg.MaxHeat() * cfg.RestartFraction());
		return true;
	}

	bool AddHeat(float a_heat)
	{
		const auto& cfg = Config::Get();
		if (!cfg.OverheatEnabled() || a_heat <= 0.0f) {
			return false;
		}

		g_sinceCast = 0.0f;
		g_heat += a_heat;
		if (g_heat < cfg.MaxHeat()) {
			return false;
		}

		g_heat = cfg.MaxHeat();
		if (g_locked) {
			return false;
		}
		g_locked = true;

		if (cfg.OverheatDamage() > 0.0f) {
			if (auto* player = Essence::PlayerActor()) {
				Kinetics::ApplyDamage(player, cfg.OverheatDamage());
			}
		}

		REX::INFO(
			"[Overheat] Conduit tripped at {:.0f} heat; offline until {:.0f}.",
			g_heat,
			cfg.MaxHeat() * cfg.RestartFraction());
		return true;
	}

	float Heat()
	{
		return g_heat;
	}

	float Fraction()
	{
		return std::clamp(g_heat / std::max(1.0f, Config::Get().MaxHeat()), 0.0f, 1.0f);
	}

	bool ShutDown()
	{
		return g_locked;
	}

	bool Searing()
	{
		return Fraction() >= Config::Get().SearFraction();
	}

	bool Misfires(float a_load, float a_extraInstability)
	{
		const auto& cfg = Config::Get();

		float chance = std::clamp(a_extraInstability, 0.0f, 1.0f);

		// Load-driven instability, ramped from the threshold rather than taken
		// as the raw fraction. See the header: the raw reading makes a legal
		// full-budget loadout misfire every time.
		const float threshold = cfg.InstabilityThreshold();
		if (a_load > threshold) {
			const float span = std::max(0.001f, 1.0f - threshold);
			chance += cfg.InstabilityAtCapacity() * std::clamp((a_load - threshold) / span, 0.0f, 1.0f);
		}

		chance = std::clamp(chance, 0.0f, 1.0f);
		if (chance <= 0.0f) {
			return false;
		}

		std::uniform_real_distribution<float> roll{ 0.0f, 1.0f };
		if (roll(Rng()) >= chance) {
			return false;
		}

		// A misfire still cooked the array -- arguably worse, since the energy
		// went nowhere useful.
		g_heat = std::min(cfg.MaxHeat(), g_heat + cfg.MisfireHeat());
		g_sinceCast = 0.0f;
		REX::INFO("[Overheat] misfire at {:.0f}% load ({:.0f}% chance).", a_load * 100.0f, chance * 100.0f);
		return true;
	}

	void Vent(float a_heat)
	{
		if (a_heat > 0.0f) {
			g_heat = std::max(0.0f, g_heat - a_heat);
		}
	}

	void Clear()
	{
		g_heat = 0.0f;
		g_sinceCast = 1000.0f;
		g_locked = false;
		g_searDebt = 0.0f;
	}
}
