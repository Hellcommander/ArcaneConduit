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
}

namespace ARC::CatchProjectile
{
	// Reaction trigger: a micro-rift plus a force-catch field. Socket on
	// OnImpact / OnBreak / OnTimer / OnCast / OnDistance; a root tap no-ops.
	// Dual-cast hangs on any live delivery (IsTriggerSpell / HangsAsPayload).
	// Not Energy Leach (harvest on hit), not Gravity Matrix (force overlay),
	// not Dim Rift (teleport hole). Incoming Flight rounds and hostile TES
	// projectiles that fit mass / momentum are grabbed, held, then absorbed,
	// reflected, stored (hold then absorb), or detonated. Breakthrough or a
	// forced dump handles overload. Meshless — filters + OverlayBurst + a
	// thin ArcPath filament. No catch_* bank, no unique HAZD.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] std::size_t HeldCount();

	void Collapse();
	void Clear();
}
