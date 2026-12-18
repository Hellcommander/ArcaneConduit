#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::DragonBreath
{
	// Dragon Breath — base-spell flame jet (Arc_Behavior_DragonBreath).
	//
	// Hold builds pressure (Construct potential) and column coherence
	// (durability). Release fires a short burst; holding past max charge
	// keeps a sustained stream until the trigger drops, essence runs out,
	// or the Conduit overheats. The hit volume is a swept cone: core vs
	// shear thermal DPS plus 1/2 m v^2 on jet particles. Dual-cast
	// payloads are the element (fire / frost / acid / lightning / void) —
	// one SPEL, not five; DualCast is not stolen for a second ability.
	// Extra emitters thicken the stream. Dash on the same SPEL is Charged
	// Lunge. Collapse dumps leftover arcane+potential and leaves ember
	// residue — it does not plant Arc_Hazd_DragonBreath. Not Chaos Spray
	// and not Wave Beam.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	// End a_caster's stream like letting go of the trigger (the Robo-Kitten's flamer sprays for a set time).
	void Release(RE::Actor* a_caster);

	void Collapse();
	void Clear();
}
