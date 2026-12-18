#include "TriggerPower.h"

#include "Config.h"
#include "Essence.h"
#include "SpellForms.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/E/EffectItem.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <unordered_map>

namespace ARC::TriggerPower
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		struct Settings
		{
			bool  enabled{ true };
			bool  echo{ true };
			float window{ 3.0f };
			float minScale{ 0.05f };
			float maxScale{ 3.0f };
			// "<trigger>.<school>" / "*.<school>" -> EXPL EditorID (lower-case keys)
			std::unordered_map<std::string, std::string> fx;
			std::string testScale;  // "<SPEL EditorID>@<scale>": log a scaled copy after load
		};

		struct Entry
		{
			float             scale{ 1.0f };
			std::uint32_t     explosion{ 0 };
			Clock::time_point until{};
		};

		std::mutex                                             g_lock;
		Settings                                               g_cfg;
		bool                                                   g_init{ false };
		// Static spell -> the most recent trigger power it was fired with.
		std::unordered_map<const RE::SpellItem*, Entry>        g_recent;
		// Open scopes nest (a trigger branch firing its own child): innermost wins.
		std::vector<std::pair<std::vector<const RE::SpellItem*>, Entry>> g_open;
		std::unordered_map<std::uint32_t, Clock::time_point>  g_lastFx;
		std::uint32_t                                          g_logged{ 0 };

		std::string Lower(std::string a_text)
		{
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_text;
		}

		void LoadLocked()
		{
			const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			Settings   s;
			s.enabled = ini.GetBool("TriggerPower", "bEnabled", s.enabled);
			s.echo = ini.GetBool("TriggerPower", "bEcho", s.echo);
			s.window = std::clamp(ini.GetFloat("TriggerPower", "fWindowSeconds", s.window), 0.0f, 30.0f);
			s.minScale = std::clamp(ini.GetFloat("TriggerPower", "fMinScale", s.minScale), 0.05f, 1.0f);
			s.maxScale = std::clamp(ini.GetFloat("TriggerPower", "fMaxScale", s.maxScale), 1.0f, 3.0f);
			s.testScale = ini.GetString("TriggerPower", "sTestScale", "");
			for (const auto& [key, value] : ini.GetSectionPairs("TriggerSchoolFx")) {
				if (!value.empty()) {
					s.fx[Lower(key)] = value;
				}
			}
			g_cfg = std::move(s);
			g_init = true;
		}

		void EnsureLocked()
		{
			if (!g_init) {
				LoadLocked();
			}
		}

		[[nodiscard]] float TotalMagnitude(const RE::SpellItem* a_spell)
		{
			float total = 0.0f;
			if (a_spell) {
				for (auto* e : a_spell->listOfEffects) {
					if (e) {
						total += std::max(0.0f, e->data.magnitude);
					}
				}
			}
			return total;
		}

		[[nodiscard]] std::uint32_t FxFor(const std::string& a_trigger, const std::string& a_school)
		{
			if (a_school.empty() || g_cfg.fx.empty()) {
				return 0;
			}
			const auto school = Lower(a_school);
			for (const auto& key : { Lower(a_trigger) + "." + school, "*." + school }) {
				if (const auto it = g_cfg.fx.find(key); it != g_cfg.fx.end()) {
					if (const auto* form = SFCF::Forms::ByEditorID(it->second)) {
						return form->GetFormID();
					}
					REX::WARN("[TriggerPower] [TriggerSchoolFx] {} = '{}' not found.", key, it->second);
				}
			}
			return 0;
		}
	}

	namespace
	{
		void RunScaleTest(const std::string& a_spec)
		{
			const auto at = a_spec.find('@');
			auto*      spell = SFCF::Forms::ByEditorID<RE::SpellItem>(a_spec.substr(0, at));
			const float scale = at == std::string::npos ? 0.5f : std::strtof(a_spec.c_str() + at + 1, nullptr);
			if (!spell) {
				REX::WARN("[TriggerPower] scale test: '{}' not found.", a_spec);
				return;
			}
			auto*       copy = SpellForms::ForCast(spell, Essence::PlayerActor(), scale);
			const float a = TotalMagnitude(spell);
			const float b = TotalMagnitude(copy);
			REX::INFO("[TriggerPower] scale test: {:08X} x{:.2f} -> {:08X}, magnitude {:.1f} -> {:.1f} ({}).",
				spell->GetFormID(), SpellForms::QuantizeScale(scale), copy ? copy->GetFormID() : 0u, a, b,
				copy && copy != spell && a > 0.0f && std::abs(b / a - SpellForms::QuantizeScale(scale)) < 0.02f ? "scaled" : "NOT SCALED");
		}
	}

	void Init()
	{
		std::scoped_lock lock(g_lock);
		LoadLocked();
		g_recent.clear();
		g_open.clear();
		REX::INFO("[TriggerPower] {} (echo {}, window {:.1f}s, scale {:.2f}-{:.2f}, {} school effect row(s)).",
			g_cfg.enabled ? "on" : "off", g_cfg.echo ? "on" : "off", g_cfg.window, g_cfg.minScale, g_cfg.maxScale,
			g_cfg.fx.size());
		if (!g_cfg.testScale.empty()) {
			// Init runs inside the config load; the copy needs the finished DB.
			SFCF::MainThread::Post([spec = g_cfg.testScale] { RunScaleTest(spec); });
		}
	}

	bool EchoEnabled()
	{
		std::scoped_lock lock(g_lock);
		EnsureLocked();
		return g_cfg.enabled && g_cfg.echo;
	}

	Scope::Scope(float a_taken, const std::vector<RE::SpellItem*>& a_spells, const std::string& a_trigger,
		const std::string& a_school)
	{
		std::scoped_lock lock(g_lock);
		EnsureLocked();
		if (!g_cfg.enabled || a_taken <= 0.0f || a_spells.empty()) {
			return;
		}
		const float damage = a_taken * Config::Get().ConstructPotentialToDamage();
		const float own = TotalMagnitude(a_spells.front());
		if (damage <= 0.0f || own <= 0.0f) {
			return;
		}
		_scale = std::clamp(damage / own, g_cfg.minScale, g_cfg.maxScale);
		Entry entry;
		entry.scale = _scale;
		entry.explosion = FxFor(a_trigger, a_school);
		entry.until = Clock::now() + std::chrono::milliseconds(static_cast<int>(g_cfg.window * 1000.0f));
		std::vector<const RE::SpellItem*> list(a_spells.begin(), a_spells.end());
		for (const auto* s : list) {
			if (s) {
				g_recent[s] = entry;
			}
		}
		g_open.emplace_back(std::move(list), entry);
		_open = true;
		if (g_logged++ < 8) {
			REX::INFO("[TriggerPower] '{}' ({}) took {:.1f} energy = {:.1f} damage over {:.1f} authored: payload x{:.2f}{}.",
				a_trigger, a_school.empty() ? "no school" : a_school, a_taken, damage, own, _scale,
				entry.explosion ? std::format(", school effect {:08X}", entry.explosion) : std::string{});
		}
	}

	Scope::~Scope()
	{
		if (!_open) {
			return;
		}
		std::scoped_lock lock(g_lock);
		if (!g_open.empty()) {
			g_open.pop_back();
		}
	}

	float ScaleFor(const RE::SpellItem* a_spell)
	{
		if (!a_spell) {
			return 1.0f;
		}
		std::scoped_lock lock(g_lock);
		for (auto it = g_open.rbegin(); it != g_open.rend(); ++it) {
			if (std::ranges::find(it->first, a_spell) != it->first.end()) {
				return it->second.scale;
			}
		}
		if (const auto it = g_recent.find(a_spell); it != g_recent.end()) {
			if (Clock::now() <= it->second.until) {
				return it->second.scale;
			}
			g_recent.erase(it);
		}
		return 1.0f;
	}

	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (!a_caster || !a_spell || !a_target || a_target == a_caster) {
			return;
		}
		std::uint32_t explosion = 0;
		{
			std::scoped_lock lock(g_lock);
			const Entry*     found = nullptr;
			for (auto it = g_open.rbegin(); it != g_open.rend() && !found; ++it) {
				if (std::ranges::find(it->first, a_spell) != it->first.end()) {
					found = &it->second;
				}
			}
			if (!found) {
				if (const auto it = g_recent.find(a_spell); it != g_recent.end() && Clock::now() <= it->second.until) {
					found = &it->second;
				}
			}
			if (!found || !found->explosion) {
				return;
			}
			const auto now = Clock::now();
			const auto id = a_target->GetFormID();
			if (const auto it = g_lastFx.find(id); it != g_lastFx.end() && now - it->second < std::chrono::milliseconds(250)) {
				return;
			}
			g_lastFx[id] = now;
			if (g_lastFx.size() > 256) {
				std::erase_if(g_lastFx, [&](const auto& kv) { return now - kv.second > std::chrono::seconds(30); });
			}
			explosion = found->explosion;
		}
		(void)VmBridge::PlaceExplosion(explosion, a_target);
	}

	void Reset()
	{
		std::scoped_lock lock(g_lock);
		g_recent.clear();
		g_open.clear();
		g_lastFx.clear();
	}
}
