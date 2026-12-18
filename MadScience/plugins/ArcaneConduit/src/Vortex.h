#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Vortex
{
	// Pooled gravity well. Not Shadow Vortex (void shroud), not Telekinesis
	// Gyre (held orbit), not Gravity Matrix (payload overlay on a shot), not
	// Field Well (payload ticks — that module now calls ApplyForces for the
	// yank). This is the spawned cylinder: ramp / steady / decay, radial pull
	// toward a point, tangential spin, projectile capture, budgeted ticks.
	//
	// Ship Gyre (WeaponVortex) and anyone who calls Spawn() share this. No
	// new CK keyword, no unique HAZD — OverlayBurst + field_* / rift_collapse.

	enum class Flag : std::uint32_t
	{
		None = 0,
		Fractured = 1u << 0,   // extra lobes, oscillating pull
		Parasitic = 1u << 1,  // wound victims (leech is the organ compile)
		Chaotic = 1u << 2,    // spin sign flips
		VoidTouched = 1u << 3 // capture hops + harsher release
	};

	struct Params
	{
		float         innerRadius{ 210.0f };
		float         outerRadius{ 700.0f };
		float         strength{ 90.0f };
		float         alpha{ 1.6f };
		float         omegaMax{ 6.0f };
		float         lifetime{ 3.0f };
		float         rampUp{ 0.30f };
		float         decay{ 0.70f };
		float         epsilon{ 8.0f };
		float         maxImpulse{ 180.0f };
		float         travelSpeed{ 0.0f };
		float         damage{ 0.0f };
		float         boltInterval{ 0.55f };
		std::uint32_t extraHexes{ 0 };
		std::uint32_t flags{ 0 };
		std::uint32_t material{ 0 };
		RE::NiPoint3  velocity{};
	};

	[[nodiscard]] Params Defaults();

	struct ForceDesc
	{
		RE::NiPoint3  pos;
		float         innerRadius{ 0.0f };
		float         outerRadius{ 320.0f };
		float         strength{ 45.0f };
		float         alpha{ 1.6f };
		float         omegaMax{ 0.0f };
		float         epsilon{ 8.0f };
		float         maxImpulse{ 180.0f };
		float         dt{ 1.0f / 60.0f };
		float         damage{ 0.0f };
		std::uint32_t flags{ 0 };
		std::uint32_t material{ 0 };
		bool          hurtsCaster{ false };
		bool          linearFalloff{ false };
		bool          projectiles{ true };
		bool          debris{ false };
	};

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const RE::NiPoint3*                a_origin = nullptr);

	bool Spawn(RE::Actor* a_caster, RE::SpellItem* a_spell, const RE::NiPoint3& a_pos, const Params& a_params);

	// Shared yank used by Field wells and by each live vortex. Additive
	// Motion::Push — never SetBodyLinearVelocity, or orbiting is wiped.
	void ApplyForces(RE::Actor* a_caster, const ForceDesc& a_desc);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] bool Encloses(const RE::NiPoint3& a_pos);

	void Collapse();
	void Clear();
}
