#pragma once

#include "RE/T/TESObjectREFR.h"

#include <cstdint>

namespace RE
{
	class Actor;
}

namespace ARC::Hydromeycel
{
	void Load();
	void Init();
	void Install();
	void Update(float a_seconds);

	void RegisterActor(RE::Actor* a_actor);
	void OnDeath(RE::Actor* a_actor);

	// 0 Rest, 1 Alert, 2 Mist, 3 Hunt. -1 if unknown / disabled.
	[[nodiscard]] std::int32_t State(RE::Actor* a_actor);
}
