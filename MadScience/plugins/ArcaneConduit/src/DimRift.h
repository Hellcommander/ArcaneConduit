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

namespace ARC::DimRift
{
	// Dimensional Rift: its own base spell. A bounded aperture that remaps
	// gravity and local time, siphons energy into an entropy bank, and can
	// route bodies between paired mouths. Not Portal (Chaotic Rift is a
	// weaponized hole, not a teleport) and not Horror's Arc_Behavior_Rift.
	//
	// Pulse / Sustained / Linked / Entropy Well / Fracture are grid flavors
	// from other runes on the same branch, not extra catalog SPELs.
	// Extra emitters open a second mouth (linked pair). Orbiting is extra
	// count; it is not this keyword.
	//
	// Payload synergies stay on this module (no extra SPELs): Gravity Matrix
	// overlays a well at the mouth, Host of Chains latches the hang web to
	// the rim, Shadow Vortex hybridizes the mouth (extra pull, slower time,
	// entropy well), Electric / Lightning Orb amplifies arcs inside,
	// Burgeoning Growth fattens the volume. Electric Orb and Burgeoning
	// still no-op on a root tap of their own SPEL.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_flavorHint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	// True when a_pos sits inside a live mouth. Mutates dir/speed for gravity,
	// drag, and time scale. If a linked pair routes the body, writes a new
	// pos and returns true so the caller skips its linear step.
	bool Warp(
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float&        a_speed,
		float         a_mass,
		float         a_seconds);

	[[nodiscard]] bool PrimaryPos(RE::NiPoint3& a_out);
	bool DetonateOrOpen(RE::Actor* caster, const RE::NiPoint3& strike, RE::SpellItem* component = nullptr);
	bool IntakeContact(RE::Actor* caster, const RE::NiPoint3& from, const RE::NiPoint3& to, RE::NiPoint3& contact);
	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ConsumeTravel();

	void Collapse(RE::Actor* keepOwner = nullptr);
    bool DetonateOwned(RE::Actor* caster,float mastery=1.f);
	void Clear();
}
