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

namespace ARC::ReflectEnergy
{
	// Reaction trigger — NOT CatchProjectile.
	// Intercept → Convert → Reflect: an immediate spell parry that samples
	// incoming energy and fires a coherent counter-shot. No stasis hold.
	// Socket on OnImpact / OnBreak / OnTimer / OnCast / OnDistance; a root
	// tap no-ops. Dual-cast hangs on any live delivery (IsTriggerSpell /
	// HangsAsPayload). Modes: reflect (reverse), redirect (aim/target),
	// absorb-then-reflect, chaos. Meshless — OverlayBurst + ArcPath,
	// field_* / rift_collapse. No reflect_* bank, no unique HAZD.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr,
		const FieldDelivery::Impact*       impact = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
