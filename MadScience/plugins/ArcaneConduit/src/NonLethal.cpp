#include "NonLethal.h"

#include "Config.h"
#include "Essence.h"
#include "StaticMark.h"
#include "Targeting.h"
#include "VmBridge.h"

#include "Magitech/Masters.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::NonLethal
{
	namespace
	{
		constexpr std::string_view kFrameworkPlugin = "Non-Lethal Framework.esm";

		int  g_depth{ 0 };
		int  g_stunDepth{ 0 };
		bool g_framework{ false };
		bool g_inited{ false };

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			for (char& ch : out) {
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			}
			return out;
		}

		[[nodiscard]] bool Enabled()
		{
			const auto& cfg = Config::Get();
			if (!cfg.NonLethalEnabled()) {
				return false;
			}
			if (cfg.NonLethalRequireFramework() && !g_framework) {
				return false;
			}
			return true;
		}

		[[nodiscard]] RE::ActorValueInfo* EMHealth()
		{
			const auto av = RE::ActorValue::GetSingleton();
			return av ? av->electromagneticHealth : nullptr;
		}

		[[nodiscard]] bool EditorIDStuns(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return false;
			}
			const char* edid = a_spell->GetFormEditorID();
			if (!edid || !*edid) {
				return false;
			}
			const auto needle = Lower(edid);
			for (const auto& name : Config::Get().NonLethalStunSpells()) {
				if (Lower(name) == needle) {
					return true;
				}
			}
			return false;
		}
	}

	void Init()
	{
		g_inited = true;
		g_framework = Magitech::PluginLoaded(kFrameworkPlugin);
		if (g_framework) {
			REX::INFO(
				"[NonLethal] {} loaded — stun runes KO for restrain/cuff.",
				kFrameworkPlugin);
		} else if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[NonLethal] {} not in the load order; stun runes still KO.",
				kFrameworkPlugin);
		}
	}

	bool FrameworkLoaded()
	{
		if (!g_inited) {
			g_framework = Magitech::PluginLoaded(kFrameworkPlugin);
		}
		return g_framework;
	}

	bool SpellStuns(RE::SpellItem* a_spell)
	{
		if (!a_spell || !Enabled()) {
			return false;
		}
		if (a_spell->HasKeywordString(Targeting::kStunKeyword)) {
			return true;
		}
		return EditorIDStuns(a_spell);
	}

	bool RestrainStuns()
	{
		if (!Enabled() || !Config::Get().NonLethalRestrainStuns()) {
			return false;
		}
		if (Config::Get().NonLethalRequireFramework() && !FrameworkLoaded()) {
			return false;
		}
		return true;
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellStuns(spell)) {
					_stun = true;
					break;
				}
			}
		}
		++g_depth;
		if (_stun) {
			++g_stunDepth;
		}
	}

	CastScope::~CastScope()
	{
		if (_stun && g_stunDepth > 0) {
			--g_stunDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_stunDepth > 0;
	}

	bool IsDown(RE::Actor* a_actor)
	{
		if (!a_actor || a_actor->IsDead()) {
			return false;
		}
		auto* em = EMHealth();
		if (!em) {
			return false;
		}
		return a_actor->GetActorValue(*em) <= Config::Get().NonLethalKnockoutFloor();
	}

	void Stun(RE::Actor* a_victim, float a_damage)
	{
		if (!a_victim || a_damage <= 0.0f) {
			return;
		}
		if (a_victim == Essence::PlayerActor()) {
			return;
		}
		if (a_victim->IsDead()) {
			return;
		}

		auto* em = EMHealth();
		if (!em) {
			return;
		}

		const float scale = std::max(0.0f, Config::Get().NonLethalEMScale());
		float       wound = a_damage * scale;
		if (wound <= 0.0f) {
			return;
		}

		if (Config::Get().NonLethalZeroOverflow()) {
			const float remaining = std::max(0.0f, a_victim->GetActorValue(*em));
			if (remaining <= 0.0f) {
				(void)VmBridge::KnockOutVictim(a_victim);
				return;
			}
			wound = std::min(wound, remaining);
		}

		a_victim->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *em, -wound);

		StaticMark::Mark(a_victim);

		if (a_victim->GetActorValue(*em) <= Config::Get().NonLethalKnockoutFloor()) {
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[NonLethal] KO '{}'.",
					a_victim->GetDisplayFullName());
			}
			(void)VmBridge::KnockOutVictim(a_victim);
		}
	}
}
