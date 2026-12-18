#pragma once

// Careful-aim planner on SFCF::BusPlan.
//
//   main tick  (every iPlanIntervalMs) snapshot: loaded actors near the player with
//              position, combat group, which groups target which actors, and each
//              actor's danger profile (largest blast radius it carries, shotgun).
//   worker     builds a uniform grid over the snapshot and per-group "friendly"
//              lists (actors the group does NOT target). Pure data.
//   apply      publishes the plan (atomic shared_ptr). The aim hook, which may run
//              on engine job threads, only reads the published plan.

#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace FFR::Planner
{
	struct Vec
	{
		float x{ 0 }, y{ 0 }, z{ 0 };
	};

	void Install();   // registers the main-thread tick
	void Reset();     // drops the plan (loads)

	// True when the published plan says this shot would catch the shooter's allies
	// (or the shooter itself). a_aim is where the shot is going, a_muzzle where it
	// starts. Unknown shooter or no plan: false (the game's own answer stands).
	[[nodiscard]] bool WouldHitFriendlies(const RE::Actor* a_shooter, const RE::TESObjectREFR* a_target, const Vec& a_muzzle, const Vec& a_aim);

	struct Stats
	{
		std::uint64_t plans{ 0 };
		std::uint64_t refused{ 0 };
		std::uint64_t asked{ 0 };
	};
	[[nodiscard]] Stats GetStats();
}
