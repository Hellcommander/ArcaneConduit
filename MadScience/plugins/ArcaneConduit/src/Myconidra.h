#pragma once

#include "RE/T/TESObjectREFR.h"

#include <cstdint>

namespace RE
{
	class Actor;
}

namespace ARC::Myconidra
{
	void Load();
	void Init();
	void Install();
	void Update(float a_seconds);

	void RegisterActor(RE::Actor* a_actor);
	void OnDeath(RE::Actor* a_actor);
	void OnFeed(RE::Actor* a_actor);
	[[nodiscard]] std::int32_t HungerState(RE::Actor* a_actor);

	[[nodiscard]] RE::TESObjectREFR* MireMarker();
	[[nodiscard]] bool EggReady(RE::TESObjectREFR* a_egg);
	void               OnEggHatch(RE::TESObjectREFR* a_egg);
	void               OnEggDestroyed(RE::TESObjectREFR* a_egg);

	[[nodiscard]] bool PlayerIsLatched();

	// Ryujin Thorn Patent thread (slate + drop uplink). Stages:
	// 0 idle, 1 offered, 2 delivered, 3 purged.
	[[nodiscard]] std::int32_t RyujinStage();
	void                       SetRyujinStage(std::int32_t a_stage);
	[[nodiscard]] bool         OfferRyujinContract();
}
