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

namespace ARC::HostOfChains
{
	// Self-propagating tether delivery. Ensnare-style: coil a primary host,
	// then living chains lash from that body (and one branch hop). Root tap
	// fires. Dual-cast hangs this SPEL on any live delivery (Fire at impact).
	// Grid trigger branches still Fire it as a hanging primary. Payloads hang
	// onto this SPEL when it is the equipped root.
	// Not Host (living liquid), not Anchorchain (Arc_Behavior_Chain), not
	// Flail, not Horror tendrils.
	//
	// One SPEL owns a short-lived web. Elastic links (Kinetics yank, not TES
	// constraints) conduct ChainCharge (a PE slice — not Electric Orb
	// ChargeUnits), constrict / pulse / feed, then nova if charge exceeds
	// CollapseThreshold. Weave / Rend / Conduit / Nova are pattern enums on
	// that SPEL. Extra emitters fatten radius and link cap (√n), they do not
	// mint a second web.
	// Unique assets: proj/fx_hostofchains MULTI_MESH (Core, Internal_Iron,
	// Shell_*, Chain_*) + hostofchains_open/loop/pulse/snap.

	void BindMesh(RE::TESObjectREFR* a_ref);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	// Dual-cast: Host of Chains is not the live primary, so it hangs on the
	// flying delivery and Fire()s at that shot's impact / break (trigger
	// flavour). Root tap still Fire()s immediately. Grid OnImpact branches
	// keep using Fire() as the branch primary.
	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint = {});

	void TryProc(const RE::NiPoint3& a_pos, std::string_view a_hint = {});

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
