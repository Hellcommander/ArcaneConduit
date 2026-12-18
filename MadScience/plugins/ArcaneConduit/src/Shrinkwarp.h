#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Shrinkwarp
{
	// Shrinkwarp — channeled shrink plus a directional warp tunnel.
	// Host of Chains dual-path: root tap Fire()s (hold-to-channel); dual-cast
	// Hang()s this SPEL on any live delivery and TryProc Fire()s a dash at
	// impact; grid OnImpact / OnBreak / OnTimer still Fire it as a hanging
	// primary.
	//
	// Flavors on one SPEL (sCastMode / hints): tunnel (default guided
	// corridor) / shrink (in-place stealth, no travel) / dash (short
	// TranslateTo dump). Extra emitters fatten length, radius, and speed
	// (sqrt), not tunnel count. Dual-cast mutation raises warp speed and
	// outgoing cast intensity, and multiplies Essence / instability.
	//
	// Not Boost / Dash (Boostpack TranslateTo lunge), not Shadowphase
	// (payload flicker), not Dimensional Rift (teleport hole), not Cloak,
	// not Portal, not Slow Time, not Mini Twister, not Shadow Vortex.
	// Meshless — OverlayBurst + portal_* clips. No shrinkwarp_* bank, no
	// unique HAZD. Player motion is ObjectReference.TranslateTo (same as
	// Boost); never MissileProjectile::UpdateImpl.
	//
	// While shrunk, TES shots inherit ProjectileScale / MomentumScale via
	// LiveProjectile + VisualFx::MeshScale.

	void Init();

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

	[[nodiscard]] bool  IsShrunk(RE::Actor* a_actor);
	[[nodiscard]] float OutgoingSize();
	[[nodiscard]] float OutgoingSizeFor(RE::TESFormID a_caster);
	[[nodiscard]] float OutgoingDamageFor(RE::TESFormID a_caster);
	[[nodiscard]] float OutgoingMomentumFor(RE::TESFormID a_caster);
	void ConsumeCapacitor(RE::TESFormID a_caster, float& a_size, float& a_damage, float& a_momentum);

	void Collapse();
	void Clear();
}
