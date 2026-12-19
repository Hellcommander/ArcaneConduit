#pragma once

#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ARC::Hydro::Delivery
{
	enum class Mode : std::uint8_t
	{
		Jet = 0,
		Splash,
		Geyser,
		Undertow,
		Vortex,
		Whirlpool,
		Wave,
		Fog,
		Freeze,
		Boil,
		Riptide,
		Step,
		Brine,
		IceLance,
		Fall
	};

	[[nodiscard]] inline bool ContainsI(std::string_view a_hay, std::string_view a_needle)
	{
		if (a_needle.empty() || a_hay.size() < a_needle.size()) {
			return false;
		}
		for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
			bool ok = true;
			for (std::size_t j = 0; j < a_needle.size(); ++j) {
				const auto a = static_cast<unsigned char>(a_hay[i + j]);
				const auto b = static_cast<unsigned char>(a_needle[j]);
				if (std::tolower(a) != std::tolower(b)) {
					ok = false;
					break;
				}
			}
			if (ok) {
				return true;
			}
		}
		return false;
	}

	[[nodiscard]] inline Mode ModeOf(std::string_view a_edid, std::string_view a_hint)
	{
		std::string s;
		s.reserve(a_edid.size() + a_hint.size() + 1);
		s.append(a_edid);
		s.push_back(' ');
		s.append(a_hint);
		if (ContainsI(s, "waterfall") || ContainsI(s, "icefall") ||
		    ContainsI(s, "voidfall") || ContainsI(s, "cascade")) {
			return Mode::Fall;
		}
		if (ContainsI(s, "riptide")) {
			return Mode::Riptide;
		}
		if (ContainsI(s, "splashstep") || ContainsI(s, "splash_step")) {
			return Mode::Step;
		}
		if (ContainsI(s, "brine") || ContainsI(s, "watershield") || ContainsI(s, "water_shield")) {
			return Mode::Brine;
		}
		if (ContainsI(s, "icelance") || ContainsI(s, "ice_lance")) {
			return Mode::IceLance;
		}
		if (ContainsI(s, "geyser")) {
			return Mode::Geyser;
		}
		if (ContainsI(s, "undertow")) {
			return Mode::Undertow;
		}
		if (ContainsI(s, "whirlpool")) {
			return Mode::Whirlpool;
		}
		if (ContainsI(s, "whirl") || ContainsI(s, "vortex") || ContainsI(s, "maelstrom")) {
			return Mode::Vortex;
		}
		if (ContainsI(s, "deluge") || ContainsI(s, "tidal") || ContainsI(s, "wave")) {
			return Mode::Wave;
		}
		if (ContainsI(s, "freeze") || ContainsI(s, "flashfreeze")) {
			return Mode::Freeze;
		}
		if (ContainsI(s, "steam") || ContainsI(s, "boil")) {
			return Mode::Boil;
		}
		if (ContainsI(s, "fog") || ContainsI(s, "mist")) {
			return Mode::Fog;
		}
		if (ContainsI(s, "splash")) {
			return Mode::Splash;
		}
		return Mode::Jet;
	}


	struct Plan
	{
		Mode mode;
		bool bolt{}, deluge{}, self{}, freezeGround{};
	};

	// Recipe keys are exact. Only legacy forms use the editor-ID aliases above.
	[[nodiscard]] inline std::optional<Plan> Resolve(std::string_view key,
		std::string_view profile, std::string_view hint, bool mortarColumn)
	{
		Plan plan{ Mode::Jet };
		if (key.empty()) {
			plan.mode = ModeOf(profile, hint);
			plan.bolt = ContainsI(profile, "bolt") && !ContainsI(profile, "jet");
			plan.deluge = ContainsI(profile, "deluge") || ContainsI(hint, "deluge");
			plan.self = ContainsI(profile, "mistform") || ContainsI(hint, "mistform");
			plan.freezeGround = ContainsI(profile, "ice") || ContainsI(hint, "ice");
		} else {
			if (key == "WaterBolt") plan.bolt = true;
			else if (key == "WaterSplash") plan.mode = Mode::Splash;
			else if (key == "SplashStep") plan.mode = Mode::Step;
			else if (key == "GeyserBurst") plan.mode = Mode::Geyser;
			else if (key == "Undertow") plan.mode = Mode::Undertow;
			else if (key == "WaterVortex") plan.mode = Mode::Vortex;
			else if (key == "WhirlpoolBlast") plan.mode = Mode::Whirlpool;
			else if (key == "TidalWave" || key == "Deluge") plan.mode = Mode::Wave;
			else if (key == "Mistform" || key == "FogBank") plan.mode = Mode::Fog;
			else if (key == "BrineSkin") plan.mode = Mode::Brine;
			else if (key == "Riptide") plan.mode = Mode::Riptide;
			else if (key == "FlashFreeze") plan.mode = Mode::Freeze;
			else if (key == "IceLance") plan.mode = Mode::IceLance;
			else if (key == "SteamBurst") plan.mode = Mode::Boil;
			else if (key != "WaterJet") return std::nullopt;
			plan.deluge = key == "Deluge";
			plan.self = key == "Mistform";
			plan.freezeGround = key == "IceLance";
		}
		// Mortar owns the trajectory. Its authored profile can add ice,
		// while the payload still supplies tuning and on-hit effects.
		if (mortarColumn) {
			return Plan{ Mode::Fall, false, false, false, plan.freezeGround || ContainsI(hint, "ice") };
		}
		return plan;
	}
}
