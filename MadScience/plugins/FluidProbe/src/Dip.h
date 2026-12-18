#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace RE
{
	class Actor;
	class TESForm;
	struct TESHitEvent;
}

namespace FLP::Dip
{
	// Wet coat on cold projectiles (bow / crossbow / kArrow, plus Bub200
	// Mantis Ballista). Guns cook the coat off at the shooter — barrel heat.
	// Supercharged BubMantisLaserProjectile cooks too. Not ExtraPoison.
	void Start();
	void OnHit(const RE::TESHitEvent& a_event);

	bool Coat(RE::Actor* a_actor, std::string_view a_recipe, std::int32_t a_charges);
	bool CoatAlchemy(RE::Actor* a_actor, RE::TESForm* a_alch, std::int32_t a_charges);
	void Clear(RE::Actor* a_actor);
	[[nodiscard]] std::int32_t Charges(RE::Actor* a_actor);
	[[nodiscard]] std::string Recipe(RE::Actor* a_actor);
}
