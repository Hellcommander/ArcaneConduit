#pragma once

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

namespace ARC::FieldDelivery { struct Impact; }

namespace ARC::ElectricOrb
{
	// Spell trigger, not Lightning Orb and not a root delivery.
	// Socket on OnImpact / OnBreak / OnTimer / OnProximity. Root tap no-ops.
	// One capacitor mesh (proj_electricorb) + electricorb_*.wav. FLP crack=/
	// detach releases segments — no husk nif.
	// Tracked Arc_Hazd_ElectricOrb REFR rides with the orb; hull integrity
	// peels Shell_00..N (then ArcPoint_*) via Morph::DetachSegment, and
	// Core break reveals Internal_Plasma.
	// ChargeUnits power Arc / Nova / Pulse / Chain / EMP. Discharges are
	// ArcPath polylines (stud → victim, leftover hops), not EmitAt sprays.
	// Body contact and shed fragments are separate: ½mv² + charged-shell
	// electric; they do not spend ChargeUnits.
	// Extra emitters fatten capacity and reach (sqrt).

	// Papyrus BindElectricOrbMesh — PlaceTrackedHazard hands the HAZD REFR here.
	void BindMesh(RE::TESObjectREFR* a_ref);

	// Remaining capacitor fraction belongs to the missile, never to a global cast.
	void PulseAt(RE::Actor* caster, const RE::NiPoint3& point, float extent, float& charge, bool collapse);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ConsumeTravel();

	void Collapse();
	void Clear();
}
