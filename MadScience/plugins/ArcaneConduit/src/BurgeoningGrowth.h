#pragma once

namespace ARC::FieldDelivery { struct Impact; }

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::BurgeoningGrowth
{
	// Biogenesis spell trigger. Socket on OnImpact / OnBreak / OnTimer /
	// OnKill; a root tap no-ops. Dual-cast hangs on any live delivery
	// (IsTriggerSpell / HangsAsPayload). Not Flora harvest, not Vine Orb,
	// not Flytrap, not Horror Seed, not Host.
	//
	// One SPEL owns a short-lived biomass patch: PotentialEnergy → growth
	// mass, expand, Yank-bind (not TES Paralysis), nutrient siphon, bloom,
	// decay. Patterns (Radial / Spiral / RootWeb / PodCluster) are flavors
	// on that SPEL, not four SPELs. Extra emitters fatten radius and bloom
	// (√n), they do not mint a second patch.
	// Unique assets: proj/fx_burgeoninggrowth MULTI_MESH (Core, Internal_Gel,
	// Shell_*, Vine_*, Pod_*) + burgeoning_open/loop/bloom/burst. FLP sidecar
	// peels husk as the patch expands, pods on bloom, core on decay.

	// Papyrus BindElectricOrbMesh — PlaceTrackedHazard hands the HAZD REFR here.
	void BindMesh(RE::TESObjectREFR* a_ref);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
