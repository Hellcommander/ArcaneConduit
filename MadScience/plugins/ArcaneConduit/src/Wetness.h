#pragma once

#include <cstdint>
#include <string>

namespace RE
{
	class Actor;
}

namespace ARC::Wetness
{
	// Runtime coat, not a fluid solve. Contact with the swim volume, vanilla
	// water, rain-like climates, CA grains, puddles, or GPU liquid particles
	// raises a 0–1 wetness value. Dry land, wind, and heat lower it. The coat
	// then drives throttled mesh soak, drips, footprints, CA ingest, fire
	// extinguish, and fire/shock damage — Starfield has no wetness shader
	// graph to write. Rain is gated on Sky+0x4E1 (live weather); planet
	// editor-ID / atmosphere needles still pick the rate when Sky is live.

	void Init();
	void Update(float a_seconds);
	void Clear();

	enum class Zone : std::uint8_t
	{
		All = 0,
		Feet,
		Body,
		Head
	};

	void Splash(RE::Actor* a_actor, std::uint32_t a_mat, float a_amount, Zone a_zone = Zone::All);
	float TakeCoat(RE::Actor* actor,std::uint32_t material,float amount);
	float TakeWater(RE::Actor* actor, float amount);
	void EnterVolume(RE::Actor* a_actor, std::uint32_t a_mat);
	void LeaveVolume(RE::Actor* a_actor);

	[[nodiscard]] float         Of(RE::Actor* a_actor) noexcept;
	[[nodiscard]] std::uint32_t MaterialOf(RE::Actor* a_actor) noexcept;
	[[nodiscard]] float         FireMul(RE::Actor* a_actor) noexcept;
	[[nodiscard]] float         ShockMul(RE::Actor* a_actor) noexcept;
	[[nodiscard]] float         RainRate() noexcept;
	[[nodiscard]] std::string   Describe(RE::Actor* a_actor);
}

