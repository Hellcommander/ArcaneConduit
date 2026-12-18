#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace MKO
{
	enum class Mode : std::uint8_t
	{
		Kill,    // finishing blow / death from melee -> KO
		AnyHit,  // every connecting melee strike -> KO
	};

	struct Settings
	{
		bool enabled{ true };
		bool verbose{ false };

		Mode  mode{ Mode::Kill };
		float threshold{ 1.0f };
		float chance{ 1.0f };
		// Extra Health beyond what they had left that still counts as a KO.
		// A swing that overshoots by more than this kills.
		float overkillSlack{ 20.0f };
		// Killing blow against someone above this fraction of max Health is
		// always overkill (one-shotting a healthy target). 0 disables.
		float overkillHealthFraction{ 0.5f };
		bool  playerOnly{ true };
		bool  affectPlayer{ false };
		bool  sneakOnly{ false };
		bool  skipTeammates{ true };
		bool  skipEssential{ false };

		std::vector<std::string> meleeKeywords;
		bool                     unarmed{ true };
		bool                     includeBash{ true };
		float                    range{ 240.0f };

		float healthFloor{ 1.0f };
		bool  drainEM{ true };
		float cooldown{ 1.5f };

		std::vector<std::string> skipKeywords;
	};

	class Config
	{
	public:
		static Config& Get();

		void Load();

		[[nodiscard]] const Settings& GetSettings() const noexcept { return _settings; }

	private:
		Settings _settings;
	};
}
