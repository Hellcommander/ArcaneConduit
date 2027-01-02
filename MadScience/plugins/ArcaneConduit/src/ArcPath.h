#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
}

namespace ARC::ArcPath
{
	// Shared voltaic path solver for Tesla-style arcs (Conductor Stream,
	// Voltspike hops, Electric Charge dump, Electric Orb ChargeUnits
	// discharge, Lightning Orb conductor arcs, Charged Runes burst hops).
	// Starfield has no RFCT beam form — draw is FLP EmitAt along a jagged
	// polyline. Transfers grow bounded side filaments and request a
	// temporary LIGH reference at the conducting end.

	struct Spec
	{
		RE::NiPoint3  from;
		RE::NiPoint3  to;
		std::uint32_t material{ 20 }; // FLP Plasma default
		std::uint32_t segments{ 0 };  // 0 = [ArcPath] uSegments
		float         noiseAmp{ 0.0f }; // 0 = config * material profile
		std::uint32_t branchDepth{ 0 }; // 0 = auto from config + instability
		float         intensity{ 1.0f };
		float         instability{ 0.0f }; // 0..1, usually Overheat::Fraction()
		std::uint32_t seed{ 1 };
	};

	struct Strike
	{
		std::vector<RE::NiPoint3>              points;
		std::vector<std::vector<RE::NiPoint3>> branches;
		float                                  intensity{ 1.0f };
		std::uint32_t                          material{ 20 };
	};

	// Call once per frame before spell modules that Fire arcs (resets budget).
	void BeginFrame();
	void Update(float a_seconds);
	void Clear();

	[[nodiscard]] Strike Solve(const Spec& a_spec);
	void                 Draw(const Strike& a_strike);
	void                 Flash(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_scale = 0.35f);

	// Solve + Draw + Flash. Returns false if the frame arc budget is spent.
	bool DrawBolt(const Spec& a_spec);
	bool Filament(RE::Actor* caster,const Spec& spec);
	// Stop a free stream at first contact. Targeted discharges require
	// the trunk to reach the target's small torso proxy.
	bool Transfer(RE::Actor* caster, const Spec& spec, Strike* stream = nullptr);
	// Return the exact budgeted geometry to gameplay callers that need it.
	bool DrawBolt(const Spec& a_spec, Strike& a_result);

	// Conductive-biased hop pick. Prefers wet/shock-ready hostiles near aim.
	[[nodiscard]] RE::Actor* SelectTarget(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_from,
		float               a_reach,
		RE::Actor*          a_excludeCaster,
		const std::vector<std::uint32_t>* a_ignore = nullptr);

	[[nodiscard]] float DamageMul(std::uint32_t a_mat, float a_instability) noexcept;
	[[nodiscard]] float ShoveMul(std::uint32_t a_mat) noexcept;
	[[nodiscard]] float HopMul(std::uint32_t a_mat) noexcept;
	[[nodiscard]] bool  BelowConductivityGate(std::uint32_t a_mat) noexcept;

	// Conductivity of liquid at a world point: GPU SPH sample, WaveField
	// grain, or 0. Wet coats are ActorConduct(). Oil stays near 0.
	[[nodiscard]] float ConductAt(const RE::NiPoint3& a_pos) noexcept;
	[[nodiscard]] float ActorConduct(RE::Actor* a_actor) noexcept;

	// Shock everyone sharing the same electrolytic volume (puddle, jet,
	// soaked coat). Does not recurse through Wound.
	void ElectrifyVolume(
		RE::TESObjectREFR*  a_anchor,
		const RE::NiPoint3& a_pos,
		float               a_energy,
		std::uint32_t       a_bolt,
		RE::Actor*          a_ignore);

	// MaterialID of the active Construct branch, else Plasma.
	[[nodiscard]] std::uint32_t ActiveMaterial() noexcept;
}
