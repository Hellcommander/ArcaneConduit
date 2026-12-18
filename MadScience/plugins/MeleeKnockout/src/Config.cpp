#include "Config.h"

#include "Util/Ini.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace MKO
{
	namespace
	{
		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			std::ranges::transform(out, out.begin(), [](unsigned char a_ch) {
				return static_cast<char>(std::tolower(a_ch));
			});
			return out;
		}

		[[nodiscard]] std::vector<std::string> SplitCSV(std::string_view a_csv)
		{
			std::vector<std::string> out;
			std::size_t              start = 0;
			while (start <= a_csv.size()) {
				auto end = a_csv.find(',', start);
				if (end == std::string_view::npos) {
					end = a_csv.size();
				}
				auto token = a_csv.substr(start, end - start);
				const auto notSpace = [](unsigned char a_ch) { return std::isspace(a_ch) == 0; };
				std::string t{ token };
				t.erase(t.begin(), std::find_if(t.begin(), t.end(), notSpace));
				t.erase(std::find_if(t.rbegin(), t.rend(), notSpace).base(), t.end());
				if (!t.empty()) {
					out.push_back(std::move(t));
				}
				if (end == a_csv.size()) {
					break;
				}
				start = end + 1;
			}
			return out;
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_name) noexcept
		{
			const auto lower = Lower(a_name);
			if (lower == "anyhit" || lower == "any" || lower == "always") {
				return Mode::AnyHit;
			}
			return Mode::Kill;
		}
	}

	Config& Config::Get()
	{
		static Config instance;
		return instance;
	}

	void Config::Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("MeleeKnockout.ini"sv);

		auto& s = _settings;
		s.enabled = ini.GetBool("General", "Enabled", s.enabled);
		s.verbose = ini.GetBool("General", "Verbose", s.verbose);

		s.mode = ParseMode(ini.GetString("Rules", "Mode", "Kill"));
		s.threshold = std::max(0.0f, ini.GetFloat("Rules", "Threshold", s.threshold));
		s.chance = std::clamp(ini.GetFloat("Rules", "Chance", s.chance), 0.0f, 1.0f);
		s.overkillSlack = std::max(0.0f, ini.GetFloat("Rules", "OverkillSlack", s.overkillSlack));
		s.overkillHealthFraction = std::clamp(
			ini.GetFloat("Rules", "OverkillHealthFraction", s.overkillHealthFraction),
			0.0f,
			1.0f);
		s.playerOnly = ini.GetBool("Rules", "PlayerOnly", s.playerOnly);
		s.affectPlayer = ini.GetBool("Rules", "AffectPlayer", s.affectPlayer);
		s.sneakOnly = ini.GetBool("Rules", "SneakOnly", s.sneakOnly);
		s.skipTeammates = ini.GetBool("Rules", "SkipTeammates", s.skipTeammates);
		s.skipEssential = ini.GetBool("Rules", "SkipEssential", s.skipEssential);

		s.meleeKeywords = SplitCSV(ini.GetString(
			"Weapons",
			"MeleeKeywords",
			"WeaponTypeMelee1H,WeaponTypeMelee2H,WeaponTypeUnarmed"));
		s.unarmed = ini.GetBool("Weapons", "Unarmed", s.unarmed);
		s.includeBash = ini.GetBool("Weapons", "IncludeBash", s.includeBash);
		s.range = std::max(0.0f, ini.GetFloat("Weapons", "Range", s.range));

		s.healthFloor = std::max(0.0f, ini.GetFloat("Knockout", "HealthFloor", s.healthFloor));
		s.drainEM = ini.GetBool("Knockout", "DrainEM", s.drainEM);
		s.cooldown = std::max(0.0f, ini.GetFloat("Knockout", "Cooldown", s.cooldown));

		s.skipKeywords = SplitCSV(ini.GetString(
			"Filters",
			"SkipKeywords",
			"ActorTypeRobot,ActorTypeTurret"));

		if (!ini.Exists()) {
			REX::INFO("[MeleeKnockout] config missing at '{}'; using defaults.", ini.Path());
		} else {
			REX::INFO(
				"[MeleeKnockout] loaded '{}' (mode={}, chance={:.2f}, playerOnly={}).",
				ini.Path(),
				s.mode == Mode::AnyHit ? "AnyHit" : "Kill",
				s.chance,
				s.playerOnly);
		}
	}
}
