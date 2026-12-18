#include "Config.h"

#include "Util/Ini.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace CMT
{
	namespace
	{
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
	}

	Config& Config::Get()
	{
		static Config instance;
		return instance;
	}

	void Config::Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("CreatureMount.ini"sv);

		auto& s = _settings;
		s.enabled = ini.GetBool("General", "Enabled", s.enabled);
		s.verbose = ini.GetBool("General", "Verbose", s.verbose);

		s.requireTag = ini.GetBool("Detect", "RequireTag", s.requireTag);
		s.allowKeywords = ini.GetBool("Detect", "AllowKeywords", s.allowKeywords);
		s.allowActorFlag = ini.GetBool("Detect", "AllowActorFlag", s.allowActorFlag);
		s.allowFormList = ini.GetBool("Detect", "AllowFormList", s.allowFormList);
		s.allowEditorIDs = ini.GetBool("Detect", "AllowEditorIDs", s.allowEditorIDs);
		s.allowUntaggedBones = ini.GetBool("Detect", "AllowUntaggedBones", s.allowUntaggedBones);

		s.keywords = SplitCSV(ini.GetString(
			"Detect",
			"Keywords",
			"ActorTypeMount,KW_Mountable,aaXMCustom_IsMount"));
		s.skipKeywords = SplitCSV(ini.GetString(
			"Detect",
			"SkipKeywords",
			"ActorTypeNPC,ActorTypeHuman,ActorTypeRobot,ActorTypeTurret"));
		s.formLists = SplitCSV(ini.GetString("Detect", "FormLists", "aaXM_FL_MountableCreatures"));
		s.editorIDs = SplitCSV(ini.GetString("Detect", "EditorIDs", ""));
		s.raceEditorIDs = SplitCSV(ini.GetString("Detect", "RaceEditorIDs", ""));

		s.seats.clear();
		for (const auto& [key, val] : ini.GetSectionPairs("Seats")) {
			if (key.empty() || key.front() == ';' || val.empty()) {
				continue;
			}
			Settings::SeatBinding bind;
			bind.keyword = key;
			std::vector<std::string> fields;
			{
				std::size_t start = 0;
				const std::string_view raw{ val };
				while (start <= raw.size()) {
					auto end = raw.find('|', start);
					if (end == std::string_view::npos) {
						end = raw.size();
					}
					std::string t{ raw.substr(start, end - start) };
					const auto notSpace = [](unsigned char a_ch) { return std::isspace(a_ch) == 0; };
					t.erase(t.begin(), std::find_if(t.begin(), t.end(), notSpace));
					t.erase(std::find_if(t.rbegin(), t.rend(), notSpace).base(), t.end());
					fields.push_back(std::move(t));
					if (end == raw.size()) {
						break;
					}
					start = end + 1;
				}
			}
			if (!fields.empty()) {
				bind.node = fields[0];
			}
			if (fields.size() >= 2 && !fields[1].empty()) {
				try {
					bind.offsetZ = std::stof(fields[1]);
				} catch (...) {
					bind.offsetZ = 0.0f;
				}
			}
			if (fields.size() >= 3 && !fields[2].empty()) {
				try {
					bind.speed = std::max(0.0f, std::stof(fields[2]));
				} catch (...) {
					bind.speed = 0.0f;
				}
			}
			const auto notSpace = [](unsigned char a_ch) { return std::isspace(a_ch) == 0; };
			bind.keyword.erase(bind.keyword.begin(), std::find_if(bind.keyword.begin(), bind.keyword.end(), notSpace));
			bind.keyword.erase(std::find_if(bind.keyword.rbegin(), bind.keyword.rend(), notSpace).base(), bind.keyword.end());
			bind.node.erase(bind.node.begin(), std::find_if(bind.node.begin(), bind.node.end(), notSpace));
			bind.node.erase(std::find_if(bind.node.rbegin(), bind.node.rend(), notSpace).base(), bind.node.end());
			if (!bind.keyword.empty() && !bind.node.empty()) {
				s.seats.push_back(std::move(bind));
			}
		}

		s.range = std::max(0.0f, ini.GetFloat("Ride", "Range", s.range));
		s.seatOffsetZ = ini.GetFloat("Ride", "SeatOffsetZ", s.seatOffsetZ);
		s.dismountOffset = ini.GetFloat("Ride", "DismountOffset", s.dismountOffset);
		s.maxSpeed = std::max(0.0f, ini.GetFloat("Ride", "MaxSpeed", s.maxSpeed));
		s.steerFromPlayer = ini.GetBool("Ride", "SteerFromPlayer", s.steerFromPlayer);
		s.pacifyMount = ini.GetBool("Ride", "PacifyMount", s.pacifyMount);
		s.dismountOnJump = ini.GetBool("Ride", "DismountOnJump", s.dismountOnJump);
		s.dismountOnActivate = ini.GetBool("Ride", "DismountOnActivate", s.dismountOnActivate);
		s.dismountOnDeath = ini.GetBool("Ride", "DismountOnDeath", s.dismountOnDeath);
		s.dismountOnTeleport = ini.GetBool("Ride", "DismountOnTeleport", s.dismountOnTeleport);
		s.teleportDelta = std::max(1.0f, ini.GetFloat("Ride", "TeleportDelta", s.teleportDelta));
		s.hostileOk = ini.GetBool("Ride", "HostileOk", s.hostileOk);
		s.deadOk = ini.GetBool("Ride", "DeadOk", s.deadOk);
		s.teammateOnly = ini.GetBool("Ride", "TeammateOnly", s.teammateOnly);
		s.hudNotify = ini.GetBool("Ride", "HudNotify", s.hudNotify);
		s.hotkeyVK = static_cast<std::uint32_t>(ini.GetUInt("Ride", "HotkeyVK", s.hotkeyVK));
		s.activateVK = static_cast<std::uint32_t>(ini.GetUInt("Ride", "ActivateVK", s.activateVK));
		s.jumpVK = static_cast<std::uint32_t>(ini.GetUInt("Ride", "JumpVK", s.jumpVK));
		s.gamepadY = ini.GetBool("Ride", "GamepadY", s.gamepadY);
		s.gamepadA = ini.GetBool("Ride", "GamepadA", s.gamepadA);
		s.forceThirdPerson = ini.GetBool("Ride", "ForceThirdPerson", s.forceThirdPerson);
		s.lookDot = ini.GetFloat("Ride", "LookDot", s.lookDot);

		if (!ini.Exists()) {
			REX::INFO("[CreatureMount] config missing at '{}'; using defaults (off).", ini.Path());
		} else {
			REX::INFO(
				"[CreatureMount] loaded '{}' (enabled={}, requireTag={}, range={:.2f} m, seats={}).",
				ini.Path(),
				s.enabled,
				s.requireTag,
				s.range,
				s.seats.size());
		}
	}
}
