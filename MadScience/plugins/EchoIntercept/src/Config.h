#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class BGSProjectile;
	class SpellItem;
}

namespace EI
{
	// Where the orb is conjured from. RemoteCast places the projectile at the
	// source reference, so this picks the reference rather than an offset.
	enum class SpawnSource : std::uint8_t
	{
		Ship,   // player's spaceship reference
		Pilot,  // player actor (used when on foot or when the ship ref is unusable)
	};

	// Who the engine blames for the missile's warhead when we pop it early.
	// Explosions skip their own owner's team, so leaving the enemy as owner
	// means the enemy takes nothing. Player attribution is what actually
	// delivers the dream's "their own missile guts them" outcome.
	enum class DamageAttribution : std::uint8_t
	{
		Unchanged,   // leave shooterHandle alone (vanilla friendly-fire rules)
		Player,      // credit the orb's shooter (player ship) so the enemy is a valid target
		FiringShip,  // force the original launcher; kept for experimentation
	};

	[[nodiscard]] SpawnSource       ParseSpawnSource(std::string_view a_name) noexcept;
	[[nodiscard]] DamageAttribution ParseDamageAttribution(std::string_view a_name) noexcept;

	struct InterceptConfig
	{
		bool enabled{ false };
		bool debugLog{ false };

		// --- detection ---
		bool                     hostileOnly{ true };
		bool                     requirePlayerPiloting{ true };
		bool                     onePulsePerMissile{ true };
		std::vector<std::string> missileKeywords;  // lowercase substrings; empty = any missile
		float                    maxEngagementRange{ 20000.0f };
		std::uint32_t            maxConcurrentIntercepts{ 4 };

		// --- orb content ---
		std::string   orbSpellEditorID;
		std::uint32_t orbSpellFormID{ 0 };
		std::string   orbProjectileEditorID;
		std::uint32_t orbProjectileFormID{ 0 };
		SpawnSource   spawnSource{ SpawnSource::Ship };

		// --- flight ---
		float homingStrength{ 0.35f };
		float interceptSpeed{ 6500.0f };
		float interceptRadius{ 120.0f };
		float orbLifetime{ 6.0f };

		// --- damage ---
		DamageAttribution attribution{ DamageAttribution::Player };
		bool              silentDetonation{ false };

		// --- resource ---
		float starPowerCostPerIntercept{ 15.0f };
	};

	// Base forms resolved once after data load. These are persistent forms, not
	// references, so raw pointers stay valid for the session.
	struct ResolvedForms
	{
		RE::SpellItem*     orbSpell{ nullptr };
		RE::BGSProjectile* orbProjectile{ nullptr };

		[[nodiscard]] bool Complete() const noexcept { return orbSpell && orbProjectile; }
	};

	class Config
	{
	public:
		static Config& Get();

		void Load();
		// Resolves orb spell + projectile. Returns false when the mod cannot run.
		bool ResolveForms();

		[[nodiscard]] const InterceptConfig& Settings() const noexcept { return _cfg; }
		[[nodiscard]] const ResolvedForms&   Forms() const noexcept { return _forms; }

	private:
		InterceptConfig _cfg;
		ResolvedForms   _forms;
	};
}
