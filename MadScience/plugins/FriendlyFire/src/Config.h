#pragma once

#include <cstdint>

namespace FFR
{
	enum class Relation : std::uint8_t
	{
		Friend,  // iFriendHit* allowances
		Ally,    // iAllyHit* allowances
	};

	struct Settings
	{
		bool enabled{ true };
		bool verbose{ false };

		// 1. Damage gate
		bool projectiles{ true };
		bool melee{ true };
		bool hitPlayer{ false };       // allied NPCs' stray shots can hurt the player
		bool followersHitAllies{ true };  // the player's followers' stray shots hurt neutrals/allies

		// 2. Hit tolerance
		bool     tolerance{ true };
		Relation relation{ Relation::Friend };
		// -1 = use the game setting of the same name.
		int   friendHitCombatAllowed{ -1 };
		int   friendHitNonCombatAllowed{ -1 };
		int   allyHitCombatAllowed{ -1 };
		int   allyHitNonCombatAllowed{ -1 };
		float hitMemorySeconds{ -1.0f };  // -1 = fFriendHitTimer

		// 3. Careful aim
		bool  carefulAim{ true };
		bool  playerAllies{ true };   // followers use it too (keeps the player out of blasts)
		bool  selfSafety{ true };     // refuse shots whose blast reaches the shooter
		float defaultBlastRadius{ 6.0f };   // metres, explosive weapon without a readable radius
		float blastMargin{ 1.0f };          // metres added to every blast radius
		float minBlastRadius{ 1.0f };
		float maxBlastRadius{ 40.0f };
		float shotgunSpreadDegrees{ 5.0f }; // half-angle of the pellet cone
		float shotgunMargin{ 0.5f };        // metres added to the cone (body width)
		int   planIntervalMs{ 250 };
		int   weaponRefreshMs{ 2000 };
		float planRange{ 120.0f };          // metres around the player that are planned
	};

	class Config
	{
	public:
		static Config& Get();
		void           Load();
		[[nodiscard]] const Settings& S() const noexcept { return _s; }

	private:
		Settings _s;
	};

	inline const Settings& Cfg() { return Config::Get().S(); }
}
