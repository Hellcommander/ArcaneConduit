#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::SteamCone
{
	// Opt Conduit module. Keyword Arc_Behavior_SteamCone.
	// Unique HAZD via [Spells] hazard column + PlaceHazard / PlaceTrackedHazard.

	void BindMesh(RE::TESObjectREFR* a_ref);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads);

	void TryProc(const RE::NiPoint3& a_pos);

	void IgniteNearby(RE::Actor* owner,const RE::NiPoint3& origin,double duration,double flame,unsigned generation);
	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
