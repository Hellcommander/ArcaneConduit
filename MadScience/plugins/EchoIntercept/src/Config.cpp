#include "Config.h"

#include <algorithm>
#include <cctype>
#include <sstream>

#include "Util/FormLookup.h"
#include "Util/Ini.h"

#include "RE/B/BGSProjectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

namespace EI
{
	namespace
	{
		constexpr auto kIniName = "EchoIntercept.ini"sv;

		[[nodiscard]] std::string ToLower(std::string a_value)
		{
			std::ranges::transform(a_value, a_value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_value;
		}

		[[nodiscard]] std::vector<std::string> SplitLower(std::string_view a_csv)
		{
			std::vector<std::string> out;
			std::istringstream       stream{ std::string{ a_csv } };
			std::string              token;
			while (std::getline(stream, token, ',')) {
				const auto first = token.find_first_not_of(" \t");
				const auto last = token.find_last_not_of(" \t");
				if (first == std::string::npos) {
					continue;
				}
				out.push_back(ToLower(token.substr(first, last - first + 1)));
			}
			return out;
		}

		// Editor ID takes precedence when both are configured, because a FormID
		// changes with load order but an Editor ID does not.
		template <class T>
		[[nodiscard]] T* ResolveForm(std::string_view a_editorID, std::uint32_t a_formID, const char* a_label)
		{
			if (!a_editorID.empty()) {
				if (auto* byEditor = SFCF::Forms::ByEditorID<T>(a_editorID)) {
					return byEditor;
				}
				REX::WARN("[EchoIntercept] {} Editor ID '{}' not found.", a_label, a_editorID);
			}

			if (a_formID != 0) {
				auto* form = SFCF::Forms::ByFormID(a_formID);
				if (auto* typed = form ? form->As<T>() : nullptr) {
					return typed;
				}
				REX::WARN("[EchoIntercept] {} FormID {:#x} missing or wrong type.", a_label, a_formID);
			}

			return nullptr;
		}
	}

	SpawnSource ParseSpawnSource(std::string_view a_name) noexcept
	{
		return ToLower(std::string{ a_name }) == "pilot" ? SpawnSource::Pilot : SpawnSource::Ship;
	}

	DamageAttribution ParseDamageAttribution(std::string_view a_name) noexcept
	{
		const auto lower = ToLower(std::string{ a_name });
		if (lower == "unchanged" || lower == "none") {
			return DamageAttribution::Unchanged;
		}
		if (lower == "firingship" || lower == "shooter") {
			return DamageAttribution::FiringShip;
		}
		return DamageAttribution::Player;
	}

	Config& Config::Get()
	{
		static Config instance;
		return instance;
	}

	void Config::Load()
	{
		_cfg = {};
		_forms = {};

		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		if (!ini.Exists()) {
			REX::WARN("[EchoIntercept] '{}' not found; staying disabled.", ini.Path());
			return;
		}

		_cfg.enabled = ini.GetBool("General", "Enabled", false);
		_cfg.debugLog = ini.GetBool("General", "DebugLog", false);

		_cfg.hostileOnly = ini.GetBool("Detection", "HostileOnly", true);
		_cfg.requirePlayerPiloting = ini.GetBool("Detection", "RequirePlayerPiloting", true);
		_cfg.onePulsePerMissile = ini.GetBool("Detection", "OnePulsePerMissile", true);
		_cfg.missileKeywords = SplitLower(ini.GetString("Detection", "MissileFormKeywords", ""));
		_cfg.maxEngagementRange = ini.GetFloat("Detection", "MaxEngagementRange", 20000.0f);
		_cfg.maxConcurrentIntercepts = static_cast<std::uint32_t>(ini.GetUInt("Detection", "MaxConcurrentIntercepts", 4));

		_cfg.orbSpellEditorID = ini.GetString("Orb", "OrbSpellEditorID", "");
		_cfg.orbSpellFormID = static_cast<std::uint32_t>(ini.GetUInt("Orb", "OrbSpellFormID", 0));
		_cfg.orbProjectileEditorID = ini.GetString("Orb", "OrbProjectileEditorID", "");
		_cfg.orbProjectileFormID = static_cast<std::uint32_t>(ini.GetUInt("Orb", "OrbProjectileFormID", 0));
		_cfg.spawnSource = ParseSpawnSource(ini.GetString("Orb", "SpawnSource", "Ship"));

		_cfg.homingStrength = std::clamp(ini.GetFloat("Flight", "HomingStrength", 0.35f), 0.0f, 1.0f);
		_cfg.interceptSpeed = ini.GetFloat("Flight", "InterceptSpeed", 6500.0f);
		_cfg.interceptRadius = ini.GetFloat("Flight", "InterceptRadius", 120.0f);
		_cfg.orbLifetime = ini.GetFloat("Flight", "OrbLifetime", 6.0f);

		_cfg.attribution = ParseDamageAttribution(ini.GetString("Damage", "Attribution", "Player"));
		_cfg.silentDetonation = ini.GetBool("Damage", "SilentDetonation", false);

		_cfg.starPowerCostPerIntercept = ini.GetFloat("Resource", "StarPowerCostPerIntercept", 15.0f);

		REX::INFO(
			"[EchoIntercept] config loaded: enabled={} speed={:.0f} radius={:.0f} maxConcurrent={}",
			_cfg.enabled,
			_cfg.interceptSpeed,
			_cfg.interceptRadius,
			_cfg.maxConcurrentIntercepts);
	}

	bool Config::ResolveForms()
	{
		if (!_cfg.enabled) {
			return false;
		}

		_forms.orbSpell = ResolveForm<RE::SpellItem>(_cfg.orbSpellEditorID, _cfg.orbSpellFormID, "orb spell");
		_forms.orbProjectile = ResolveForm<RE::BGSProjectile>(_cfg.orbProjectileEditorID, _cfg.orbProjectileFormID, "orb projectile");

		if (!_forms.orbSpell) {
			REX::WARN("[EchoIntercept] no orb spell resolved — nothing can be conjured. Set [Orb] OrbSpellEditorID.");
			return false;
		}
		if (!_forms.orbProjectile) {
			REX::WARN("[EchoIntercept] no orb projectile resolved — orbs could not be told apart from other missiles. Set [Orb] OrbProjectileEditorID to the projectile the orb spell fires.");
			return false;
		}

		REX::INFO(
			"[EchoIntercept] orb spell {:#x}, orb projectile {:#x}.",
			static_cast<std::uint32_t>(_forms.orbSpell->GetFormID()),
			static_cast<std::uint32_t>(_forms.orbProjectile->GetFormID()));
		return true;
	}
}
