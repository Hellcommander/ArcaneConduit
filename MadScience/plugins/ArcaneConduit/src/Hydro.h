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

namespace ARC::Hydro
{
	// Real-time hydromancy on GPU SPH + WaveField + Wetness.
	// Soulash aquamancy is the capability list (jet, splash, geyser, undertow,
	// vortex, whirlpool, wave, freeze, boil, fog, brine, soak). Starfield runs
	// those as volumes, not tiles.
	// Arc_Behavior_Hydro. Root tap Fire()s. Collimated jets (Water Jet / Bolt /
	// Riptide / Ice Lance) bill 1/2 m v^2 as a cut plus hydraulic bleed.
	// Splashes and waves stay blunt + soak. Leftover is a puddle: unique HAZD
	// overlay plus a plugin pool that keeps WaveField / Soak / SurfaceFlow
	// alive for leftoverLife seconds. MaterialID from the compiled branch
	// (water / ice / mist / blood / acid / seawater). Not Liquid (generic glob),
	// not MiniTwister (air column), not SteamCone, not WaveField itself.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr,
		bool                               a_mortarColumn = false,
		const RE::NiPoint3*                a_incoming = nullptr,
		RE::Actor*                         a_struck = nullptr);

	// Dual-cast water into another delivery: emit SPH water along the shot
	// and soak nearby. Not a second Hydro::Fire (that would steal the shape).
	void MixInto(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);
	void Clear();

	// Direct force API (Papyrus / other modules). Engine units.
	std::uint32_t Jet(
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count,
		float               a_speed,
		float               a_radius, float a_unit = 1.f);
	std::uint32_t Splash(
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count);
	std::uint32_t Geyser(const RE::NiPoint3& a_pos, std::uint32_t a_material, std::uint32_t a_count, float a_unit = 1.f);
	std::uint32_t Wave(
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count, float a_unit = 1.f);
	void Vortex(const RE::NiPoint3& a_pos, float a_radius, float a_pull, float a_spin, float a_lift, float a_life, float a_unit = 1.f);
	void Undertow(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_toward, float a_radius, float a_unit = 1.f);
	void Pressure(const RE::NiPoint3& a_pos, float a_radius, float a_strength, float a_life);
	void Freeze(const RE::NiPoint3& a_pos, float a_radius, float a_unit = 1.f);
	void Boil(const RE::NiPoint3& a_pos, float a_radius, float a_unit = 1.f);
	std::uint32_t Fog(const RE::NiPoint3& a_pos, std::uint32_t a_count);
	// Vertical column from overhead onto ground. Mortar / Waterfall.
	std::uint32_t Fall(
		const RE::NiPoint3& a_overhead,
		const RE::NiPoint3& a_ground,
		std::uint32_t       a_material,
		std::uint32_t       a_count,
		float               a_radius);
}
