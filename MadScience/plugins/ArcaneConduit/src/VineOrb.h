#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::VineOrb
{
	// Caustic Vine Orb — throw a pressurized acid container.
	// Hold = draw: vines latch a hostile first; container pressure rises.
	// Release = fling the vessel (speed scales with draw; aims at latch).
	// Segmented MULTI_MESH: Shell_00..N peel as HP drains over time; each plate
	// vents liquid+gas from hollow Brew (FLP break/leak/chain tags). Vines
	// detach after the shell is half gone. Final pop dumps the rest.
	// Art: TRELLIS = intact Core exterior only; Shell/Brew/Vine authored.

	void Latch(RE::Actor* caster, RE::Actor* victim, float durationScale);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
