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
}

namespace ARC::FieldDelivery { struct Impact; }

namespace ARC::ElectricCharge
{
	// Focused stored packet of arcane electricity. Host of Chains dual-path:
	// root tap Fire()s (hold concentrates, release dumps); dual-cast Hang()s
	// this SPEL on the live delivery and TryProc Fire()s at that shot's impact;
	// grid OnImpact / OnBreak / OnTimer still Fire it as a hanging primary.
	//
	// Discharge is one ArcPath-solved lightning strike (polyline + stubs +
	// conductive hops), not a Tesla cascade and not a plasma ball. Flavors on
	// one SPEL: bolt / field / seed. Extra emitters fatten intensity and hop
	// reach (sqrt), they do not mint extra packets.
	//
	// Not Conductor Stream (hold-to-channel fork cascade), not Voltspike
	// (instant point-mass bolt), not Electric Orb (hanging ChargeUnits
	// trigger), not Lightning Orb (drifting sphere). Meshless — OverlayBurst +
	// lightning_* clips. No electriccharge_* bank, no unique HAZD.

	void Init();

	void ImpactAt(RE::Actor* caster, RE::Actor* struck, const FieldDelivery::Impact& impact);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint = {});

	void TryProc(const RE::NiPoint3& a_pos, std::string_view a_hint = {});

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] bool Encloses(const RE::NiPoint3& a_pos);

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	void Collapse();
	void Clear();
}
