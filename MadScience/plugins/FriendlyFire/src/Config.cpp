#include "Config.h"

#include "Util/Ini.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace FFR
{
	Config& Config::Get()
	{
		static Config instance;
		return instance;
	}

	void Config::Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("FriendlyFire.ini");
		Settings   s;

		s.enabled = ini.GetBool("General", "bEnabled", s.enabled);
		s.verbose = ini.GetBool("General", "bVerbose", s.verbose);

		s.projectiles = ini.GetBool("FriendlyFire", "bProjectiles", s.projectiles);
		s.melee = ini.GetBool("FriendlyFire", "bMelee", s.melee);
		s.hitPlayer = ini.GetBool("FriendlyFire", "bHitPlayer", s.hitPlayer);
		s.followersHitAllies = ini.GetBool("FriendlyFire", "bFollowersHitAllies", s.followersHitAllies);

		s.tolerance = ini.GetBool("HitTolerance", "bEnabled", s.tolerance);
		auto rel = ini.GetString("HitTolerance", "sRelation", "Friend");
		std::ranges::transform(rel, rel.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		s.relation = rel == "ally" ? Relation::Ally : Relation::Friend;
		s.friendHitCombatAllowed = static_cast<int>(ini.GetInt("HitTolerance", "iFriendHitCombatAllowed", -1));
		s.friendHitNonCombatAllowed = static_cast<int>(ini.GetInt("HitTolerance", "iFriendHitNonCombatAllowed", -1));
		s.allyHitCombatAllowed = static_cast<int>(ini.GetInt("HitTolerance", "iAllyHitCombatAllowed", -1));
		s.allyHitNonCombatAllowed = static_cast<int>(ini.GetInt("HitTolerance", "iAllyHitNonCombatAllowed", -1));
		s.hitMemorySeconds = ini.GetFloat("HitTolerance", "fHitMemorySeconds", -1.0f);

		s.carefulAim = ini.GetBool("CarefulAim", "bEnabled", s.carefulAim);
		s.playerAllies = ini.GetBool("CarefulAim", "bPlayerAllies", s.playerAllies);
		s.selfSafety = ini.GetBool("CarefulAim", "bSelfSafety", s.selfSafety);
		s.defaultBlastRadius = ini.GetFloat("CarefulAim", "fDefaultBlastRadius", s.defaultBlastRadius);
		s.blastMargin = ini.GetFloat("CarefulAim", "fBlastMargin", s.blastMargin);
		s.minBlastRadius = ini.GetFloat("CarefulAim", "fMinBlastRadius", s.minBlastRadius);
		s.maxBlastRadius = ini.GetFloat("CarefulAim", "fMaxBlastRadius", s.maxBlastRadius);
		s.shotgunSpreadDegrees = std::clamp(ini.GetFloat("CarefulAim", "fShotgunSpreadDegrees", s.shotgunSpreadDegrees), 0.0f, 45.0f);
		s.shotgunMargin = ini.GetFloat("CarefulAim", "fShotgunMargin", s.shotgunMargin);
		s.planIntervalMs = std::clamp(static_cast<int>(ini.GetInt("CarefulAim", "iPlanIntervalMs", s.planIntervalMs)), 50, 5000);
		s.weaponRefreshMs = std::clamp(static_cast<int>(ini.GetInt("CarefulAim", "iWeaponRefreshMs", s.weaponRefreshMs)), 250, 60000);
		s.planRange = ini.GetFloat("CarefulAim", "fPlanRange", s.planRange);

		_s = s;
	}
}
