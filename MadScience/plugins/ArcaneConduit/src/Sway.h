#pragma once

#include "SwayDelivery.h"
#include "RE/N/NiPoint.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Sway
{
	// Aggro weights, not TES CalmEffect / FrenzyEffect packages.
	//
	// Frenzy (Arc_Behavior_Frenzy) raises ActorValue::aggression (FO 0–3,
	// 3 = frenzied) and drops assistance to 0 on a kTemporary channel.
	// It only Fire()s from a spell trigger branch — not root tap, not gun
	// hits, not Kinetics. While any frenzy hold is live, trigger-branch
	// targeting treats every living actor as a valid spell target. The
	// plugin never StartCombat-spams the cell and never sets
	// ignorePlayerWhileFrenzied.
	//
	// Calm (Arc_Behavior_Calm) lowers aggression toward magnitude (0 =
	// unaggressive), StopCombat once, and restores any frenzy hold on the
	// same actor. Direct cast is allowed. Applying one verb restores the
	// other first. Dual-cast payloads ride the crowd; the sway SPEL itself
	// is never CastSpell'd (float DNA is AntiGravity 53).

	[[nodiscard]] bool SpellTargetsOpen();

	// A real missile collision is also a valid spell trigger for Frenzy.
    // A Soul Rend hold is single-target. Replacing it with another sway
    // effect invalidates the old spell's authority to command that actor.
    bool BindMind(RE::Actor* actor, std::uint64_t cast, float duration);
    bool MindBound(std::uint32_t actor, std::uint64_t cast);
    void ReleaseMind(std::uint32_t actor, std::uint64_t cast);

	bool ImpactAt(RE::Actor* caster, const RE::NiPoint3& point, Delivery::Kind kind,
		float extent, float secondary);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
