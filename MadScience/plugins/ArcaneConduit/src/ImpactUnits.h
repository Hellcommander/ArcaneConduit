#pragma once

#include <algorithm>
#include <string_view>

namespace ARC::ImpactUnits
{
	// The art key selects a configured hazard only. It never supplies a spell
	// to cast or a template for the projectile.
	struct Profile
	{
		std::string_view key;
		std::string_view art;
		bool instant;
	};

	inline constexpr Profile profiles[]{
		{"BreachMark", "Arc_Spell_OptBreachMark", true},
		{"CryoCrust", "Arc_Spell_OptCryoTooth", true},
		{"Glyph", "Arc_Spell_OptGlyphLatch", false},
		{"GravTether", "Arc_Spell_OptGravTether", false},
		{"Horology", "Arc_Spell_OptMainspringTrap", false},
		{"Lattice", "Arc_Spell_OptStaticVeilLite", false},
		{"PilotSeal", "Arc_Spell_OptPilotSeal", false},
		{"Prism", "Arc_Spell_OptPrismWard", false},
		{"Ratchet", "Arc_Spell_OptRatchetBind", false},
		{"Stake", "Arc_Spell_OptBeaconStake", false},
		{"SteamCone", "Arc_Spell_OptFurnaceBreath", false},
		{"TracerNet", "Arc_Spell_OptTracerNet", true},
		{"Umbra", "Arc_Spell_OptUmbraPool", false},
		{"WatchRune", "Arc_Spell_OptWatchbeam", false},
		{"TacticsDash", "Arc_Spell_OptFlankPush", false},
		{"Lane", "Arc_Spell_OptSuppressLane", false},
	};

	[[nodiscard]] constexpr const Profile* Find(std::string_view key)
	{
		for (const auto& profile : profiles)
			if (profile.key == key) return &profile;
		return nullptr;
	}

	struct Settings
	{
		float radius, damage, duration, armTime, interval;
		unsigned int limit;
	};

	[[nodiscard]] constexpr Settings Tune(Settings s, bool instant, float extent, float secondary)
	{
		s.radius *= extent;
		if (instant) {
			s.damage *= secondary;
			s.duration = 0.f;
		} else {
			s.duration *= secondary;
			// Allow at least one tick even for short-lived placements.
			s.armTime = std::clamp(s.armTime, 0.f, std::max(0.f, s.duration - s.interval));
		}
		return s;
	}
}
